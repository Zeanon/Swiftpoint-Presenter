// This file is part of Projecteur - https://github.com/jahnf/projecteur
// - See LICENSE.md and README.md

#include "deviceswidget.h"

#include "settings.h"
#include "spotlight.h"

#include <KLocalizedString>

#include <QAbstractItemModel>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLayout>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedLayout>
#include <QStyle>

// -------------------------------------------------------------------------------------------------
namespace {
  const auto invalidDeviceId = DeviceId(); // vendorId = 0, productId = 0

  QString descriptionString(const QString& name, const DeviceId& id) {
    return QString("%1 (%2:%3)").arg(name, formatHexId(id.vendorId), formatHexId(id.productId));
  }
} // end anonymous namespace

// -------------------------------------------------------------------------------------------------
DevicesWidget::DevicesWidget(Settings* settings, Spotlight* spotlight, QWidget* parent)
  : QWidget(parent)
{
  createDeviceComboBox(spotlight);

  const auto stackLayout = new QStackedLayout(this);
  const auto disconnectedWidget = createDisconnectedStateWidget();
  stackLayout->addWidget(disconnectedWidget);
  const auto deviceWidget = createDevicesWidget(settings);
  stackLayout->addWidget(deviceWidget);

  stackLayout->setCurrentWidget(
    spotlight->anySpotlightDeviceConnected() ? deviceWidget : disconnectedWidget);

  connect(spotlight, &Spotlight::anySpotlightDeviceConnectedChanged, this,
  [stackLayout, deviceWidget, disconnectedWidget](bool anyConnected){
    stackLayout->setCurrentWidget(anyConnected ? deviceWidget : disconnectedWidget);
  });
}

// -------------------------------------------------------------------------------------------------
DeviceId DevicesWidget::currentDeviceId() const
{
  if (m_devicesCombo->currentIndex() < 0) { return invalidDeviceId; }
  return qvariant_cast<DeviceId>(m_devicesCombo->currentData());
}

// -------------------------------------------------------------------------------------------------
QWidget* DevicesWidget::createDevicesWidget(Settings* settings)
{
  const auto dw = new QWidget(this);
  const auto vLayout = new QVBoxLayout(dw);
  const auto devHLayout = new QHBoxLayout();
  vLayout->addLayout(devHLayout);
  devHLayout->addWidget(new QLabel(i18n("Device"), dw));
  devHLayout->addWidget(m_devicesCombo);
  devHLayout->setStretch(1, 1);
  vLayout->addSpacing(10);

  const auto info = new QLabel(
    i18n("Assign a preset to each button. It is applied as soon as the button is held. "
         "The preset of the front button is also the default preset: it is used when the "
         "pointer is moved without holding another button and again after a button was released."),
    dw);
  info->setWordWrap(true);
  vLayout->addWidget(info);

  const auto form = new QFormLayout();
  vLayout->addLayout(form);

  struct ButtonRow { DeviceButton button; QString label; };
  const std::vector<ButtonRow> rows = {
    { DeviceButton::Front, i18n("Front button (default)") },
    { DeviceButton::Middle, i18n("Middle button") },
    { DeviceButton::Back, i18n("Back button") },
  };

  std::vector<std::pair<DeviceButton, QComboBox*>> combos;
  for (const auto& row : rows)
  {
    const auto cb = new QComboBox(dw);
    form->addRow(row.label, cb);
    combos.emplace_back(row.button, cb);
    connect(cb, QOverload<int>::of(&QComboBox::activated), this,
    [this, settings, cb, button = row.button](int idx) {
      settings->setDeviceButtonPreset(currentDeviceId(), button, cb->itemData(idx).toString());
    });
  }

  const auto timeoutSb = new QSpinBox(dw);
  timeoutSb->setRange(settings->movePresetTimeoutRange().min, settings->movePresetTimeoutRange().max);
  timeoutSb->setSingleStep(10);
  timeoutSb->setSuffix(i18n(" ms"));
  timeoutSb->setToolTip(i18n("Time without movement after which the spotlight ends while "
                             "the default preset is active."));
  form->addRow(i18n("Default preset timeout"), timeoutSb);
  connect(timeoutSb, QOverload<int>::of(&QSpinBox::valueChanged), this,
  [this, settings](int ms) { settings->setDeviceMovePresetTimeout(currentDeviceId(), ms); });

  const auto speedSb = new QSpinBox(dw);
  speedSb->setRange(settings->cursorSpeedRange().min, settings->cursorSpeedRange().max);
  speedSb->setSingleStep(10);
  speedSb->setSuffix(QStringLiteral(" %"));
  speedSb->setToolTip(i18n("Speed of the cursor while the overlay is enabled. "
                           "100 % leaves the movement unchanged."));
  form->addRow(i18n("Cursor speed"), speedSb);
  connect(speedSb, QOverload<int>::of(&QSpinBox::valueChanged), this,
  [this, settings](int percent) { settings->setDeviceCursorSpeed(currentDeviceId(), percent); });

  const auto refill = [this, settings, combos, timeoutSb, speedSb]() {
    for (const auto& c : combos)
    {
      const QSignalBlocker blocker(c.second);
      c.second->clear();
      c.second->addItem(i18n("(none)"), QString());
      for (const auto& preset : settings->presets()) { c.second->addItem(preset, preset); }
      const auto idx = c.second->findData(settings->deviceButtonPreset(currentDeviceId(), c.first));
      c.second->setCurrentIndex(idx < 0 ? 0 : idx);
    }
    const QSignalBlocker blocker(timeoutSb);
    timeoutSb->setValue(settings->deviceMovePresetTimeout(currentDeviceId()));
    const QSignalBlocker speedBlocker(speedSb);
    speedSb->setValue(settings->deviceCursorSpeed(currentDeviceId()));
  };
  refill();

  const auto presetModel = settings->presetModel();
  connect(presetModel, &QAbstractItemModel::rowsInserted, this, refill);
  connect(presetModel, &QAbstractItemModel::rowsRemoved, this, refill);
  connect(presetModel, &QAbstractItemModel::modelReset, this, refill);
  connect(this, &DevicesWidget::currentDeviceChanged, this, refill);

  vLayout->addStretch(1);
  return dw;
}

// -------------------------------------------------------------------------------------------------
void DevicesWidget::createDeviceComboBox(Spotlight* spotlight)
{
  m_devicesCombo = new QComboBox(this);
  m_devicesCombo->setToolTip(i18n("List of connected devices."));

  for (const auto& dev : spotlight->connectedDevices()) {
    const auto data = QVariant::fromValue(dev.id);
    if (m_devicesCombo->findData(data) < 0) {
      m_devicesCombo->addItem(descriptionString(dev.name, dev.id), data);
    }
  }

  connect(spotlight, &Spotlight::deviceDisconnected, this,
  [this](const DeviceId& id, const QString& /*name*/)
  {
    const auto idx = m_devicesCombo->findData(QVariant::fromValue(id));
    if (idx >= 0) { m_devicesCombo->removeItem(idx); }
  });

  connect(spotlight, &Spotlight::deviceConnected, this,
  [this](const DeviceId& id, const QString& name)
  {
    const auto data = QVariant::fromValue(id);
    if (m_devicesCombo->findData(data) < 0) {
      m_devicesCombo->addItem(descriptionString(name, id), data);
    }
  });

  connect(m_devicesCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
  [this](int index)
  {
    emit currentDeviceChanged(index < 0 ? invalidDeviceId
      : qvariant_cast<DeviceId>(m_devicesCombo->itemData(index)));
  });
}

// -------------------------------------------------------------------------------------------------
QWidget* DevicesWidget::createDisconnectedStateWidget()
{
  const auto stateWidget = new QWidget(this);
  const auto hbox = new QHBoxLayout(stateWidget);
  const auto label = new QLabel(i18n("No devices connected."), stateWidget);
  label->setToolTip(label->text());
  auto icon = style()->standardIcon(QStyle::SP_MessageBoxWarning);
  const auto iconLabel = new QLabel(stateWidget);
  iconLabel->setPixmap(icon.pixmap(16,16));
  hbox->addStretch();
  hbox->addWidget(iconLabel);
  hbox->addWidget(label);
  hbox->addStretch();
  return stateWidget;
}
