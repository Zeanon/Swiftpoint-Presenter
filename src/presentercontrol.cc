// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "presentercontrol.h"

#include "autopresentation.h"
#include "device.h"
#include "presentationtimer.h"
#include "presenterapp.h"
#include "presentercontroladaptor.h"
#include "settings.h"
#include "spotlight.h"

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QScreen>
#include <QQmlPropertyMap>
#include <QTimer>
#include <QVariantMap>

namespace {
// Battery level in percent of a Bluetooth device as exposed by BlueZ (org.bluez.Battery1, fed by
// the GATT Battery Service). Returns -1 if not available. The Bluetooth address is read from the
// 'uniq' attribute of the device's input sub-devices.
int bluezBatteryLevel(const std::shared_ptr<DeviceConnection>& connection)
{
  for (const auto& subDevice : connection->subDevices())
  {
    const auto devicePath = subDevice.second->path();
    if (!devicePath.startsWith(QLatin1String("/dev/input/event"))) { continue; }

    QFile uniqFile(QStringLiteral("/sys/class/input/%1/device/uniq")
                   .arg(devicePath.mid(devicePath.lastIndexOf(QLatin1Char('/')) + 1)));
    if (!uniqFile.open(QIODevice::ReadOnly)) { continue; }
    const auto address = QString::fromLatin1(uniqFile.readAll()).trimmed();
    if (address.count(QLatin1Char(':')) != 5) { continue; } // not a Bluetooth address

    const auto bluezName = QStringLiteral("dev_") + address.toUpper().replace(QLatin1Char(':'), QLatin1Char('_'));
    for (int adapter = 0; adapter < 4; ++adapter)
    {
      auto msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.bluez"), QStringLiteral("/org/bluez/hci%1/%2").arg(adapter).arg(bluezName),
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
      msg << QStringLiteral("org.bluez.Battery1") << QStringLiteral("Percentage");
      const auto reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 500);
      if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
      {
        bool ok = false;
        const int level = reply.arguments().first().value<QDBusVariant>().variant().toInt(&ok);
        if (ok) { return level; }
      }
    }
  }
  return -1;
}

}

PresenterControl::PresenterControl(PresenterApplication* application, Settings* settings,
                                     Spotlight* spotlight, PresentationTimer* presentationTimer,
                                     bool trayVisible)
  : QObject(application)
  , m_application(application)
  , m_settings(settings)
  , m_spotlight(spotlight)
  , m_presentationTimer(presentationTimer)
  , m_trayVisible(trayVisible)
{
  new PresenterControlAdaptor(this);

  connect(m_settings, &Settings::overlayDisabledChanged, this, [this](bool disabled) {
    const bool enabled = !disabled;
    emit overlayEnabledChanged(enabled);
    emitPropertiesChanged({{QStringLiteral("OverlayEnabled"), enabled}});
  });
  connect(m_settings, &Settings::deviceNotificationChanged, this, [this](bool enabled) {
    emit deviceNotificationChanged(enabled);
    emitPropertiesChanged({{QStringLiteral("DeviceNotification"), enabled}});
  });
  connect(m_settings, &Settings::overlayToggleNotificationChanged, this, [this](bool enabled) {
    emit overlayToggleNotificationChanged(enabled);
    emitPropertiesChanged({{QStringLiteral("OverlayToggleNotification"), enabled}});
  });
  const auto presentation = &PresenterControl::emitPresentationSettingsChanged;
  connect(m_settings, &Settings::mirrorEnabledChanged, this, presentation);
  connect(m_settings, &Settings::mirrorSourceRectChanged, this, presentation);
  connect(m_settings, &Settings::mirrorTargetScreenChanged, this, presentation);
  connect(m_settings, &Settings::mirrorKeepInsideChanged, this, presentation);
  connect(m_settings, &Settings::mirrorAutoDetectAreaChanged, this, presentation);
  connect(m_settings, &Settings::mirrorEnablesOverlayChanged, this, presentation);
  connect(m_settings, &Settings::mirrorAutoOverlayChanged, this, presentation);
  connect(m_settings, &Settings::mirrorAutoEnabledChanged, this, presentation);
  connect(m_settings, &Settings::mirrorAutoAppsChanged, this, presentation);
  connect(m_application, &PresenterApplication::presentationStateChanged, this, presentation);
  connect(m_application, &QGuiApplication::screenAdded, this, presentation);
  connect(m_application, &QGuiApplication::screenRemoved, this, presentation, Qt::QueuedConnection);
  // Their sizes and positions are part of the settings.
  connect(m_application, &PresenterApplication::screenLayoutChanged,
          this, presentation, Qt::QueuedConnection);
  // Active means that the overlay is shown, not only that the pointer moves.
  const auto publishActive = [this]() {
    const bool active = m_spotlight->overlayShown();
    emit spotlightActiveChanged(active);
    emitPropertiesChanged({{QStringLiteral("SpotlightActive"), active}});
  };
  connect(m_spotlight, &Spotlight::spotActiveChanged, this, publishActive);
  connect(m_settings, &Settings::overlayDisabledChanged, this, publishActive);
  connect(m_presentationTimer, &PresentationTimer::enabledChanged, this,
          [this](bool enabled) {
    emit timerEnabledChanged(enabled);
    emitPropertiesChanged({{QStringLiteral("TimerEnabled"), enabled}});
  });
  connect(m_presentationTimer, &PresentationTimer::stateChanged, this, [this]() {
    const auto state = timerState();
    emit timerStateChanged(state);
    emitPropertiesChanged({{QStringLiteral("TimerState"), state}});
  });
  connect(m_presentationTimer, &PresentationTimer::durationSecondsChanged, this,
          [this](int seconds) {
    emit timerDurationSecondsChanged(seconds);
    emitPropertiesChanged({{QStringLiteral("TimerDurationSeconds"), seconds}});
  });
  connect(m_presentationTimer, &PresentationTimer::remainingSecondsChanged, this,
          [this](int seconds) {
    emit timerRemainingSecondsChanged(seconds);
    emitPropertiesChanged({{QStringLiteral("TimerRemainingSeconds"), seconds}});
  });
  const auto updateConnectedDevices = [this]() {
    const auto devices = connectedDevices();
    emit connectedDevicesChanged(devices);
    emitPropertiesChanged({{QStringLiteral("ConnectedDevices"), devices}});
    emitBatteryPropertiesChanged();
  };
  connect(m_spotlight, &Spotlight::deviceConnected, this, updateConnectedDevices);
  connect(m_spotlight, &Spotlight::anySpotlightDeviceConnectedChanged,
          this, &PresenterControl::watchBatteryChanges);
  watchBatteryChanges(m_spotlight->anySpotlightDeviceConnected());
  // deviceDisconnected is emitted before the device is removed from the list, so defer the update.
  connect(m_spotlight, &Spotlight::deviceDisconnected, this,
          [this, updateConnectedDevices]() { QTimer::singleShot(0, this, updateConnectedDevices); });
  const auto updatePresets = [this]() {
    if (!m_currentPreset.isEmpty() && !m_settings->presetModel()->hasPreset(m_currentPreset)) {
      clearCurrentPreset();
    }
    const auto presetNames = presets();
    emit presetsChanged(presetNames);
    emitPropertiesChanged({{QStringLiteral("Presets"), presetNames}});
  };
  connect(m_settings->presetModel(), &QAbstractItemModel::rowsInserted, this, updatePresets);
  connect(m_settings->presetModel(), &QAbstractItemModel::rowsRemoved, this, updatePresets);
  connect(m_settings->presetModel(), &QAbstractItemModel::modelReset, this, updatePresets);

  const auto settingsChanged = [this]() { clearCurrentPreset(); };
  connect(m_settings, &Settings::showSpotShadeChanged, this, settingsChanged);
  connect(m_settings, &Settings::spotSizeChanged, this, settingsChanged);
  connect(m_settings, &Settings::showCenterDotChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotSizeChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotColorChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotOpacityChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotModeChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotTrailEnabledChanged, this, settingsChanged);
  connect(m_settings, &Settings::dotMotionBlurChanged, this, settingsChanged);
  connect(m_settings, &Settings::shadeColorChanged, this, settingsChanged);
  connect(m_settings, &Settings::shadeOpacityChanged, this, settingsChanged);
  connect(m_settings, &Settings::cursorChanged, this, settingsChanged);
  connect(m_settings, &Settings::spotShapeChanged, this, settingsChanged);
  connect(m_settings, &Settings::spotRotationChanged, this, settingsChanged);
  connect(m_settings, &Settings::showBorderChanged, this, settingsChanged);
  connect(m_settings, &Settings::borderColorChanged, this, settingsChanged);
  connect(m_settings, &Settings::borderSizeChanged, this, settingsChanged);
  connect(m_settings, &Settings::borderOpacityChanged, this, settingsChanged);
  connect(m_settings, &Settings::zoomEnabledChanged, this, settingsChanged);
  connect(m_settings, &Settings::zoomFactorChanged, this, settingsChanged);
  connect(m_settings, &Settings::zoomModeChanged, this, settingsChanged);
  connect(m_settings, &Settings::multiScreenOverlayEnabledChanged, this, settingsChanged);

  for (const auto& shape : Settings::spotShapes()) {
    if (auto* shapeSettings = m_settings->shapeSettings(shape.name())) {
      connect(shapeSettings, &QQmlPropertyMap::valueChanged, this, settingsChanged);
    }
  }

  connect(m_settings, &Settings::presetLoaded, this, [this](const QString& preset) {
    if (m_currentPreset == preset) { return; }
    m_currentPreset = preset;
    emit currentPresetChanged(m_currentPreset);
    emitPropertiesChanged({{QStringLiteral("CurrentPreset"), m_currentPreset}});
  });
}

bool PresenterControl::registerObject()
{
  auto connection = QDBusConnection::sessionBus();
  m_objectRegistered = connection.registerObject(
    QString::fromLatin1(ObjectPath), this,
    QDBusConnection::ExportAdaptors);
  return m_objectRegistered;
}

void PresenterControl::unregisterObject()
{
  auto connection = QDBusConnection::sessionBus();
  if (m_objectRegistered) {
    connection.unregisterObject(QString::fromLatin1(ObjectPath));
    m_objectRegistered = false;
  }
}

bool PresenterControl::overlayEnabled() const
{
  return !m_settings->overlayDisabled();
}

bool PresenterControl::spotlightActive() const
{
  return m_spotlight->overlayShown();
}

QStringList PresenterControl::connectedDevices() const
{
  QStringList result;
  for (const auto& device : m_spotlight->connectedDevices()) {
    result.push_back(device.name);
  }
  return result;
}

QList<int> PresenterControl::connectedDeviceBatteryLevels() const
{
  QList<int> result;
  for (const auto& device : m_spotlight->connectedDevices())
  {
    const auto connection = m_spotlight->deviceConnection(device.id);
    result.push_back(connection ? bluezBatteryLevel(connection) : -1);
  }
  return result;
}

int PresenterControl::batteryLevel(const DeviceId& id) const
{
  const auto connection = m_spotlight->deviceConnection(id);
  return connection ? bluezBatteryLevel(connection) : -1;
}

QStringList PresenterControl::connectedDeviceBatteryStatuses() const
{
  // The battery status (charging etc.) is not reported by BlueZ, only the level.
  return QStringList(static_cast<qsizetype>(m_spotlight->connectedDevices().size()));
}

QStringList PresenterControl::presets() const
{
  QStringList result;
  for (const auto& preset : m_settings->presets()) {
    result.push_back(preset);
  }
  return result;
}

bool PresenterControl::timerEnabled() const
{
  return m_presentationTimer->enabled();
}

QString PresenterControl::timerState() const
{
  return m_presentationTimer->stateName();
}

int PresenterControl::timerDurationSeconds() const
{
  return m_presentationTimer->durationSeconds();
}

int PresenterControl::timerRemainingSeconds() const
{
  return m_presentationTimer->remainingSeconds();
}

bool PresenterControl::deviceNotification() const
{
  return m_settings->deviceNotification();
}

void PresenterControl::SetDeviceNotification(bool enabled)
{
  m_settings->setDeviceNotification(enabled);
}

bool PresenterControl::overlayToggleNotification() const
{
  return m_settings->overlayToggleNotification();
}

void PresenterControl::SetOverlayToggleNotification(bool enabled)
{
  m_settings->setOverlayToggleNotification(enabled);
}

void PresenterControl::SetOverlayEnabled(bool enabled)
{
  m_settings->setOverlayDisabled(!enabled);
}

void PresenterControl::ReportActiveWindow(const QString& windowClass, bool fullScreen)
{
  m_application->reportActiveWindow(windowClass, fullScreen);
}

void PresenterControl::NoteFocus(const QString& window)
{
  m_application->beginTextNote(window);
}

void PresenterControl::ReportWindows(const QString& windows)
{
  if (!m_application->m_autoPresentation) { return; }
  QList<std::pair<QString, QRect>> result;
  QStringList fullScreenClasses;
  for (const auto& entry : QJsonDocument::fromJson(windows.toUtf8()).array()) {
    const auto window = entry.toArray(); // [class, "x,y,width,height"]
    const auto values = window.at(1).toString().split(QLatin1Char(','));
    if (values.size() != 4) { continue; }
    result.push_back({window.at(0).toString(), QRect(values[0].toInt(), values[1].toInt(),
                                                     values[2].toInt(), values[3].toInt())});
    if (window.at(2).toBool()) { fullScreenClasses.push_back(window.at(0).toString()); }
  }
  m_application->m_autoPresentation->setWindows(result, fullScreenClasses);
}

void PresenterControl::ReportWindowMoved(const QString& windowClass,
                                         const QString& previousGeometry)
{
  const auto values = previousGeometry.split(QLatin1Char(','));
  if (values.size() != 4) { return; }
  m_application->reportWindowMoved(windowClass, QRect(values[0].toInt(), values[1].toInt(),
                                                      values[2].toInt(), values[3].toInt()));
}

void PresenterControl::KeepFocusReady()
{
  m_application->showPreferencesNow();
}

void PresenterControl::ReportPointerOverPreview(bool over)
{
  m_application->reportPointerOverPreview(over);
}

QVariantMap PresenterControl::presentationSettings() const
{
  // The first entry resets the presentation screen.
  QStringList screens{QString()}, screenLabels{QStringLiteral("None")};
  const auto area = m_settings->mirrorSourceRect();
  bool areaVisible = false;
  for (const auto screen : QGuiApplication::screens()) {
    const auto size = screen->geometry().size();
    screens.push_back(screen->name());
    screenLabels.push_back(QStringLiteral("%1 (%2×%3)").arg(screen->name()).arg(size.width())
                             .arg(size.height()));
    areaVisible = areaVisible || screen->geometry().intersects(area);
  }
  QStringList apps, appConditions;
  for (const auto& entry : m_settings->mirrorAutoApps()) {
    apps.push_back(auto_app::name(entry));
    appConditions.push_back(auto_app::condition(entry));
  }
  return {
    {QStringLiteral("enabled"), m_settings->mirrorEnabled()},
    {QStringLiteral("screens"), screens},
    {QStringLiteral("screenLabels"), screenLabels},
    {QStringLiteral("targetScreen"), m_settings->mirrorTargetScreen()},
    {QStringLiteral("area"), area.isEmpty() ? QString() : QStringLiteral("%1, %2, %3, %4")
       .arg(area.x()).arg(area.y()).arg(area.width()).arg(area.height())},
    {QStringLiteral("areaOutside"), !area.isEmpty() && !areaVisible},
    {QStringLiteral("frameShown"), !m_application->m_previewFrames.isEmpty()},
    {QStringLiteral("detection"), m_application->m_detectionState},
    {QStringLiteral("keepInside"), m_settings->mirrorKeepInside()},
    {QStringLiteral("autoDetectArea"), m_settings->mirrorAutoDetectArea()},
    {QStringLiteral("overlayTrigger"), m_settings->mirrorOverlayTrigger()},
    {QStringLiteral("autoEnabled"), m_settings->mirrorAutoEnabled()},
    {QStringLiteral("apps"), apps},
    {QStringLiteral("appConditions"), appConditions},
    {QStringLiteral("builtInApps"), auto_app::builtIn},
    {QStringLiteral("recentApps"), m_application->m_autoPresentation
       ? m_application->m_autoPresentation->recentWindowClasses() : QStringList()},
  };
}

void PresenterControl::SetPresentationSetting(const QString& key, const QDBusVariant& value)
{
  const auto v = value.variant();
  if (key == QLatin1String("enabled")) { m_settings->setMirrorEnabled(v.toBool()); }
  else if (key == QLatin1String("targetScreen")) { m_settings->setMirrorTargetScreen(v.toString()); }
  else if (key == QLatin1String("keepInside")) { m_settings->setMirrorKeepInside(v.toBool()); }
  else if (key == QLatin1String("autoDetectArea")) { m_settings->setMirrorAutoDetectArea(v.toBool()); }
  else if (key == QLatin1String("overlayTrigger")) { m_settings->setMirrorOverlayTrigger(v.toString()); }
  else if (key == QLatin1String("autoEnabled")) { m_settings->setMirrorAutoEnabled(v.toBool()); }
  else if (key == QLatin1String("frameShown")) { m_application->showPreviewFrame(v.toBool()); }
  else if (key == QLatin1String("addApp")) { m_settings->addMirrorAutoApp(v.toString()); }
  else if (key == QLatin1String("removeApp")) { m_settings->removeMirrorAutoApp(v.toString()); }
  else if (key == QLatin1String("appCondition")) { // "<window class>=<condition>"
    const auto entry = v.toString();
    if (auto_app::separator(entry) >= 0) {
      m_settings->setMirrorAutoAppCondition(auto_app::name(entry), auto_app::condition(entry));
    }
  }
  else if (key == QLatin1String("area")) { // "x, y, width, height", empty removes the area
    static const QRegularExpression format(QStringLiteral(
      "^\\s*(-?\\d{1,6})\\s*,\\s*(-?\\d{1,6})\\s*,\\s*(\\d{1,6})\\s*,\\s*(\\d{1,6})\\s*$"));
    const auto text = v.toString();
    const auto match = format.match(text);
    const QRect area(match.captured(1).toInt(), match.captured(2).toInt(),
                     match.captured(3).toInt(), match.captured(4).toInt());
    if (text.trimmed().isEmpty()) { m_settings->setMirrorSourceRect(QRect()); }
    else if (match.hasMatch() && !area.isEmpty()) { m_settings->setMirrorSourceRect(area); }
  }
  emitPresentationSettingsChanged(); // also if rejected, so that clients show the stored value
}

void PresenterControl::SelectPreviewArea()
{
  // Wait for the calling popup to close.
  QTimer::singleShot(400, m_application, &PresenterApplication::selectPreviewArea);
}

void PresenterControl::DetectPreviewArea()
{
  m_application->setDetectionState(QStringLiteral("searching"));
  // Wait for the calling popup to close: it must not cover the slide preview.
  QTimer::singleShot(600, m_application, [application = m_application]() {
    application->detectPreviewArea();
  });
}

void PresenterControl::emitPresentationSettingsChanged()
{
  const auto settings = presentationSettings();
  emit presentationSettingsChanged(settings);
  emitPropertiesChanged({{QStringLiteral("PresentationSettings"), settings}});
}

void PresenterControl::SetSpotlightActive(bool active)
{
  if (active) { m_spotlight->showOnRequest(); }
  else { m_spotlight->setSpotActive(false); }
}

bool PresenterControl::LoadPreset(const QString& preset)
{
  if (!m_settings->presetModel()->hasPreset(preset)) { return false; }
  m_settings->loadPreset(preset);
  return true;
}

void PresenterControl::SetTimerEnabled(bool enabled)
{
  m_presentationTimer->setEnabled(enabled);
}

void PresenterControl::StartTimer()
{
  m_presentationTimer->start();
}

void PresenterControl::RestartTimer()
{
  m_presentationTimer->restart();
}

void PresenterControl::ResetTimer()
{
  m_presentationTimer->reset();
}

void PresenterControl::SetTimerDurationSeconds(int seconds)
{
  m_presentationTimer->setDurationSeconds(seconds);
}

void PresenterControl::loadNextPreset()
{
  loadRelativePreset(1);
}

void PresenterControl::loadPreviousPreset()
{
  loadRelativePreset(-1);
}

// Started from the applet: the highlighter covers the panel, so it gets a button to end it.
void PresenterControl::StartHighlighter()
{
  m_application->startHighlighterWithExitButton();
}

void PresenterControl::AddTextNote()
{
  m_application->startTextNote();
}

void PresenterControl::ClearHighlighter()
{
  m_application->clearHighlighter();
}

void PresenterControl::ShowPreferences()
{
  m_application->showPreferences(true);
}

void PresenterControl::ShowAbout()
{
  m_application->showAbout();
}

void PresenterControl::ApplyCommands(const QStringList& commands)
{
  m_application->applyCommands(commands);
}

void PresenterControl::Quit()
{
  QCoreApplication::quit();
}

void PresenterControl::loadRelativePreset(int offset)
{
  const auto presetNames = presets();
  if (presetNames.isEmpty()) { return; }

  const auto currentIndex = presetNames.indexOf(m_currentPreset);
  qsizetype targetIndex = 0;
  if (offset < 0) {
    targetIndex = currentIndex <= 0 ? presetNames.size() - 1 : currentIndex - 1;
  } else {
    targetIndex = currentIndex < 0 || currentIndex == presetNames.size() - 1
                    ? 0
                    : currentIndex + 1;
  }
  LoadPreset(presetNames.at(targetIndex));
}

void PresenterControl::clearCurrentPreset()
{
  if (m_currentPreset.isEmpty()) { return; }
  m_currentPreset.clear();
  emit currentPresetChanged(m_currentPreset);
  emitPropertiesChanged({{QStringLiteral("CurrentPreset"), m_currentPreset}});
}

// Battery level changes of Bluetooth devices (BlueZ Battery1 interface). BlueZ reports changes
// of every Bluetooth device, so only listen while a presenter is connected.
void PresenterControl::watchBatteryChanges(bool watch)
{
  if (watch == m_watchingBattery) { return; }
  m_watchingBattery = watch;

  const auto service = QStringLiteral("org.bluez");
  const auto interface = QStringLiteral("org.freedesktop.DBus.Properties");
  const auto signal = QStringLiteral("PropertiesChanged");
  const auto slot = SLOT(onBluezPropertiesChanged(QString,QVariantMap,QStringList));
  auto bus = QDBusConnection::systemBus();
  if (watch) {
    bus.connect(service, QString(), interface, signal, this, slot);
  }
  else {
    bus.disconnect(service, QString(), interface, signal, this, slot);
  }
}

void PresenterControl::onBluezPropertiesChanged(const QString& interface, const QVariantMap&,
                                                 const QStringList&)
{
  if (interface == QLatin1String("org.bluez.Battery1")) { emitBatteryPropertiesChanged(); }
}

void PresenterControl::emitBatteryPropertiesChanged()
{
  const auto levels = connectedDeviceBatteryLevels();
  const auto statuses = connectedDeviceBatteryStatuses();
  emit connectedDeviceBatteryLevelsChanged(levels);
  emit connectedDeviceBatteryStatusesChanged(statuses);
  emitPropertiesChanged({
    {QStringLiteral("ConnectedDeviceBatteryLevels"), QVariant::fromValue(levels)},
    {QStringLiteral("ConnectedDeviceBatteryStatuses"), statuses}
  });
}

void PresenterControl::emitPropertiesChanged(const QVariantMap& changedProperties)
{
  if (!m_objectRegistered) { return; }
  auto message = QDBusMessage::createSignal(
    QString::fromLatin1(ObjectPath), QStringLiteral("org.freedesktop.DBus.Properties"),
    QStringLiteral("PropertiesChanged"));
  message << QString::fromLatin1(InterfaceName) << changedProperties << QStringList{};
  QDBusConnection::sessionBus().send(message);
}
