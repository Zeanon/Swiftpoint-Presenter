// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "spotlight.h"
#include "pointerlimit.h"

#include "device.h"
#include "presenter_device_debug.h"
#include "settings.h"
#include "virtualdevice.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QScreen>
#include <QSocketNotifier>
#include <QTimer>
#include <QVarLengthArray>

#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <iterator>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
  const auto hexId = formatHexId;

  constexpr int spotlightActiveTimeoutMs = 600;

  QElapsedTimer lastPresetAction; // last time a button preset was loaded
  QString currentPreset;          // last loaded preset (empty if unknown)
  DeviceId lastMovingDevice;      // device that last activated the spot
  bool heldButtonPreset = false;  // middle/back button held (Ctrl+P / Ctrl+L seen, no Ctrl+A yet)
  QElapsedTimer lastPresenterMove; // last movement of a presenter, see setPointerPosition()
  QElapsedTimer lastCorrection;    // last time the pointer was moved back into the area
  bool movedFromInside = false;    // the pointer was in the area when that movement began
  QElapsedTimer tappedAt;         // last time a short press ended overlay or highlighter
  QElapsedTimer heldReleased;     // valid while the kept overlay of a released button is shown
  uint16_t frontReplacedBy = 0;   // key sent instead of a held front or back button,
  uint16_t backReplacedBy = 0;    // so that its release is replaced too
  uint16_t swallowedKey = 0;      // swallowed button press: swallow its release too

  bool erasing = false; // highlighter: the right button is down for the held back button
  bool buttonHeld = false; // between the Ctrl+P / Ctrl+L of a held button and its Ctrl+A
  uint16_t tappedKey = 0; // swallowed short press over the preview, its release is still to come
  bool dropHeldRelease = false; // highlighter: the Ctrl+A of a held button is still to come

  // Button events that wait for the overlay to disappear, see below.
  bool delayingClicks = false;
  std::vector<std::pair<DeviceId, std::vector<input_event>>> delayedClicks;

  // The Swiftpoint ProPoint sends Ctrl+P (middle) / Ctrl+L (back) when a button is pressed and
  // held, and Ctrl+A when a held button is released again. The front button only moves the
  // pointer while held and sends no key event then. Pressed briefly, the front button is a left
  // click, the middle button Arrow Up and the back button a right click.
  bool isCtrlKeyPress(const input_event* ev, size_t num, uint16_t key)
  {
    bool ctrl = false, other = false;
    for (size_t i = 0; i < num; ++i) {
      if (ev[i].type != EV_KEY || ev[i].value != 1) { continue; }
      if (ev[i].code == KEY_LEFTCTRL || ev[i].code == KEY_RIGHTCTRL) { ctrl = true; }
      if (ev[i].code == key) { other = true; }
    }
    return ctrl && other;
  }

  // Key code of a configured preview_key, 0 for "unchanged"
  uint16_t keyCode(const QString& name)
  {
    struct Choice { const char* name; uint16_t code; };
    static constexpr Choice choices[] = {
      { preview_key::next, KEY_PAGEDOWN }, { preview_key::previous, KEY_PAGEUP },
      { preview_key::right, KEY_RIGHT }, { preview_key::left, KEY_LEFT },
      { preview_key::up, KEY_UP }, { preview_key::down, KEY_DOWN },
    };
    for (const auto& choice : choices) {
      if (name == QLatin1String(choice.name)) { return choice.code; }
    }
    return 0;
  }

  // Frame with a press of the key, or any frame with the key if pressedOnly is false.
  bool hasKey(const input_event* ev, size_t num, uint16_t key, bool pressedOnly = true)
  {
    for (size_t i = 0; i < num; ++i) {
      if (ev[i].type == EV_KEY && ev[i].code == key && (!pressedOnly || ev[i].value == 1)) {
        return true;
      }
    }
    return false;
  }

  // Frame that only contains the left button press or release (plus its scan code).
  // Returns the key value (1 = press, 0 = release) or -1 for any other frame.
  int leftButtonFrameValue(const input_event* ev, size_t num)
  {
    int value = -1;
    for (size_t i = 0; i < num; ++i) {
      if (ev[i].type == EV_KEY) {
        if (ev[i].code != BTN_LEFT) { return -1; }
        value = ev[i].value;
      }
      else if (ev[i].type != EV_MSC && ev[i].type != EV_SYN) { return -1; }
    }
    return value;
  }

} // end anonymous namespace


// -------------------------------------------------------------------------------------------------
Spotlight::Spotlight(QObject* parent, Options options, Settings* settings)
  : QObject(parent)
  , m_options(std::move(options))
  , m_activeTimer(new QTimer(this))
  , m_connectionTimer(new QTimer(this))
  , m_settings(settings)
{
  m_activeTimer->setSingleShot(true);
  m_activeTimer->setInterval(spotlightActiveTimeoutMs);

  connect(m_activeTimer, &QTimer::timeout, this, [this](){
    setSpotActive(false);
  });

  connect(m_settings, &Settings::presetLoaded, this, [](const QString& preset) {
    currentPreset = preset;
  });

  // When the spot gets inactive (e.g. button released), switch back to the device's default preset.
  connect(this, &Spotlight::spotActiveChanged, this, [this](bool active) {
    if (active) { return; }
    const auto defaultPreset = m_settings->deviceDefaultPreset(lastMovingDevice);
    if (defaultPreset.isEmpty() || defaultPreset == currentPreset) { return; }
    if (m_settings->presetModel()->hasPreset(defaultPreset)) { m_settings->loadPreset(defaultPreset); }
  });

  // The virtual devices are created with the first presenter, named like it (see
  // createVirtualDevices()).
  if (!m_options.enableUInput) {
    qCInfo(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("Virtual device initialization was skipped.");
  }

  m_connectionTimer->setSingleShot(true);
  // From detecting a change with inotify, the device needs some time to be ready for open,
  // otherwise opening the device will fail.
  // TODO: This interval seems to work, but it is arbitrary - there should be a better way.
  constexpr int delayedConnectionTimerIntervalMs = 800;
  m_connectionTimer->setInterval(delayedConnectionTimerIntervalMs);

  connect(m_connectionTimer, &QTimer::timeout, this, [this]() {
    qCDebug(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("New connection check triggered");
    connectDevices();
  });

  // Try to find already attached device(s) and connect to it.
  connectDevices();
  setupDevEventInotify();
}

// -------------------------------------------------------------------------------------------------
Spotlight::~Spotlight() = default;

// -------------------------------------------------------------------------------------------------
bool Spotlight::anySpotlightDeviceConnected() const
{
  for (const auto& dc : m_deviceConnections) {
    if (dc.second->subDeviceCount()) { return true; }
  }
  return false;
}

// -------------------------------------------------------------------------------------------------
uint32_t Spotlight::connectedDeviceCount() const
{
  uint32_t count = 0;
  for (const auto& dc : m_deviceConnections) {
    if (dc.second->subDeviceCount()) { ++count; }
  }
  return count;
}

// -------------------------------------------------------------------------------------------------
void Spotlight::setSpotActive(bool active)
{
  if (m_spotActive == active) { return; }
  m_spotActive = active;
  if (!m_spotActive) {
    m_shownOnRequest = false;
    m_activeTimer->stop();
    heldReleased.invalidate();
  }
  emit spotActiveChanged(m_spotActive);
}

// -------------------------------------------------------------------------------------------------
void Spotlight::setPointerPosition(const QPoint& pos)
{
  const bool wasKnown = m_pointerKnown;
  m_pointerPosition = pos;
  m_pointerKnown = true;

  // Only shortly after a movement of the presenter: another mouse may leave the area.
  constexpr qint64 correctionMs = 250;
  // Seen inside during the movement, or not seen at all before: it started from inside.
  if (!m_pointerArea.isEmpty() && lastPresenterMove.isValid()
      && lastPresenterMove.elapsed() <= correctionMs
      && (m_pointerArea.contains(pos) || !wasKnown)) { movedFromInside = true; }
  if (!m_virtualMouseDevice || m_pointerArea.isEmpty() || !lastPresenterMove.isValid()
      || lastPresenterMove.elapsed() > correctionMs
      || !movedFromInside) { return; } // a pointer that was outside before stays where it is
  // Once per position: wait for the real one after a correction.
  constexpr qint64 correctionPauseMs = 30;
  if (lastCorrection.isValid() && lastCorrection.elapsed() < correctionPauseMs) { return; }

  // Slightly less than needed: the compositor may enlarge the movement, the next position
  // then makes up for the rest. Not further than an overshoot of a fast movement can be.
  constexpr int maxCorrection = 200;
  const auto part = [maxCorrection](int d) { return std::clamp(d - d / 5, -maxCorrection, maxCorrection); };
  const int dx = part(std::clamp(pos.x(), m_pointerArea.left(), m_pointerArea.right()) - pos.x());
  const int dy = part(std::clamp(pos.y(), m_pointerArea.top(), m_pointerArea.bottom()) - pos.y());
  if (dx == 0 && dy == 0) { return; }
  lastCorrection.start();

  // In small steps: the acceleration of the compositor would enlarge one big step.
  constexpr int maxStep = 12;
  std::vector<input_event> events;
  const auto add = [&events](uint16_t code, int value) {
    input_event e = {};
    e.type = EV_REL; e.code = code; e.value = value;
    events.push_back(e);
  };
  for (int rx = dx, ry = dy; rx != 0 || ry != 0; ) {
    const int sx = std::clamp(rx, -maxStep, maxStep);
    const int sy = std::clamp(ry, -maxStep, maxStep);
    if (sx != 0) { add(REL_X, sx); }
    if (sy != 0) { add(REL_Y, sy); }
    input_event syn = {};
    syn.type = EV_SYN; syn.code = SYN_REPORT;
    events.push_back(syn);
    rx -= sx; ry -= sy;
  }
  m_pointerPosition += QPoint(dx, dy);
  m_virtualMouseDevice->emitEvents(events);
}

// -------------------------------------------------------------------------------------------------
void Spotlight::nudgePointer()
{
  if (!m_virtualMouseDevice) { return; }
  input_event events[4] = {};
  // At the right edge of the area or of the screen the first step would be cut off: start to
  // the left there.
  // Screens next to each other have no edge between them: only where no screen follows.
  const bool atEdge = m_pointerKnown
    && ((!m_pointerArea.isEmpty() && m_pointerPosition.x() >= m_pointerArea.right())
        || (QGuiApplication::screenAt(m_pointerPosition)
            && !QGuiApplication::screenAt(m_pointerPosition + QPoint(1, 0))));
  const int first = atEdge ? -1 : 1;
  events[0].type = EV_REL; events[0].code = REL_X; events[0].value = first;
  events[1].type = EV_SYN; events[1].code = SYN_REPORT;
  events[2].type = EV_REL; events[2].code = REL_X; events[2].value = -first;
  events[3].type = EV_SYN; events[3].code = SYN_REPORT;
  m_virtualMouseDevice->emitEvents(events, 4);
}

// -------------------------------------------------------------------------------------------------
void Spotlight::setErasing(bool pressed)
{
  if (erasing == pressed) { return; }
  erasing = pressed;
  if (!m_virtualMouseDevice) { return; }
  input_event events[2] = {};
  events[0].type = EV_KEY;
  events[0].code = BTN_RIGHT;
  events[0].value = pressed ? 1 : 0;
  events[1].type = EV_SYN;
  events[1].code = SYN_REPORT;
  m_virtualMouseDevice->emitEvents(events, 2);
}

// -------------------------------------------------------------------------------------------------
void Spotlight::setHighlighting(bool highlighting, bool selectingArea)
{
  // Nothing new, e.g. after a press ended the highlighter: the state of that press has to stay.
  if (m_highlighting == highlighting && m_selectingArea == (highlighting && selectingArea)) { return; }
  m_highlighting = highlighting;
  m_selectingArea = highlighting && selectingArea;
  heldButtonPreset = false;
  setErasing(false); // the button must not stay down
  swallowedKey = 0;
  frontReplacedBy = backReplacedBy = 0;
}

// -------------------------------------------------------------------------------------------------
void Spotlight::showOnRequest()
{
  m_shownOnRequest = true;
  m_activeTimer->stop(); // of a movement before
  if (m_spotActive) { emit spotActiveChanged(true); } // not shown yet while disabled
  else { setSpotActive(true); }
}

// -------------------------------------------------------------------------------------------------
bool Spotlight::overlayShown() const
{
  return m_spotActive && (!m_settings->overlayDisabled() || m_shownOnRequest);
}

// -------------------------------------------------------------------------------------------------
std::shared_ptr<DeviceConnection> Spotlight::deviceConnection(const DeviceId& deviceId)
{
  const auto find_it = m_deviceConnections.find(deviceId);
  return (find_it != m_deviceConnections.end()) ? find_it->second : std::shared_ptr<DeviceConnection>();
}

// -------------------------------------------------------------------------------------------------
std::vector<Spotlight::ConnectedDeviceInfo> Spotlight::connectedDevices() const
{
  std::vector<ConnectedDeviceInfo> devices;
  devices.reserve(m_deviceConnections.size());
  for (const auto& dc : m_deviceConnections) {
    devices.emplace_back(ConnectedDeviceInfo{ dc.first, dc.second->deviceName() });
  }
  return devices;
}

// -------------------------------------------------------------------------------------------------
// The virtual devices carry name, vendor, product and bus of the presenter's pointer device:
// the compositor then applies the settings made for that mouse (speed, acceleration, ...) to
// them, as the presenter itself is grabbed and no longer seen by it.
bool Spotlight::createVirtualDevices(const DeviceScan::Device& dev)
{
  if (!m_options.enableUInput || m_virtualMouseDevice) { return false; }

  QString name = dev.name;
  uint16_t bus = dev.id.busType == BusType::Bluetooth ? BUS_BLUETOOTH : BUS_USB;
  for (const auto& sub : dev.subDevices) {
    if (sub.type == DeviceScan::SubDevice::Type::Event && sub.hasRelativeEvents
        && !sub.inputName.isEmpty()) {
      name = sub.inputName;
      if (sub.inputBus != 0) { bus = sub.inputBus; }
      break;
    }
  }
  if (name.isEmpty()) { name = QStringLiteral("Swiftpoint_Presenter_virtual_mouse"); }

  const auto mouseName = name.toUtf8();
  const auto keyName = (name + QStringLiteral(" Keyboard")).toUtf8();
  m_virtualMouseDevice = VirtualDevice::create(VirtualDevice::Type::Mouse, mouseName.constData(),
                                               dev.id.vendorId, dev.id.productId, 1, bus);
  m_virtualKeyDevice = VirtualDevice::create(VirtualDevice::Type::Keyboard, keyName.constData(),
                                             dev.id.vendorId, dev.id.productId, 1, bus);
  return m_virtualMouseDevice != nullptr;
}

// -------------------------------------------------------------------------------------------------
// Without a presenter the virtual devices go away, they would only show up as a second mouse
// with the name of the presenter.
void Spotlight::removeVirtualDevicesIfIdle()
{
  if (!m_deviceConnections.empty() || m_connectionPending) { return; }
  m_virtualMouseDevice.reset();
  m_virtualKeyDevice.reset();
}

// -------------------------------------------------------------------------------------------------
int Spotlight::connectDevices()
{
  const auto scanResult = DeviceScan::getDevices(m_options.additionalDevices);

  for (const auto& dev : scanResult.devices)
  {
    // Only for a device that is new: a failure is not tried (and logged) again with every scan.
    const auto known = m_deviceConnections.find(dev.id);
    if ((known == m_deviceConnections.end() || !known->second) && createVirtualDevices(dev))
    {
      // The compositor needs a moment to know the new devices; events sent before are lost, and
      // the presenter is grabbed with the connection. So connect a little later.
      m_connectionPending = true;
      QTimer::singleShot(200, this, [this]() { m_connectionPending = false; connectDevices(); });
      continue;
    }
    auto& dc = m_deviceConnections[dev.id];
    if (!dc) {
      dc = std::make_shared<DeviceConnection>(
        dev.id, dev.getName(), m_virtualMouseDevice, m_virtualKeyDevice);
    }

    const bool anyConnectedBefore = anySpotlightDeviceConnected();
    for (const auto& scanSubDevice : dev.subDevices)
    {
      // Only input event devices are used, hidraw devices are not needed.
      if (scanSubDevice.type != DeviceScan::SubDevice::Type::Event) { continue; }

      // First: a connected device stays open, even if access is withdrawn (e.g. user switch).
      if (dc->hasSubDevice(scanSubDevice.deviceFile)) { continue; }

      if (!scanSubDevice.deviceReadable)
      {
        qCWarning(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("Sub-device not accessible: %1 (%2:%3) %4").arg(dc->deviceName()).arg(hexId(dev.id.vendorId)).arg(hexId(dev.id.productId)).arg(scanSubDevice.deviceFile);
        QTimer::singleShot(
          0, this,
          [this, name = dc->deviceName(), path = scanSubDevice.deviceFile]() {
            emit deviceAccessError(name, path);
          });
        continue;
      }

      auto subDeviceConnection = SubEventConnection::create(scanSubDevice, *dc);
      if (!subDeviceConnection || !addInputEventHandler(subDeviceConnection)) { continue; }

      dc->addSubDevice(std::move(subDeviceConnection));
      if (dc->subDeviceCount() == 1)
      {
        QTimer::singleShot(0, this,
        [this, id = dev.id, devName = dc->deviceName(), anyConnectedBefore](){
          qCInfo(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("Connected device: %1 (%2:%3)").arg(devName).arg(hexId(id.vendorId)).arg(hexId(id.productId));
          emit deviceConnected(id, devName);
          if (!anyConnectedBefore) { emit anySpotlightDeviceConnectedChanged(true); }
        });
      }

      qCDebug(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("Connected sub-device: %1 (%2:%3) %4").arg(dc->deviceName()).arg(hexId(dev.id.vendorId)).arg(hexId(dev.id.productId)).arg(scanSubDevice.deviceFile);
      emit subDeviceConnected(dev.id, dc->deviceName(), scanSubDevice.deviceFile);
    }

    if (dc->subDeviceCount() == 0) {
      m_deviceConnections.erase(dev.id);
    }
  }
  removeVirtualDevicesIfIdle();
  return m_deviceConnections.size();
}

// -------------------------------------------------------------------------------------------------
void Spotlight::removeDeviceConnection(const QString &devicePath)
{
  for (auto dc_it = m_deviceConnections.begin(); dc_it != m_deviceConnections.end(); )
  {
    if (!dc_it->second) {
      dc_it = m_deviceConnections.erase(dc_it);
      continue;
    }

    auto& dc = dc_it->second;
    if (dc->removeSubDevice(devicePath)) {
      emit subDeviceDisconnected(dc_it->first, dc->deviceName(), devicePath);
    }

    if (dc->subDeviceCount() == 0)
    {
      qCInfo(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("Disconnected device: %1 (%2:%3)").arg(dc->deviceName()).arg(hexId(dc_it->first.vendorId)).arg(hexId(dc_it->first.productId));
      emit deviceDisconnected(dc_it->first, dc->deviceName());
      dc_it = m_deviceConnections.erase(dc_it);
      setSpotActive(false); // no button can end an overlay that is kept anymore
      heldButtonPreset = false;
      setErasing(false); // nor release a held button
      dropHeldRelease = false;
      buttonHeld = false;
      tappedKey = 0;
      swallowedKey = 0; // its release will not come, the one of the next press must pass
      frontReplacedBy = backReplacedBy = 0;
    }
    else {
      ++dc_it;
    }
  }
  removeVirtualDevicesIfIdle();
}

// -------------------------------------------------------------------------------------------------
void Spotlight::applyPreset(const QString& preset)
{
  if (preset.isEmpty() || !m_settings->presetModel()->hasPreset(preset)) { return; }

  // Presets do not store the overlay state: a disabled overlay stays disabled.
  m_settings->loadPreset(preset);

  // The overlay (e.g. the zoom screen stream) is set up when the spot gets active. If the
  // spot is already active, set the overlay up again with the new preset settings.
  if (spotActive()) {
    QTimer::singleShot(0, this, [this]() {
      if (spotActive()) { emit spotActiveChanged(true); }
    });
  }
}

// -------------------------------------------------------------------------------------------------
// Removes configured wheel movements from the frame in the buffer and sends their keys.
void Spotlight::replaceWheel(SubEventConnection& connection)
{
  auto& buf = connection.inputBuffer();
  int direction = 0; // of the wheel: 1 up, -1 down
  int notches = 0;
  for (size_t i = 0; i < buf.pos(); ++i)
  {
    const auto& e = buf[i];
    if (e.type != EV_REL || (e.code != REL_WHEEL && e.code != REL_WHEEL_HI_RES)) { continue; }
    if (e.value != 0) { direction = e.value > 0 ? 1 : -1; }
    if (e.code == REL_WHEEL) { notches = std::abs(e.value); }
  }
  if (direction == 0) { return; }
  const auto key = m_settings->deviceWheelKey(connection.deviceId(), direction > 0);
  const auto code = keyCode(key); // 0 for "none": nothing is sent, the wheel just stops scrolling
  if (code == 0 && key != QLatin1String(preview_key::none)) { return; }

  // High resolution events without a full notch are dropped too, or they would still scroll.
  std::vector<input_event> rest;
  bool anyLeft = false; // something else than scan codes and the final EV_SYN
  for (size_t i = 0; i < buf.pos(); ++i)
  {
    const auto& e = buf[i];
    if (e.type == EV_REL && (e.code == REL_WHEEL || e.code == REL_WHEEL_HI_RES)) { continue; }
    if (e.type != EV_SYN && e.type != EV_MSC) { anyLeft = true; }
    rest.push_back(e);
  }

  if (const auto dc = deviceConnection(connection.deviceId()))
  {
    const auto syn = buf[buf.pos() - 1];
    for (int n = 0; code != 0 && n < notches; ++n)
    {
      for (const int value : {1, 0})
      {
        input_event events[2] = { syn, syn };
        events[0].type = EV_KEY;
        events[0].code = code;
        events[0].value = value;
        dc->forwardEvents(events, 2);
      }
      emit slideNavigationPressed();
    }
  }

  buf.reset();
  if (!anyLeft) { return; }
  for (const auto& e : rest)
  {
    buf.current() = e;
    ++buf;
  }
}

// -------------------------------------------------------------------------------------------------
bool Spotlight::pointerOverPreview() const
{
  if (!m_settings->mirrorEnabled()) { return false; }
  if (m_overPreview) { return *m_overPreview; }
  // Without KWin's report: the position last seen by our windows.
  return m_pointerKnown && m_settings->mirrorSourceRect().contains(m_pointerPosition);
}

// -------------------------------------------------------------------------------------------------
bool Spotlight::previewKeysActive() const
{
  return (m_presentationRunning && m_settings->previewKeysWhilePresenting())
    || pointerOverPreview();
}

// -------------------------------------------------------------------------------------------------
void Spotlight::onEventDataAvailable(int fd, SubEventConnection& connection)
{
  const bool isNonBlocking = connection.hasFlags(DeviceFlag::NonBlocking);
  while (true)
  {
    auto& buf = connection.inputBuffer();
    auto& ev = buf.current();
    if (::read(fd, &ev, sizeof(ev)) != sizeof(ev))
    {
      if (errno != EAGAIN)
      {
        const bool anyConnectedBefore = anySpotlightDeviceConnected();
        connection.disconnect();
        QTimer::singleShot(0, this, [this, devicePath=connection.path(), anyConnectedBefore](){
          removeDeviceConnection(devicePath);
          if (!anySpotlightDeviceConnected() && anyConnectedBefore) {
            emit anySpotlightDeviceConnectedChanged(false);
          }
        });
      }
      break;
    }
    ++buf;

    if (ev.type == EV_KEY && ev.value == 1
        && (ev.code == KEY_RIGHT || ev.code == KEY_LEFT
            || ev.code == KEY_PAGEDOWN || ev.code == KEY_PAGEUP)) {
      emit slideNavigationPressed();
    }

    if (ev.type == EV_SYN)
    {
      const auto& deviceId = connection.deviceId();

      // In presentation mode the scroll wheel can send keys instead of scrolling.
      // Not while the highlighter is on: the wheel then sets the thickness of the lines.
      if (!m_highlighting && (m_settings->mirrorEnabled()
          || (m_presentationRunning && m_settings->wheelWhilePresenting()))) {
        replaceWheel(connection);
      }
      if (buf.pos() == 0) { continue; }

      const auto &first_ev = buf[0];
      const bool isMouseMoveEvent = first_ev.type == EV_REL
                                    && (first_ev.code == REL_X || first_ev.code == REL_Y);

      if (isMouseMoveEvent)
      {
        // A movement after a pause begins where the pointer is now.
        if (!lastPresenterMove.isValid() || lastPresenterMove.elapsed() > 250) {
          movedFromInside = !m_pointerArea.isEmpty() && m_pointerKnown
                            && m_pointerArea.contains(m_pointerPosition);
        }
        lastPresenterMove.start();
        // Movement activates the spotlight.
        // Right after a short press ended the overlay, a movement of the hand must not bring
        // it back.
        constexpr qint64 tapQuietMs = 400;
        if (!m_highlighting && !spotActive() && !(tappedAt.isValid() && tappedAt.elapsed() < tapQuietMs))
        {
          lastMovingDevice = deviceId;
          const auto defaultPreset = m_settings->deviceDefaultPreset(deviceId);
          // The preset of an overlay that was ended before is replaced by the default one
          // before the overlay appears, not afterwards: that would show the old overlay for a
          // moment and set it up again, which flickers.
          // Not if the keys of a held middle or back button (Ctrl+P, Ctrl+L) come along: its own
          // preset follows, see below.
          if (!heldButtonPreset && !defaultPreset.isEmpty() && defaultPreset != currentPreset
              && !m_settings->overlayDisabled()
              && !hasKey(buf.data(), buf.pos(), KEY_P) && !hasKey(buf.data(), buf.pos(), KEY_L)) {
            applyPreset(defaultPreset);
          }
          setSpotActive(true);

          // Movement without a preset from a button press (front button): load the device's
          // default preset. Wait briefly, the middle and back button send their key event at
          // the same time as the movement starts.
          if (!heldButtonPreset && !defaultPreset.isEmpty() && defaultPreset != currentPreset)
          {
            constexpr int defaultPresetDelayMs = 80;
            constexpr qint64 presetActionGraceMs = 250;
            QTimer::singleShot(defaultPresetDelayMs, this, [this, defaultPreset]() {
              const bool presetActionRecent = lastPresetAction.isValid()
                && lastPresetAction.elapsed() < presetActionGraceMs;
              // Moving the pointer must not switch on an overlay that was disabled.
              if (!spotActive() || presetActionRecent || m_settings->overlayDisabled()
                  || defaultPreset == currentPreset) { return; }
              applyPreset(defaultPreset);
            });
          }
        }

        // The kept overlay of the middle or back button gives way to the default preset when the
        // pointer is moved again after the release. Not with the last movement of the release.
        constexpr qint64 releaseMovementMs = 150;
        if (spotActive() && heldReleased.isValid() && heldReleased.elapsed() > releaseMovementMs)
        {
          heldReleased.invalidate();
          const auto defaultPreset = m_settings->deviceDefaultPreset(deviceId);
          if (defaultPreset != currentPreset) { applyPreset(defaultPreset); }
        }

        // Either the overlay stays until a button is pressed, or it ends without movement.
        // While the default preset is active (front button, which sends no release event)
        // use a short timeout, so that the overlay disappears soon after the movement stops.
        // With another preset active (button with explicit release event) keep the long
        // timeout to survive short pauses while holding.
        if (m_settings->deviceKeepOverlay(deviceId)) {
          m_activeTimer->stop();
        }
        else {
          const auto defaultPreset = m_settings->deviceDefaultPreset(deviceId);
          m_activeTimer->start((!defaultPreset.isEmpty() && defaultPreset == currentPreset)
                               ? m_settings->deviceMovePresetTimeout(deviceId)
                               : spotlightActiveTimeoutMs);
        }
        // Scale the pointer movement (cursor speed while the overlay is enabled). The fractional
        // part is carried over to the next event, so slow movements are not lost.
        const int speed = (m_settings->overlayDisabled() && !m_highlighting) ? 100 : m_settings->deviceCursorSpeed(deviceId);
        if (speed != 100)
        {
          static double remainderX = 0.0, remainderY = 0.0;
          for (size_t i = 0; i < buf.pos(); ++i)
          {
            auto& e = buf[i];
            if (e.type != EV_REL || (e.code != REL_X && e.code != REL_Y)) { continue; }
            auto& remainder = (e.code == REL_X) ? remainderX : remainderY;
            const double scaled = e.value * (speed / 100.0) + remainder;
            const int whole = static_cast<int>(scaled);
            remainder = scaled - whole;
            e.value = whole;
          }
        }
        // Keep the pointer in the given area (presentation mode). The position is advanced here
        // until the overlay reports the real one again.
        if (!m_pointerArea.isEmpty() && m_pointerKnown)
        {
          for (size_t i = 0; i < buf.pos(); ++i)
          {
            auto& e = buf[i];
            if (e.type != EV_REL) { continue; }
            if (e.code == REL_X) {
              e.value = limitMovement(m_pointerPosition.x(), e.value,
                                      m_pointerArea.left(), m_pointerArea.right());
              m_pointerPosition.rx() += e.value;
            }
            else if (e.code == REL_Y) {
              e.value = limitMovement(m_pointerPosition.y(), e.value,
                                      m_pointerArea.top(), m_pointerArea.bottom());
              m_pointerPosition.ry() += e.value;
            }
          }
        }
        if (m_virtualMouseDevice) {
          m_virtualMouseDevice->emitEvents(buf.data(), buf.pos());
        }
      }
      else
      {
        struct ButtonKey { uint16_t key; DeviceButton button; };
        static constexpr ButtonKey buttonKeys[] = {
          { KEY_P, DeviceButton::Middle }, { KEY_L, DeviceButton::Back }, { KEY_A, DeviceButton::Front },
        };

        if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_P)
            || isCtrlKeyPress(buf.data(), buf.pos(), KEY_L)) { buttonHeld = true; }
        else if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_A)) { buttonHeld = false; }

        // Some settings of a short press over the slide preview are no keys.
        if (tappedKey != 0 && hasKey(buf.data(), buf.pos(), tappedKey, false)
            && !hasKey(buf.data(), buf.pos(), tappedKey))
        {
          tappedKey = 0;
          buf.reset();
          continue;
        }
        QString tapAction;
        uint16_t tapKey = 0;
        // Not for the left button press of the held middle button, which draws.
        if (!buttonHeld && previewKeysActive())
        {
          struct TapKey { uint16_t key; DeviceButton button; };
          static constexpr TapKey tapKeys[] = {
            { BTN_LEFT, DeviceButton::Front }, { KEY_UP, DeviceButton::Middle },
            { BTN_RIGHT, DeviceButton::Back },
          };
          for (const auto& tap : tapKeys)
          {
            if (!hasKey(buf.data(), buf.pos(), tap.key)) { continue; }
            tapKey = tap.key;
            tapAction = m_settings->devicePreviewKey(deviceId, tap.button);
          }
        }
        // A press that ends a kept overlay is handled further down.
        const bool keptShown = m_settings->deviceKeepOverlay(deviceId) && overlayShown();
        // Switches the highlighter on, and off again while the buttons draw and erase.
        const bool idle = !m_typingNote && !m_selectingArea;
        const bool actsOnDrawings = idle
                                    && !(keptShown && m_settings->deviceSwallowEndingPress(deviceId));
        const bool toggle = actsOnDrawings && tapAction == QLatin1String(preview_key::highlighter);
        const bool note = actsOnDrawings && tapAction == QLatin1String(preview_key::note);
        const bool clear = actsOnDrawings && tapAction == QLatin1String(preview_key::clear);
        // Not while drawing, the overlay does not show then: the press draws as usual.
        const bool overlay = idle && !m_highlighting
                             && tapAction == QLatin1String(preview_key::overlay);
        const bool ignore = tapAction == QLatin1String(preview_key::none)
                            && !m_highlighting && !keptShown;
        if (toggle || note || clear || overlay || ignore)
        {
          tappedKey = tapKey;
          if (toggle) { emit toggleHighlighterRequested(); }
          if (note) { emit textNoteRequested(); }
          if (clear)
          {
            if (keptShown) // as any short press, it also ends a kept overlay
            {
              tappedAt.start();
              setSpotActive(false);
            }
            emit clearHighlighterRequested();
          }
          if (overlay)
          {
            tappedAt.start(); // the movement of the hand must not bring back a hidden overlay
            emit toggleOverlayRequested();
          }
          buf.reset();
          continue;
        }

        // Optionally a short press also ends the highlighter, then it is handled like one that
        // ends a kept overlay. Not while a text note is typed or an area is selected.
        const bool endsHighlighter = m_highlighting && !m_typingNote && !m_selectingArea
          && !buttonHeld && m_settings->deviceEndHighlighterOnPress(deviceId)
          && (hasKey(buf.data(), buf.pos(), BTN_LEFT) || hasKey(buf.data(), buf.pos(), BTN_RIGHT)
              || hasKey(buf.data(), buf.pos(), KEY_UP));
        if (endsHighlighter)
        {
          setHighlighting(false); // right away, the release may already be waiting
          tappedAt.start(); // the movement of the hand must not bring up the overlay
          emit endHighlighterRequested();
        }

        if (m_highlighting)
        { // Held, the middle button sends Ctrl+P and a left button press, which draws. The back
          // button only sends Ctrl+L: press the right button for it, which erases, until the
          // Ctrl+A of the release. The keys are dropped.
          if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_P)
              || isCtrlKeyPress(buf.data(), buf.pos(), KEY_L)
              || isCtrlKeyPress(buf.data(), buf.pos(), KEY_A)) {
            if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_L)) { setErasing(true); }
            else if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_A)) { setErasing(false); }
            dropHeldRelease = !isCtrlKeyPress(buf.data(), buf.pos(), KEY_A);
            buf.reset();
            continue;
          }
          // A short press of the middle button must not move the area that is selected.
          if (m_selectingArea && hasKey(buf.data(), buf.pos(), KEY_UP)) {
            buf.reset();
            continue;
          }
          if (const auto dc = deviceConnection(deviceId)) {
            dc->forwardEvents(buf.data(), buf.pos());
          }
          buf.reset();
          continue;
        }

        // The highlighting ended while a button was held, e.g. the held back button cancelled
        // the area selection: the Ctrl+A of its release must not select all in the application.
        if (dropHeldRelease && isCtrlKeyPress(buf.data(), buf.pos(), KEY_A)) {
          dropHeldRelease = false;
          buf.reset();
          continue;
        }
        if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_P)
            || isCtrlKeyPress(buf.data(), buf.pos(), KEY_L)) { dropHeldRelease = false; }

        // While the middle button is held the ProPoint also sends a left button press.
        // Forwarded, it would start a drag and the compositor would keep the pointer focus on the
        // window below, so the overlay would not follow the pointer. Swallow it with its release.
        if (heldButtonPreset)
        {
          const int leftValue = leftButtonFrameValue(buf.data(), buf.pos());
          if (leftValue >= 0)
          {
            if (leftValue == 0) { heldButtonPreset = false; } // released: nothing left to swallow
            buf.reset();
            continue;
          }
        }
        const bool keepOverlay = m_settings->deviceKeepOverlay(deviceId);
        if (isCtrlKeyPress(buf.data(), buf.pos(), KEY_A))
        {
          // Not depending on heldButtonPreset: the middle button releases its left button first.
          if (keepOverlay && spotActive()) { heldReleased.start(); }
          heldButtonPreset = false;
        }

        bool consumed = false;
        for (const auto& bk : buttonKeys)
        {
          if (!isCtrlKeyPress(buf.data(), buf.pos(), bk.key)) { continue; }
          const auto preset = m_settings->deviceButtonPreset(deviceId, bk.button);
          if (preset.isEmpty() || !m_settings->presetModel()->hasPreset(preset)) { break; }

          // Ctrl+A is sent on release of a held button: back to the default preset, unless the
          // overlay of the released button is to be kept.
          if (bk.button == DeviceButton::Front) {
            heldButtonPreset = false;
            if (!keepOverlay && preset != currentPreset) { m_settings->loadPreset(preset); }
          } else {
            heldButtonPreset = true;
            lastPresetAction.restart();
            heldReleased.invalidate();
            applyPreset(preset);
            if (keepOverlay) { // stays after the button is released
              lastMovingDevice = deviceId; // whose default preset is restored afterwards
              m_activeTimer->stop();
              setSpotActive(true);
            }
          }
          consumed = true;
          break;
        }

        // Over the slide preview Impress changes no slides on what a short press sends, but it
        // does with the page keys of a keyboard: send those instead, as configured.
        std::vector<input_event> pageKey;
        if (!consumed)
        {
          const bool overPreview = previewKeysActive();
          const auto replacement = [this, &deviceId](DeviceButton button) {
            return keyCode(m_settings->devicePreviewKey(deviceId, button));
          };
          for (size_t i = 0; i < buf.pos(); ++i)
          {
            const auto& e = buf[i];
            if (e.type != EV_KEY) { continue; }
            uint16_t code = 0;
            if (e.code == BTN_LEFT || e.code == BTN_RIGHT)
            {
              auto& held = (e.code == BTN_LEFT) ? frontReplacedBy : backReplacedBy;
              if (e.value == 1) {
                held = overPreview ? replacement(e.code == BTN_LEFT ? DeviceButton::Front
                                                                    : DeviceButton::Back) : 0;
              }
              code = held;
              if (e.value == 0) { held = 0; }
            }
            else if (e.code == KEY_UP && overPreview) { code = replacement(DeviceButton::Middle); }
            if (code == 0) { continue; }
            pageKey.push_back(e);
            pageKey.back().code = code;
          }
          if (!pageKey.empty()) { pageKey.push_back(buf[buf.pos() - 1]); } // EV_SYN
        }

        // The release of a swallowed press
        if (swallowedKey != 0 && hasKey(buf.data(), buf.pos(), swallowedKey, false)
            && !hasKey(buf.data(), buf.pos(), swallowedKey))
        {
          swallowedKey = 0;
          frontReplacedBy = backReplacedBy = 0;
          buf.reset();
          continue;
        }

        // A short press of one of the three buttons ends a kept overlay. Unless it is swallowed,
        // the press still reaches the presentation: clicks only once the overlay or highlighter
        // window, which would get them, is gone.
        const bool click = hasKey(buf.data(), buf.pos(), BTN_LEFT)
                           || hasKey(buf.data(), buf.pos(), BTN_RIGHT);
        const bool endsOverlay = !consumed && keepOverlay && overlayShown()
                                 && (click || hasKey(buf.data(), buf.pos(), KEY_UP));
        if (endsOverlay)
        {
          tappedAt.start();
          setSpotActive(false);
        }
        if (endsOverlay || endsHighlighter)
        {
          if (m_settings->deviceSwallowEndingPress(deviceId)
              || tapAction == QLatin1String(preview_key::none))
          {
            swallowedKey = hasKey(buf.data(), buf.pos(), BTN_LEFT) ? BTN_LEFT
                           : hasKey(buf.data(), buf.pos(), BTN_RIGHT) ? BTN_RIGHT : KEY_UP;
            buf.reset();
            continue;
          }
          if (click && pageKey.empty())
          {
            emit overlayRemovalRequested();
            delayingClicks = true;
            constexpr int clickDelayMs = 80;
            QTimer::singleShot(clickDelayMs, Qt::PreciseTimer, this, [this]() {
              for (const auto& frame : delayedClicks) {
                if (const auto dc = deviceConnection(frame.first)) {
                  dc->forwardEvents(frame.second.data(), frame.second.size());
                }
              }
              delayedClicks.clear();
              delayingClicks = false;
            });
          }
        }

        if (!pageKey.empty())
        {
          if (const auto dc = deviceConnection(deviceId)) {
            dc->forwardEvents(pageKey.data(), pageKey.size());
          }
          emit slideNavigationPressed();
        }
        else if (!consumed)
        { // Forward all other events unchanged to the virtual devices.
          // The release of a delayed click has to wait too, to keep the order.
          if (delayingClicks && (hasKey(buf.data(), buf.pos(), BTN_LEFT, false)
                                 || hasKey(buf.data(), buf.pos(), BTN_RIGHT, false)))
          {
            delayedClicks.emplace_back(deviceId,
              std::vector<input_event>(buf.data(), buf.data() + buf.pos()));
          }
          else if (const auto dc = deviceConnection(deviceId)) {
            dc->forwardEvents(buf.data(), buf.pos());
          }
        }
      }
      buf.reset();
    }
    else if (buf.pos() >= buf.size())
    { // No idea if this will ever happen, but log it to make sure we get notified.
      qCWarning(PRESENTER_DEVICE_LOG).noquote() << "Discarded" << buf.size()
                                      << "input events without EV_SYN.";
      buf.reset();
    }

    if (!isNonBlocking) { break; }
  } // end while loop
}

// -------------------------------------------------------------------------------------------------
bool Spotlight::addInputEventHandler(std::shared_ptr<SubEventConnection> connection)
{
  if (!connection || connection->type() != ConnectionType::Event || !connection->isConnected()) {
    return false;
  }

  QSocketNotifier* const readNotifier = connection->socketReadNotifier();
  connect(readNotifier, &QSocketNotifier::activated, this,
  [this, connection=std::move(connection)](int fd) {
    onEventDataAvailable(fd, *connection);
  });

  return true;
}

// -------------------------------------------------------------------------------------------------
bool Spotlight::setupDevEventInotify()
{
  int fd = -1;
#if defined(IN_CLOEXEC)
  fd = inotify_init1(IN_CLOEXEC);
#endif
  if (fd == -1)
  {
    fd = inotify_init();
    if (fd == -1) {
      qCCritical(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("inotify_init() failed. Detection of new attached devices will not work.");
      return false;
    }
  }
  fcntl(fd, F_SETFD, FD_CLOEXEC);
  const int wd = inotify_add_watch(fd, "/dev/input", IN_CREATE | IN_ATTRIB | IN_DELETE);

  if (wd < 0) {
    qCCritical(PRESENTER_DEVICE_LOG).noquote() << QStringLiteral("inotify_add_watch for /dev/input returned with failure.");
    ::close(fd);
    return false;
  }

  const auto notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
  connect(notifier, &QSocketNotifier::activated, this, [this](int fd)
  {
    int bytesAvaibable = 0;
    if (ioctl(fd, FIONREAD, &bytesAvaibable) < 0 || bytesAvaibable <= 0) {
      return; // Error or no bytes available
    }
    QVarLengthArray<char, 2048> buffer(bytesAvaibable);
    const auto bytesRead = read(fd, buffer.data(), static_cast<size_t>(bytesAvaibable));
    const char* at = buffer.data();
    const char* const end = at + bytesRead;
    while (at < end)
    {
      const auto event = reinterpret_cast<const inotify_event*>(at);

      // An event of the directory itself has no name.
      if ((event->mask & (IN_CREATE | IN_ATTRIB)) && event->len > 0
          && QString(event->name).startsWith("event"))
      {
        // Trigger new device scan and connect if a new event device was created, or its
        // permissions changed: udev may grant access only some time after creating it.
        m_connectionTimer->start();
      }

      at += sizeof(inotify_event) + event->len;
    }
  });

  // The notifier is destroyed already: do not ask it for the descriptor.
  connect(notifier, &QSocketNotifier::destroyed, [fd]() { ::close(fd); });
  return true;
}
