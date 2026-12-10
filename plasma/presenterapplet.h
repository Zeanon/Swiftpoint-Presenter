// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <Plasma/Applet>

#include <QList>
#include <QStringList>
#include <QVariantMap>

class QDBusServiceWatcher;
class OrgSwiftpointPresenterInterface;

class PresenterApplet : public Plasma::Applet
{
  Q_OBJECT
  Q_PROPERTY(bool serviceAvailable READ serviceAvailable NOTIFY serviceAvailableChanged)
  Q_PROPERTY(bool timerAvailable READ timerAvailable NOTIFY timerAvailableChanged)
  Q_PROPERTY(bool trayVisible READ trayVisible NOTIFY trayVisibleChanged)
  Q_PROPERTY(bool overlayEnabled READ overlayEnabled NOTIFY overlayEnabledChanged)
  Q_PROPERTY(bool deviceNotification READ deviceNotification NOTIFY deviceNotificationChanged)
  Q_PROPERTY(bool overlayToggleNotification READ overlayToggleNotification
             NOTIFY overlayToggleNotificationChanged)
  Q_PROPERTY(bool spotlightActive READ spotlightActive NOTIFY spotlightActiveChanged)
  Q_PROPERTY(QStringList connectedDevices READ connectedDevices NOTIFY connectedDevicesChanged)
  Q_PROPERTY(QList<int> connectedDeviceBatteryLevels READ connectedDeviceBatteryLevels
             NOTIFY connectedDeviceBatteryLevelsChanged)
  Q_PROPERTY(QStringList connectedDeviceBatteryStatuses READ connectedDeviceBatteryStatuses
             NOTIFY connectedDeviceBatteryStatusesChanged)
  Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
  Q_PROPERTY(QString currentPreset READ currentPreset NOTIFY currentPresetChanged)
  Q_PROPERTY(bool timerEnabled READ timerEnabled NOTIFY timerEnabledChanged)
  Q_PROPERTY(QString timerState READ timerState NOTIFY timerStateChanged)
  Q_PROPERTY(int timerDurationSeconds READ timerDurationSeconds NOTIFY timerDurationSecondsChanged)
  Q_PROPERTY(int timerRemainingSeconds READ timerRemainingSeconds NOTIFY timerRemainingSecondsChanged)
  Q_PROPERTY(QVariantMap presentation READ presentation NOTIFY presentationChanged)

public:
  PresenterApplet(QObject* parent, const KPluginMetaData& data, const QVariantList& args);

  bool serviceAvailable() const { return m_serviceAvailable; }
  bool timerAvailable() const { return m_timerAvailable; }
  bool trayVisible() const { return m_trayVisible; }
  bool overlayEnabled() const { return m_overlayEnabled; }
  bool overlayToggleNotification() const { return m_overlayToggleNotification; }
  bool deviceNotification() const { return m_deviceNotification; }
  bool spotlightActive() const { return m_spotlightActive; }
  QStringList connectedDevices() const { return m_connectedDevices; }
  QList<int> connectedDeviceBatteryLevels() const { return m_connectedDeviceBatteryLevels; }
  QStringList connectedDeviceBatteryStatuses() const { return m_connectedDeviceBatteryStatuses; }
  QStringList presets() const { return m_presets; }
  QString currentPreset() const { return m_currentPreset; }
  bool timerEnabled() const { return m_timerEnabled; }
  QString timerState() const { return m_timerState; }
  int timerDurationSeconds() const { return m_timerDurationSeconds; }
  int timerRemainingSeconds() const { return m_timerRemainingSeconds; }
  QVariantMap presentation() const { return m_presentation; }

  Q_INVOKABLE void setPresentationSetting(const QString& key, const QVariant& value);
  Q_INVOKABLE void selectPreviewArea();
  Q_INVOKABLE void detectPreviewArea();

  Q_INVOKABLE void setOverlayEnabled(bool enabled);
  Q_INVOKABLE void setOverlayToggleNotification(bool enabled);
  Q_INVOKABLE void setDeviceNotification(bool enabled);
  Q_INVOKABLE void setSpotlightActive(bool active);
  Q_INVOKABLE void loadPreset(const QString& preset);
  Q_INVOKABLE void setTimerEnabled(bool enabled);
  Q_INVOKABLE void startTimer();
  Q_INVOKABLE void restartTimer();
  Q_INVOKABLE void resetTimer();
  Q_INVOKABLE void setTimerDurationSeconds(int seconds);
  Q_INVOKABLE void startHighlighter();
  Q_INVOKABLE void addTextNote();
  Q_INVOKABLE void clearHighlighter();
  Q_INVOKABLE void showPreferences();
  Q_INVOKABLE void showAbout();
  Q_INVOKABLE void quitPresenter();

signals:
  void serviceAvailableChanged();
  void timerAvailableChanged();
  void trayVisibleChanged();
  void overlayEnabledChanged();
  void overlayToggleNotificationChanged();
  void deviceNotificationChanged();
  void spotlightActiveChanged();
  void connectedDevicesChanged();
  void connectedDeviceBatteryLevelsChanged();
  void connectedDeviceBatteryStatusesChanged();
  void presetsChanged();
  void currentPresetChanged();
  void timerEnabledChanged();
  void timerStateChanged();
  void timerDurationSecondsChanged();
  void timerRemainingSecondsChanged();
  void presentationChanged();

private slots:
  void serviceRegistered(const QString& service);
  void serviceUnregistered(const QString& service);
  void remoteOverlayEnabledChanged(bool enabled);
  void remoteOverlayToggleNotificationChanged(bool enabled);
  void remoteDeviceNotificationChanged(bool enabled);
  void remoteSpotlightActiveChanged(bool active);
  void remoteConnectedDevicesChanged(const QStringList& devices);
  void remoteConnectedDeviceBatteryLevelsChanged(const QList<int>& levels);
  void remoteConnectedDeviceBatteryStatusesChanged(const QStringList& statuses);
  void remotePresetsChanged(const QStringList& presets);
  void remoteCurrentPresetChanged(const QString& preset);
  void remoteTimerEnabledChanged(bool enabled);
  void remoteTimerStateChanged(const QString& state);
  void remoteTimerDurationSecondsChanged(int seconds);
  void remoteTimerRemainingSecondsChanged(int seconds);
  void remotePresentationSettingsChanged(const QVariantMap& settings);

private:
  void createInterface();
  void refresh();
  void resetState();

  QDBusServiceWatcher* m_serviceWatcher = nullptr;
  OrgSwiftpointPresenterInterface* m_interface = nullptr;
  bool m_serviceAvailable = false;
  bool m_timerAvailable = false;
  bool m_trayVisible = true;
  bool m_overlayEnabled = true;
  bool m_overlayToggleNotification = true;
  bool m_deviceNotification = true;
  bool m_spotlightActive = false;
  QStringList m_connectedDevices;
  QList<int> m_connectedDeviceBatteryLevels;
  QStringList m_connectedDeviceBatteryStatuses;
  QStringList m_presets;
  QString m_currentPreset;
  bool m_timerEnabled = false;
  QString m_timerState = QStringLiteral("idle");
  int m_timerDurationSeconds = 15 * 60;
  int m_timerRemainingSeconds = 15 * 60;
  QVariantMap m_presentation; // empty while the application is not running
};
