// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>

#include <map>
#include <memory>
#include <vector>

#include "asynchronous.h"
#include "devicescan.h"

class QTimer;
class Settings;
class VirtualDevice;
class DeviceConnection;
class SubEventConnection;

/// Class handling spotlight device connections and indicating if a device is sending
/// sending mouse move events.
class Spotlight : public QObject, public async::Async<Spotlight>
{
  Q_OBJECT

public:
  struct Options {
    bool enableUInput = true; // enable virtual uinput device
    std::vector<SupportedDevice> additionalDevices;
  };

  explicit Spotlight(QObject* parent, Options options, Settings* settings);
  virtual ~Spotlight();

  bool spotActive() const { return m_spotActive; }
  void setSpotActive(bool active);
  /// Shows the overlay even while it is disabled, until it ends the usual way.
  void showOnRequest();
  /// The spot is active and the overlay may appear.
  bool overlayShown() const;
  /// While the highlighter is on the buttons draw and erase instead of working with the spot.
  void setHighlighting(bool highlighting, bool selectingArea = false);
  /// While a text note is typed the buttons must not switch the highlighter.
  void setTypingNote(bool typing) { m_typingNote = typing; }

  /// Area the pointer is kept in while moving the device (empty: no limit).
  void setPointerArea(const QRect& area) { m_pointerArea = area; }
  /// Current global pointer position, as far as the overlay knows it.
  void setPointerPosition(const QPoint& pos) { m_pointerPosition = pos; m_pointerKnown = true; }

  struct ConnectedDeviceInfo {
    DeviceId id;
    QString name;
  };

  bool anySpotlightDeviceConnected() const;
  uint32_t connectedDeviceCount() const;
  std::vector<ConnectedDeviceInfo> connectedDevices() const;
  std::shared_ptr<DeviceConnection> deviceConnection(const DeviceId& deviceId);

signals:
  void deviceConnected(const DeviceId& id, const QString& name);
  void deviceDisconnected(const DeviceId& id, const QString& name);
  void subDeviceConnected(const DeviceId& id, const QString& name, const QString& path);
  void subDeviceDisconnected(const DeviceId& id, const QString& name, const QString& path);
  void deviceAccessError(const QString& name, const QString& path);
  void anySpotlightDeviceConnectedChanged(bool connected);
  void spotActiveChanged(bool isActive);
  void slideNavigationPressed();
  void toggleHighlighterRequested();
  /// The overlay windows must disappear right away: a click is about to be passed on.
  void overlayRemovalRequested();

private:
  bool pointerOverPreview() const;
  enum class ConnectionResult { CouldNotOpen, NotASpotlightDevice, Connected };
  ConnectionResult connectSpotlightDevice(const QString& devicePath, bool verbose = false);

  bool addInputEventHandler(std::shared_ptr<SubEventConnection> connection);
  void applyPreset(const QString& preset);

  bool setupDevEventInotify();
  int connectDevices();
  void removeDeviceConnection(const QString& devicePath);
  void onEventDataAvailable(int fd, SubEventConnection& connection);
  void replaceWheel(SubEventConnection& connection);

  const Options m_options;
  std::map<DeviceId, std::shared_ptr<DeviceConnection>> m_deviceConnections;
  std::vector<DeviceId> m_activeDeviceIds;

  QTimer* m_activeTimer = nullptr;
  QTimer* m_connectionTimer = nullptr;
  bool m_spotActive = false;
  bool m_shownOnRequest = false;
  bool m_highlighting = false;
  bool m_typingNote = false;
  bool m_selectingArea = false;
  void setErasing(bool pressed);
  QRect m_pointerArea;
  QPoint m_pointerPosition;
  bool m_pointerKnown = false;
  std::shared_ptr<VirtualDevice> m_virtualMouseDevice;
  std::shared_ptr<VirtualDevice> m_virtualKeyDevice;
  Settings* m_settings = nullptr;
};
