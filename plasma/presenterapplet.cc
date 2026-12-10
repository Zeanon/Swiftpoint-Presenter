// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "presenterapplet.h"

#include "presentercontrolinterface.h"

#include <KPluginFactory>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QTimer>

namespace {
constexpr auto serviceName = "org.swiftpoint.Presenter";
constexpr auto objectPath = "/org/swiftpoint/Presenter/Control";
}

PresenterApplet::PresenterApplet(QObject* parent, const KPluginMetaData& data,
                                   const QVariantList& args)
  : Plasma::Applet(parent, data, args)
  , m_serviceWatcher(new QDBusServiceWatcher(
      QString::fromLatin1(serviceName), QDBusConnection::sessionBus(),
      QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
      this))
{
  connect(m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered,
          this, &PresenterApplet::serviceRegistered);
  connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
          this, &PresenterApplet::serviceUnregistered);

  const auto bus = QDBusConnection::sessionBus();
  const auto registered = bus.interface()->isServiceRegistered(QString::fromLatin1(serviceName));
  if (registered.isValid() && registered.value()) {
    serviceRegistered(QString::fromLatin1(serviceName));
  }
}

void PresenterApplet::setDeviceNotification(bool enabled)
{
  if (m_interface) { m_interface->SetDeviceNotification(enabled); }
}

void PresenterApplet::setOverlayToggleNotification(bool enabled)
{
  if (m_interface) { m_interface->SetOverlayToggleNotification(enabled); }
}

void PresenterApplet::setOverlayEnabled(bool enabled)
{
  if (m_interface) { m_interface->SetOverlayEnabled(enabled); }
}

void PresenterApplet::setSpotlightActive(bool active)
{
  if (m_interface) { m_interface->SetSpotlightActive(active); }
}

void PresenterApplet::startHighlighter()
{
  if (m_interface) { m_interface->StartHighlighter(); }
}

void PresenterApplet::addTextNote()
{
  if (m_interface) { m_interface->AddTextNote(); }
}

void PresenterApplet::clearHighlighter()
{
  if (m_interface) { m_interface->ClearHighlighter(); }
}

void PresenterApplet::loadPreset(const QString& preset)
{
  if (m_interface) { m_interface->LoadPreset(preset); }
}

void PresenterApplet::setTimerEnabled(bool enabled)
{
  if (m_interface) { m_interface->SetTimerEnabled(enabled); }
}

void PresenterApplet::startTimer()
{
  if (m_interface) { m_interface->StartTimer(); }
}

void PresenterApplet::restartTimer()
{
  if (m_interface) { m_interface->RestartTimer(); }
}

void PresenterApplet::resetTimer()
{
  if (m_interface) { m_interface->ResetTimer(); }
}

void PresenterApplet::setTimerDurationSeconds(int seconds)
{
  if (m_interface) { m_interface->SetTimerDurationSeconds(seconds); }
}

void PresenterApplet::showPreferences()
{
  if (m_interface) { m_interface->ShowPreferences(); }
}

void PresenterApplet::showAbout()
{
  if (m_interface) { m_interface->ShowAbout(); }
}

void PresenterApplet::quitPresenter()
{
  if (m_interface) { m_interface->Quit(); }
}

void PresenterApplet::setPresentationSetting(const QString& key, const QVariant& value)
{
  if (m_interface) { m_interface->SetPresentationSetting(key, QDBusVariant(value)); }
}

void PresenterApplet::selectPreviewArea()
{
  if (m_interface) { m_interface->SelectPreviewArea(); }
}

void PresenterApplet::detectPreviewArea()
{
  if (m_interface) { m_interface->DetectPreviewArea(); }
}

void PresenterApplet::remotePresentationSettingsChanged(const QVariantMap& settings)
{
  if (m_presentation == settings) { return; }
  m_presentation = settings;
  emit presentationChanged();
}

void PresenterApplet::serviceRegistered(const QString& service)
{
  if (service != QString::fromLatin1(serviceName)) { return; }
  createInterface();
  if (!m_serviceAvailable) {
    m_serviceAvailable = true;
    emit serviceAvailableChanged();
  }
  QTimer::singleShot(0, this, &PresenterApplet::refresh);
}

void PresenterApplet::serviceUnregistered(const QString& service)
{
  if (service != QString::fromLatin1(serviceName)) { return; }
  delete m_interface;
  m_interface = nullptr;
  if (m_serviceAvailable) {
    m_serviceAvailable = false;
    emit serviceAvailableChanged();
  }
  resetState();
}

void PresenterApplet::remoteDeviceNotificationChanged(bool enabled)
{
  if (m_deviceNotification == enabled) { return; }
  m_deviceNotification = enabled;
  emit deviceNotificationChanged();
}

void PresenterApplet::remoteOverlayToggleNotificationChanged(bool enabled)
{
  if (m_overlayToggleNotification == enabled) { return; }
  m_overlayToggleNotification = enabled;
  emit overlayToggleNotificationChanged();
}

void PresenterApplet::remoteOverlayEnabledChanged(bool enabled)
{
  if (m_overlayEnabled == enabled) { return; }
  m_overlayEnabled = enabled;
  emit overlayEnabledChanged();
}

void PresenterApplet::remoteSpotlightActiveChanged(bool active)
{
  if (m_spotlightActive == active) { return; }
  m_spotlightActive = active;
  emit spotlightActiveChanged();
}

void PresenterApplet::remoteConnectedDevicesChanged(const QStringList& devices)
{
  if (m_connectedDevices == devices) { return; }
  m_connectedDevices = devices;
  emit connectedDevicesChanged();
}

void PresenterApplet::remoteConnectedDeviceBatteryLevelsChanged(const QList<int>& levels)
{
  if (m_connectedDeviceBatteryLevels == levels) { return; }
  m_connectedDeviceBatteryLevels = levels;
  emit connectedDeviceBatteryLevelsChanged();
}

void PresenterApplet::remoteConnectedDeviceBatteryStatusesChanged(const QStringList& statuses)
{
  if (m_connectedDeviceBatteryStatuses == statuses) { return; }
  m_connectedDeviceBatteryStatuses = statuses;
  emit connectedDeviceBatteryStatusesChanged();
}

void PresenterApplet::remotePresetsChanged(const QStringList& presets)
{
  if (m_presets == presets) { return; }
  m_presets = presets;
  emit presetsChanged();
}

void PresenterApplet::remoteCurrentPresetChanged(const QString& preset)
{
  if (m_currentPreset == preset) { return; }
  m_currentPreset = preset;
  emit currentPresetChanged();
}

void PresenterApplet::remoteTimerEnabledChanged(bool enabled)
{
  if (m_timerEnabled == enabled) { return; }
  m_timerEnabled = enabled;
  emit timerEnabledChanged();
}

void PresenterApplet::remoteTimerStateChanged(const QString& state)
{
  if (m_timerState == state) { return; }
  m_timerState = state;
  emit timerStateChanged();
}

void PresenterApplet::remoteTimerDurationSecondsChanged(int seconds)
{
  if (m_timerDurationSeconds == seconds) { return; }
  m_timerDurationSeconds = seconds;
  emit timerDurationSecondsChanged();
}

void PresenterApplet::remoteTimerRemainingSecondsChanged(int seconds)
{
  if (m_timerRemainingSeconds == seconds) { return; }
  m_timerRemainingSeconds = seconds;
  emit timerRemainingSecondsChanged();
}

void PresenterApplet::createInterface()
{
  delete m_interface;
  m_interface = new OrgSwiftpointPresenterInterface(
    QString::fromLatin1(serviceName), QString::fromLatin1(objectPath),
    QDBusConnection::sessionBus(), this);

  connect(m_interface, &OrgSwiftpointPresenterInterface::deviceNotificationChanged,
          this, &PresenterApplet::remoteDeviceNotificationChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::overlayToggleNotificationChanged,
          this, &PresenterApplet::remoteOverlayToggleNotificationChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::overlayEnabledChanged,
          this, &PresenterApplet::remoteOverlayEnabledChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::spotlightActiveChanged,
          this, &PresenterApplet::remoteSpotlightActiveChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::connectedDevicesChanged,
          this, &PresenterApplet::remoteConnectedDevicesChanged);
  connect(m_interface,
          &OrgSwiftpointPresenterInterface::connectedDeviceBatteryLevelsChanged,
          this, &PresenterApplet::remoteConnectedDeviceBatteryLevelsChanged);
  connect(m_interface,
          &OrgSwiftpointPresenterInterface::connectedDeviceBatteryStatusesChanged,
          this, &PresenterApplet::remoteConnectedDeviceBatteryStatusesChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::presetsChanged,
          this, &PresenterApplet::remotePresetsChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::currentPresetChanged,
          this, &PresenterApplet::remoteCurrentPresetChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::timerEnabledChanged,
          this, &PresenterApplet::remoteTimerEnabledChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::timerStateChanged,
          this, &PresenterApplet::remoteTimerStateChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::timerDurationSecondsChanged,
          this, &PresenterApplet::remoteTimerDurationSecondsChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::timerRemainingSecondsChanged,
          this, &PresenterApplet::remoteTimerRemainingSecondsChanged);
  connect(m_interface, &OrgSwiftpointPresenterInterface::presentationSettingsChanged,
          this, &PresenterApplet::remotePresentationSettingsChanged);
}

void PresenterApplet::refresh()
{
  if (!m_interface || !m_interface->isValid()) { return; }

  const bool trayVisible = m_interface->trayVisible();
  if (m_trayVisible != trayVisible) {
    m_trayVisible = trayVisible;
    emit trayVisibleChanged();
  }
  remoteOverlayEnabledChanged(m_interface->overlayEnabled());
  remoteOverlayToggleNotificationChanged(m_interface->overlayToggleNotification());
  remoteDeviceNotificationChanged(m_interface->deviceNotification());
  remoteSpotlightActiveChanged(m_interface->spotlightActive());
  remoteConnectedDevicesChanged(m_interface->connectedDevices());
  remoteConnectedDeviceBatteryLevelsChanged(m_interface->connectedDeviceBatteryLevels());
  remoteConnectedDeviceBatteryStatusesChanged(m_interface->connectedDeviceBatteryStatuses());
  remotePresetsChanged(m_interface->presets());
  remoteCurrentPresetChanged(m_interface->currentPreset());
  if (!m_timerAvailable) {
    m_timerAvailable = true;
    emit timerAvailableChanged();
  }
  remoteTimerEnabledChanged(m_interface->timerEnabled());
  remoteTimerStateChanged(m_interface->timerState());
  remoteTimerDurationSecondsChanged(m_interface->timerDurationSeconds());
  remoteTimerRemainingSecondsChanged(m_interface->timerRemainingSeconds());
  remotePresentationSettingsChanged(m_interface->presentationSettings());
}

void PresenterApplet::resetState()
{
  if (!m_trayVisible) {
    m_trayVisible = true;
    emit trayVisibleChanged();
  }
  remoteOverlayEnabledChanged(true);
  remoteOverlayToggleNotificationChanged(true);
  remoteDeviceNotificationChanged(true);
  remoteSpotlightActiveChanged(false);
  remoteConnectedDevicesChanged({});
  remoteConnectedDeviceBatteryLevelsChanged({});
  remoteConnectedDeviceBatteryStatusesChanged({});
  remotePresetsChanged({});
  remoteCurrentPresetChanged({});
  if (m_timerAvailable) {
    m_timerAvailable = false;
    emit timerAvailableChanged();
  }
  remoteTimerEnabledChanged(false);
  remoteTimerStateChanged(QStringLiteral("idle"));
  remoteTimerDurationSecondsChanged(15 * 60);
  remoteTimerRemainingSecondsChanged(15 * 60);
  remotePresentationSettingsChanged({});
}

K_PLUGIN_CLASS_WITH_JSON(PresenterApplet, "metadata.json")

#include "presenterapplet.moc"
