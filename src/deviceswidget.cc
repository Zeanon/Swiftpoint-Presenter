// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "deviceswidget.h"

#include "settings.h"
#include "nowheelwidgets.h"
#include "spotlight.h"

#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardGuiItem>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedLayout>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QToolButton>

// -------------------------------------------------------------------------------------------------
namespace {
  const auto invalidDeviceId = DeviceId(); // vendorId = 0, productId = 0

  QString descriptionString(const QString& name, const DeviceId& id) {
    return QString("%1 (%2:%3)").arg(name, formatHexId(id.vendorId), formatHexId(id.productId));
  }
} // end anonymous namespace

// -------------------------------------------------------------------------------------------------
namespace {
  // The styles draw the separators of a combo box as mere space: draw a line.
  class SeparatorDelegate : public QStyledItemDelegate
  {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
      if (!isSeparator(index)) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
      }
      auto color = option.palette.color(QPalette::Text);
      color.setAlphaF(0.3);
      painter->fillRect(QRect(option.rect.left() + 4, option.rect.center().y(),
                              option.rect.width() - 8, 1), color);
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
      return isSeparator(index) ? QSize(0, 9) : QStyledItemDelegate::sizeHint(option, index);
    }

  private:
    static bool isSeparator(const QModelIndex& index) // as marked by QComboBox::insertSeparator()
    {
      return index.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator");
    }
  };

  void setupComboList(QComboBox* cb)
  {
    cb->setItemDelegate(new SeparatorDelegate(cb));
    // Some room above the first and below the last entry: margins of the popup around the list.
    cb->view()->parentWidget()->setContentsMargins(0, 2, 0, 3);
  }

  void addPreviewKeyItems(QComboBox* cb)
  {
    setupComboList(cb);
    cb->addItem(i18n("(unchanged)"), QString::fromLatin1(preview_key::unchanged));
    cb->addItem(i18n("(none)"), QString::fromLatin1(preview_key::none));
    cb->insertSeparator(cb->count());
    cb->addItem(i18n("Next slide (Page Down)"), QString::fromLatin1(preview_key::next));
    cb->addItem(i18n("Previous slide (Page Up)"), QString::fromLatin1(preview_key::previous));
    cb->addItem(i18n("Next slide (Arrow Right)"), QString::fromLatin1(preview_key::right));
    cb->addItem(i18n("Previous slide (Arrow Left)"), QString::fromLatin1(preview_key::left));
    cb->addItem(i18n("Next slide (Arrow Down)"), QString::fromLatin1(preview_key::down));
    cb->addItem(i18n("Previous slide (Arrow Up)"), QString::fromLatin1(preview_key::up));
  }
}

// -------------------------------------------------------------------------------------------------
DevicesWidget::DevicesWidget(Settings* settings, Spotlight* spotlight, QWidget* parent)
  : QWidget(parent)
{
  createDeviceComboBox(spotlight);

  const auto layout = new QVBoxLayout(this);
  const auto deviceRow = new QHBoxLayout();
  layout->addLayout(deviceRow);
  deviceRow->addWidget(new QLabel(i18n("Device"), this));
  deviceRow->addWidget(m_devicesCombo, 1);
  m_batteryIcon = new QLabel(this);
  m_batteryLabel = new QLabel(this);
  m_batteryLabel->setObjectName(QStringLiteral("deviceBatteryLabel"));
  for (const auto label : {m_batteryIcon, m_batteryLabel}) {
    label->setToolTip(i18n("Battery level"));
    label->hide(); // until the level is known
    deviceRow->addWidget(label);
  }
  connect(this, &DevicesWidget::currentDeviceChanged, this, &DevicesWidget::updateBattery);
  const auto notifyButton = new QToolButton(this);
  notifyButton->setObjectName(QStringLiteral("deviceNotifyButton"));
  notifyButton->setAutoRaise(true);
  notifyButton->setIconSize(QSize(24, 24));
  notifyButton->setToolTip(i18n("Show a notification when a presenter is connected or disconnected"));
  const auto updateNotify = [notifyButton](bool enabled) {
    notifyButton->setIcon(QIcon::fromTheme(enabled ? QStringLiteral("notification-active")
                                                   : QStringLiteral("notification-disabled")));
  };
  updateNotify(settings->deviceNotification());
  connect(notifyButton, &QToolButton::clicked, settings, [settings]() {
    settings->setDeviceNotification(!settings->deviceNotification());
  });
  connect(settings, &Settings::deviceNotificationChanged, notifyButton, updateNotify);
  deviceRow->addWidget(notifyButton);

  const auto stackLayout = new QStackedLayout();
  layout->addLayout(stackLayout, 1);
  const auto disconnectedWidget = createDisconnectedStateWidget();
  stackLayout->addWidget(disconnectedWidget);
  const auto deviceWidget = createDevicesWidget(settings);
  stackLayout->addWidget(deviceWidget);

  stackLayout->setCurrentWidget(
    spotlight->anySpotlightDeviceConnected() ? deviceWidget : disconnectedWidget);

  const auto defaultsButton = new QPushButton(this);
  m_defaultsButton = defaultsButton;
  KStandardGuiItem::assign(defaultsButton, KStandardGuiItem::Defaults);
  defaultsButton->setObjectName(QStringLiteral("deviceDefaultsButton"));
  defaultsButton->setToolTip(i18n("Reset the settings of the selected device."));
  updateDefaultsButton(settings);
  m_devicesCombo->setEnabled(spotlight->anySpotlightDeviceConnected());
  connect(defaultsButton, &QPushButton::clicked, this, [this, settings]() {
    const auto answer = KMessageBox::warningContinueCancel(this,
      i18n("Reset all settings of this device? This includes the button presets, the keys for "
           "the slide preview and the scroll wheel, the overlay options, the timeout and the "
           "cursor speed."),
      i18n("Defaults"), KStandardGuiItem::reset());
    if (answer != KMessageBox::Continue || currentDeviceId() == invalidDeviceId) { return; }
    settings->setDeviceDefaults(currentDeviceId());
    emit currentDeviceChanged(currentDeviceId()); // reloads the widgets
  });
  connect(spotlight, &Spotlight::anySpotlightDeviceConnectedChanged, this,
  [this, settings, stackLayout, deviceWidget, disconnectedWidget](bool anyConnected){
    stackLayout->setCurrentWidget(anyConnected ? deviceWidget : disconnectedWidget);
    m_devicesCombo->setEnabled(anyConnected);
    updateDefaultsButton(settings);
  });
}

// -------------------------------------------------------------------------------------------------
void DevicesWidget::setBatteryLevelProvider(std::function<int(const DeviceId&)> provider)
{
  m_batteryLevel = std::move(provider);
  updateBattery();
}

// -------------------------------------------------------------------------------------------------
void DevicesWidget::updateBattery()
{
  const auto id = currentDeviceId();
  const int level = (m_batteryLevel && !(id == invalidDeviceId)) ? m_batteryLevel(id) : -1;
  m_batteryIcon->setVisible(level >= 0);
  m_batteryLabel->setVisible(level >= 0);
  if (level < 0) { return; }

  // The same icons as in the system tray applet.
  const auto name = level <= 5 ? QStringLiteral("battery-empty-symbolic")
    : level <= 10 ? QStringLiteral("battery-caution-symbolic")
    : level <= 20 ? QStringLiteral("battery-low-symbolic")
    : QStringLiteral("battery-%1-symbolic").arg(qMin(100, qRound(level / 10.0) * 10), 3, 10, QLatin1Char('0'));
  m_batteryIcon->setPixmap(QIcon::fromTheme(name).pixmap(22, 22));
  m_batteryLabel->setText(i18n("%1%", level));
}

// -------------------------------------------------------------------------------------------------
void DevicesWidget::updateDefaultsButton(Settings* settings)
{
  // The widgets are filled before the button exists.
  if (!m_defaultsButton) { return; }
  const auto id = currentDeviceId();
  m_defaultsButton->setEnabled(!(id == invalidDeviceId) && !settings->deviceIsDefault(id));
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
  vLayout->setContentsMargins(0, 10, 0, 0);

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

  // Separates the groups of settings.
  const auto addDivider = [form, dw]() {
    const auto line = new QFrame(dw);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    form->addRow(line);
  };

  std::vector<std::pair<DeviceButton, QComboBox*>> combos;
  for (const auto& row : rows)
  {
    const auto cb = new NoWheelComboBox(dw);
    setupComboList(cb);
    form->addRow(row.label, cb);
    combos.emplace_back(row.button, cb);
    connect(cb, QOverload<int>::of(&QComboBox::activated), this,
    [this, settings, cb, button = row.button](int idx) {
      settings->setDeviceButtonPreset(currentDeviceId(), button, cb->itemData(idx).toString());
      updateDefaultsButton(settings);
    });
  }

  addDivider();
  // What a short press sends while the pointer is over the slide preview (presentation mode)
  std::vector<std::pair<DeviceButton, QComboBox*>> previewCombos;
  form->addRow(new QLabel(i18n("Over the slide preview a short press does:"), dw));
  const auto presentingCb = new QCheckBox(i18n("Also while a presentation runs, wherever the pointer is"), dw);
  presentingCb->setObjectName(QStringLiteral("previewKeysWhilePresentingCheckBox"));
  presentingCb->setToolTip(i18n("The settings below then apply to all devices in the whole "
                                "presentation, not only over the slide preview. Needs the "
                                "presentation to be detected: an application of the "
                                "presentation mode with its condition met. Note: the buttons "
                                "then also act that way in other windows, e.g. these "
                                "preferences, as long as the presentation is the last "
                                "window in use."));
  presentingCb->setChecked(settings->previewKeysWhilePresenting());
  form->addRow(presentingCb);
  connect(presentingCb, &QCheckBox::toggled, settings, &Settings::setPreviewKeysWhilePresenting);
  connect(settings, &Settings::previewKeysWhilePresentingChanged, presentingCb, [presentingCb](bool on) {
    const QSignalBlocker blocker(presentingCb);
    presentingCb->setChecked(on);
  });

  const ButtonRow previewRows[] = {
    { DeviceButton::Front, i18n("Front button") },
    { DeviceButton::Middle, i18n("Middle button") },
    { DeviceButton::Back, i18n("Back button") },
  };
  for (const auto& row : previewRows)
  {
    const auto cb = new NoWheelComboBox(dw);
    addPreviewKeyItems(cb);
    cb->insertSeparator(cb->count());
    cb->addItem(i18n("Toggle highlighter"), QString::fromLatin1(preview_key::highlighter));
    cb->addItem(i18n("Add text note"), QString::fromLatin1(preview_key::note));
    cb->addItem(i18n("Remove all drawings and notes"), QString::fromLatin1(preview_key::clear));
    cb->addItem(i18n("Toggle overlay"), QString::fromLatin1(preview_key::overlay));
    form->addRow(row.label, cb);
    previewCombos.emplace_back(row.button, cb);
    connect(cb, QOverload<int>::of(&QComboBox::activated), this,
    [this, settings, cb, button = row.button](int idx) {
      settings->setDevicePreviewKey(currentDeviceId(), button, cb->itemData(idx).toString());
      updateDefaultsButton(settings);
    });
  }

  addDivider();
  std::vector<std::pair<bool, QComboBox*>> wheelCombos;
  form->addRow(new QLabel(i18n("In presentation mode the scroll wheel sends:"), dw));
  const auto wheelPresentingCb = new QCheckBox(i18n("Also while a presentation runs, outside the presentation mode"), dw);
  wheelPresentingCb->setObjectName(QStringLiteral("wheelWhilePresentingCheckBox"));
  wheelPresentingCb->setToolTip(i18n("The scroll wheel then sends these keys in the whole "
                                     "presentation of all devices, e.g. with one screen, where "
                                     "there is no presentation mode. Needs the presentation to "
                                     "be detected."));
  wheelPresentingCb->setChecked(settings->wheelWhilePresenting());
  form->addRow(wheelPresentingCb);
  connect(wheelPresentingCb, &QCheckBox::toggled, settings, &Settings::setWheelWhilePresenting);
  connect(settings, &Settings::wheelWhilePresentingChanged, wheelPresentingCb, [wheelPresentingCb](bool on) {
    const QSignalBlocker blocker(wheelPresentingCb);
    wheelPresentingCb->setChecked(on);
  });

  for (const bool up : {true, false})
  {
    const auto cb = new NoWheelComboBox(dw);
    addPreviewKeyItems(cb);
    form->addRow(up ? i18n("Wheel up") : i18n("Wheel down"), cb);
    wheelCombos.emplace_back(up, cb);
    connect(cb, QOverload<int>::of(&QComboBox::activated), this,
    [this, settings, cb, up](int idx) {
      settings->setDeviceWheelKey(currentDeviceId(), up, cb->itemData(idx).toString());
      updateDefaultsButton(settings);
    });
  }

  addDivider();
  const auto keepCb = new QCheckBox(i18n("Keep the overlay visible until a button is pressed"), dw);
  keepCb->setObjectName(QStringLiteral("deviceKeepOverlayCheckBox"));
  keepCb->setToolTip(i18n("The overlay stays when the pointer stops and when a button is released. "
                          "Briefly pressing one of the three buttons ends it, as does a click "
                          "on the overlay."));
  form->addRow(keepCb);

  const auto endCb = new QCheckBox(i18n("A short press of a button ends the highlighter"), dw);
  endCb->setObjectName(QStringLiteral("deviceEndHighlighterCheckBox"));
  endCb->setToolTip(i18n("Briefly pressing one of the three buttons switches the highlighter off. "
                         "Holding the middle or back button still draws and erases. The front "
                         "button is a left click, so dragging with it does not draw anymore."));
  form->addRow(endCb);

  const auto swallowCb = new QCheckBox(i18n("The press that ends overlay or highlighter does nothing else"), dw);
  swallowCb->setObjectName(QStringLiteral("deviceSwallowEndingPressCheckBox"));
  swallowCb->setToolTip(i18n("Without this the press also reaches the presentation, for example "
                             "to change the slide. Also applies to clicks while the ProPoint "
                             "is used as a mouse."));
  form->addRow(swallowCb);
  connect(swallowCb, &QCheckBox::toggled, this, [this, settings](bool swallow) {
    settings->setDeviceSwallowEndingPress(currentDeviceId(), swallow);
    updateDefaultsButton(settings);
  });

  const auto timeoutSb = new QSpinBox(dw);
  timeoutSb->setRange(settings->movePresetTimeoutRange().min, settings->movePresetTimeoutRange().max);
  timeoutSb->setSingleStep(10);
  timeoutSb->setSuffix(i18n(" ms"));
  timeoutSb->setToolTip(i18n("Time without movement after which the overlay ends while "
                             "the default preset is active."));
  form->addRow(i18n("Default preset timeout"), timeoutSb);
  connect(keepCb, &QCheckBox::toggled, this, [this, settings, timeoutSb, swallowCb](bool keep) {
    timeoutSb->setEnabled(!keep);
    swallowCb->setEnabled(keep || settings->deviceEndHighlighterOnPress(currentDeviceId()));
    settings->setDeviceKeepOverlay(currentDeviceId(), keep);
    updateDefaultsButton(settings);
  });
  connect(endCb, &QCheckBox::toggled, this, [this, settings, keepCb, swallowCb](bool end) {
    swallowCb->setEnabled(end || keepCb->isChecked());
    settings->setDeviceEndHighlighterOnPress(currentDeviceId(), end);
    updateDefaultsButton(settings);
  });
  connect(timeoutSb, QOverload<int>::of(&QSpinBox::valueChanged), this,
  [this, settings](int ms) {
    settings->setDeviceMovePresetTimeout(currentDeviceId(), ms);
    updateDefaultsButton(settings);
  });

  const auto speedSb = new QSpinBox(dw);
  speedSb->setRange(settings->cursorSpeedRange().min, settings->cursorSpeedRange().max);
  speedSb->setSingleStep(5);
  speedSb->setSuffix(QStringLiteral(" %"));
  speedSb->setToolTip(i18n("Speed of the cursor while the overlay is enabled. "
                           "100 % leaves the movement unchanged."));
  addDivider();
  form->addRow(i18n("Cursor speed"), speedSb);
  connect(speedSb, QOverload<int>::of(&QSpinBox::valueChanged), this,
  [this, settings](int percent) {
    settings->setDeviceCursorSpeed(currentDeviceId(), percent);
    updateDefaultsButton(settings);
  });

  const auto refill = [this, settings, combos, keepCb, timeoutSb, speedSb, previewCombos, endCb, swallowCb, wheelCombos]() {
    for (const auto& c : combos)
    {
      const QSignalBlocker blocker(c.second);
      c.second->clear();
      c.second->addItem(i18n("(none)"), QString());
      if (!settings->presets().empty()) { c.second->insertSeparator(c.second->count()); }
      for (const auto& preset : settings->presets()) { c.second->addItem(preset, preset); }
      const auto idx = c.second->findData(settings->deviceButtonPreset(currentDeviceId(), c.first));
      c.second->setCurrentIndex(idx < 0 ? 0 : idx);
    }
    for (const auto& c : previewCombos) {
      c.second->setCurrentIndex(
        c.second->findData(settings->devicePreviewKey(currentDeviceId(), c.first)));
    }
    for (const auto& c : wheelCombos) {
      c.second->setCurrentIndex(c.second->findData(settings->deviceWheelKey(currentDeviceId(), c.first)));
    }
    const QSignalBlocker keepBlocker(keepCb);
    keepCb->setChecked(settings->deviceKeepOverlay(currentDeviceId()));
    timeoutSb->setEnabled(!keepCb->isChecked());
    const QSignalBlocker endBlocker(endCb);
    endCb->setChecked(settings->deviceEndHighlighterOnPress(currentDeviceId()));
    const QSignalBlocker swallowBlocker(swallowCb);
    swallowCb->setChecked(settings->deviceSwallowEndingPress(currentDeviceId()));
    swallowCb->setEnabled(keepCb->isChecked() || endCb->isChecked());
    const QSignalBlocker blocker(timeoutSb);
    timeoutSb->setValue(settings->deviceMovePresetTimeout(currentDeviceId()));
    const QSignalBlocker speedBlocker(speedSb);
    speedSb->setValue(settings->deviceCursorSpeed(currentDeviceId()));
    updateDefaultsButton(settings);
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
  m_devicesCombo = new NoWheelComboBox(this);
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
