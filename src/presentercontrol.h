// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QDBusVariant>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

class PresenterApplication;
class PresentationTimer;
class Settings;
class Spotlight;
struct DeviceId;

class PresenterControl : public QObject
{
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.swiftpoint.Presenter")
  Q_PROPERTY(bool TrayVisible READ trayVisible CONSTANT)
  Q_PROPERTY(bool OverlayEnabled READ overlayEnabled NOTIFY overlayEnabledChanged)
  Q_PROPERTY(bool OverlayToggleNotification READ overlayToggleNotification
             NOTIFY overlayToggleNotificationChanged)
  Q_PROPERTY(bool DeviceNotification READ deviceNotification NOTIFY deviceNotificationChanged)
  Q_PROPERTY(bool SpotlightActive READ spotlightActive NOTIFY spotlightActiveChanged)
  Q_PROPERTY(QStringList ConnectedDevices READ connectedDevices NOTIFY connectedDevicesChanged)
  Q_PROPERTY(QList<int> ConnectedDeviceBatteryLevels READ connectedDeviceBatteryLevels
             NOTIFY connectedDeviceBatteryLevelsChanged)
  Q_PROPERTY(QStringList ConnectedDeviceBatteryStatuses READ connectedDeviceBatteryStatuses
             NOTIFY connectedDeviceBatteryStatusesChanged)
  Q_PROPERTY(QStringList Presets READ presets NOTIFY presetsChanged)
  Q_PROPERTY(QString CurrentPreset READ currentPreset NOTIFY currentPresetChanged)
  Q_PROPERTY(bool TimerEnabled READ timerEnabled NOTIFY timerEnabledChanged)
  Q_PROPERTY(QString TimerState READ timerState NOTIFY timerStateChanged)
  Q_PROPERTY(int TimerDurationSeconds READ timerDurationSeconds NOTIFY timerDurationSecondsChanged)
  Q_PROPERTY(int TimerRemainingSeconds READ timerRemainingSeconds NOTIFY timerRemainingSecondsChanged)
  Q_PROPERTY(QVariantMap PresentationSettings READ presentationSettings
             NOTIFY presentationSettingsChanged)

public:
  static constexpr auto ServiceName = "org.swiftpoint.Presenter";
  static constexpr auto ObjectPath = "/org/swiftpoint/Presenter/Control";
  static constexpr auto InterfaceName = "org.swiftpoint.Presenter";

  PresenterControl(PresenterApplication* application, Settings* settings, Spotlight* spotlight,
                    PresentationTimer* presentationTimer, bool trayVisible);

  bool registerObject();
  void unregisterObject();

  bool trayVisible() const { return m_trayVisible; }
  bool overlayEnabled() const;
  bool overlayToggleNotification() const;
  bool deviceNotification() const;
  bool spotlightActive() const;
  QStringList connectedDevices() const;
  QList<int> connectedDeviceBatteryLevels() const;
  /// Battery level in percent, -1 if unknown.
  int batteryLevel(const DeviceId& id) const;
  QStringList connectedDeviceBatteryStatuses() const;
  QStringList presets() const;
  QString currentPreset() const { return m_currentPreset; }
  bool timerEnabled() const;
  QString timerState() const;
  int timerDurationSeconds() const;
  int timerRemainingSeconds() const;
  QVariantMap presentationSettings() const;
  void loadNextPreset();
  void loadPreviousPreset();

public slots:
  void SetOverlayEnabled(bool enabled);
  void SetOverlayToggleNotification(bool enabled);
  void SetDeviceNotification(bool enabled);
  void SetSpotlightActive(bool active);
  void ReportActiveWindow(const QString& windowClass, bool fullScreen); // from the KWin script
  void NoteFocus(const QString& window); // from the KWin script of a text note
  void ReportWindows(const QString& windows); // as above
  void ReportWindowMoved(const QString& windowClass, const QString& previousGeometry); // as above
  void KeepFocusReady(); // from the KWin script of PresenterApplication::showPreferencesBehind
  void ReportPointerOverPreview(bool over); // from the KWin script of updatePointerWatch()
  void SetPresentationSetting(const QString& key, const QDBusVariant& value);
  void SelectPreviewArea();
  void DetectPreviewArea();
  bool LoadPreset(const QString& preset);
  void SetTimerEnabled(bool enabled);
  void StartTimer();
  void RestartTimer();
  void ResetTimer();
  void SetTimerDurationSeconds(int seconds);
  void StartHighlighter();
  void AddTextNote();
  void ClearHighlighter();
  void ShowPreferences();
  void ShowAbout();
  void ApplyCommands(const QStringList& commands);
  void Quit();

signals:
  void overlayEnabledChanged(bool enabled);
  void overlayToggleNotificationChanged(bool enabled);
  void deviceNotificationChanged(bool enabled);
  void spotlightActiveChanged(bool active);
  void connectedDevicesChanged(const QStringList& devices);
  void connectedDeviceBatteryLevelsChanged(const QList<int>& levels);
  void connectedDeviceBatteryStatusesChanged(const QStringList& statuses);
  void presetsChanged(const QStringList& presets);
  void currentPresetChanged(const QString& preset);
  void timerEnabledChanged(bool enabled);
  void timerStateChanged(const QString& state);
  void timerDurationSecondsChanged(int seconds);
  void timerRemainingSecondsChanged(int seconds);
  void presentationSettingsChanged(const QVariantMap& settings);

private slots:
  void onBluezPropertiesChanged(const QString& interface, const QVariantMap& changed,
                                const QStringList& invalidated);

private:
  void watchBatteryChanges(bool watch);
  bool m_watchingBattery = false;
  void loadRelativePreset(int offset);
  void clearCurrentPreset();
  void emitBatteryPropertiesChanged();
  void emitPresentationSettingsChanged();
  void emitPropertiesChanged(const QVariantMap& changedProperties);

  PresenterApplication* const m_application;
  Settings* const m_settings;
  Spotlight* const m_spotlight;
  PresentationTimer* const m_presentationTimer;
  const bool m_trayVisible;
  QString m_currentPreset;
  bool m_objectRegistered = false;
};
