// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#include "autopresentation.h"

#include "presenter_main_debug.h"
#include "settings.h"
#include "spotlight.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QGuiApplication>
#include <QFile>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>

namespace {
  const auto scriptName = QStringLiteral("swiftpoint-presenter-activewindow");
  const auto policyAgentService = QStringLiteral("org.kde.Solid.PowerManagement.PolicyAgent");
  const auto policyAgentPath = QStringLiteral("/org/kde/Solid/PowerManagement/PolicyAgent");
  const auto propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");

  QDBusMessage scriptingCall(const QString& method, const QVariantList& arguments = {})
  {
    auto message = QDBusMessage::createMethodCall(
      QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
      QStringLiteral("org.kde.kwin.Scripting"), method);
    message.setArguments(arguments);
    return QDBusConnection::sessionBus().call(message, QDBus::Block, 2000);
  }

  // With duplicated screens all screens show the same area: there is no separate presenter view.
  bool hasExtendedScreens()
  {
    const auto screens = QGuiApplication::screens();
    return std::any_of(screens.cbegin(), screens.cend(), [&screens](const QScreen* screen) {
      return !screen->geometry().intersects(screens.first()->geometry());
    });
  }

  // Panel, popups, desktop and our own windows: with the focus there the presentation goes on.
  bool isShellWindow(const QString& windowClass)
  {
    return windowClass.isEmpty()
      || windowClass.contains(QLatin1String("plasmashell"), Qt::CaseInsensitive)
      || windowClass.contains(QLatin1String("swiftpoint"), Qt::CaseInsensitive);
  }
}

// -------------------------------------------------------------------------------------------------
AutoPresentation::AutoPresentation(Settings* settings, Spotlight* spotlight, QObject* parent)
  : QObject(parent)
  , m_settings(settings)
  , m_spotlight(spotlight)
{
  // Switching the automatic mode off and on starts over, also with a mode switched off by hand.
  connect(m_settings, &Settings::mirrorAutoEnabledChanged, this, [this]() { m_dismissed = false; });
  connect(m_settings, &Settings::mirrorAutoEnabledChanged, this, &AutoPresentation::updateDetection);
  connect(m_settings, &Settings::mirrorAutoOverlayChanged, this, &AutoPresentation::updateDetection);
  connect(m_settings, &Settings::previewKeysWhilePresentingChanged, this, &AutoPresentation::updateDetection);
  connect(m_settings, &Settings::wheelWhilePresentingChanged, this, &AutoPresentation::updateDetection);
  connect(m_spotlight, &Spotlight::anySpotlightDeviceConnectedChanged,
          this, &AutoPresentation::updateDetection);
  connect(m_settings, &Settings::mirrorAutoAppsChanged, this, &AutoPresentation::apply);

  // Not queued: m_applying tells apart our own changes.
  connect(m_settings, &Settings::mirrorEnabledChanged,
          this, &AutoPresentation::onMirrorEnabledChanged);

  // Moved windows are also of interest while the mode is on and the area is detected. Queued: the
  // mode may just be switched on by apply().
  connect(m_settings, &Settings::mirrorEnabledChanged,
          this, &AutoPresentation::updateDetection, Qt::QueuedConnection);
  connect(m_settings, &Settings::mirrorAutoDetectAreaChanged,
          this, &AutoPresentation::updateDetection, Qt::QueuedConnection);

  // A restarted KWin has lost the script.
  const auto kwin = new QDBusServiceWatcher(QStringLiteral("org.kde.KWin"),
    QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
  connect(kwin, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
    m_scriptLoaded = false;
    reloadScript(5);
  });

  updateDetection();
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::updateInhibitions()
{
  if (!detectionEnabled()) { return; }

  auto message = QDBusMessage::createMethodCall(
    policyAgentService, policyAgentPath, propertiesInterface, QStringLiteral("Get"));
  message.setArguments({policyAgentService, QStringLiteral("RequestedInhibitions")});
  const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 2000);

  bool running = false;
  if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
  {
    // a(ssssu): what, who, why, mode, flags
    const auto list = reply.arguments().first().value<QDBusVariant>().variant().value<QDBusArgument>();
    list.beginArray();
    while (!list.atEnd()) {
      QString what, who, why, mode;
      uint flags = 0;
      list.beginStructure();
      list >> what >> who >> why >> mode >> flags;
      list.endStructure();
      running = running || why.contains(QStringLiteral("present"), Qt::CaseInsensitive)
                        || why.contains(QStringLiteral("präsent"), Qt::CaseInsensitive);
    }
    list.endArray();
  }

  if (running == m_presentationRunning) { return; }
  m_presentationRunning = running;
  apply();
  if (!running) { emit presentationEnded(); }
}

// -------------------------------------------------------------------------------------------------
AutoPresentation::~AutoPresentation()
{
  unloadScript();
  if (m_enabledByUs) { m_settings->setMirrorEnabled(false); }
  m_spotlight->setPresentationRunning(false);
  if (m_presenting) { emit presentingChanged(false); }
}

// -------------------------------------------------------------------------------------------------
bool AutoPresentation::detectionEnabled() const
{
  return (m_settings->mirrorAutoEnabled() || m_settings->mirrorAutoOverlay()
          || m_settings->previewKeysWhilePresenting() || m_settings->wheelWhilePresenting()
          || (m_settings->mirrorEnabled() && m_settings->mirrorAutoDetectArea()))
    && m_spotlight->anySpotlightDeviceConnected();
}

// -------------------------------------------------------------------------------------------------
bool AutoPresentation::appInForeground() const
{
  const auto apps = m_settings->mirrorAutoApps();
  return !m_windowClass.isEmpty() && std::any_of(apps.cbegin(), apps.cend(),
    [this](const QString& app) {
      return auto_app::condition(app) != auto_app::off
        && auto_app::matches(auto_app::name(app), m_windowClass);
    });
}

// -------------------------------------------------------------------------------------------------
QList<QRect> AutoPresentation::appWindows() const
{
  const auto apps = m_settings->mirrorAutoApps();
  QList<QRect> result;
  for (const auto& [windowClass, geometry] : m_windows) {
    if (std::any_of(apps.cbegin(), apps.cend(), [&windowClass](const QString& app) {
          return auto_app::matches(auto_app::name(app), windowClass);
        })) {
      result.push_back(geometry);
    }
  }
  return result;
}

// -------------------------------------------------------------------------------------------------
// One of the entries matching the window has its condition met.
bool AutoPresentation::conditionMet(const QString& windowClass, bool fullScreen) const
{
  const auto apps = m_settings->mirrorAutoApps();
  return !windowClass.isEmpty() && std::any_of(apps.cbegin(), apps.cend(),
    [this, &windowClass, fullScreen](const QString& app) {
      if (!auto_app::matches(auto_app::name(app), windowClass)) { return false; }
      const auto condition = auto_app::condition(app);
      return condition == auto_app::foreground
        // Also a slide show of the application while its preview has the focus.
        || (condition == auto_app::fullscreen
            && (fullScreen || m_fullScreenClasses.contains(windowClass)))
        || (condition == auto_app::presentation && m_presentationRunning);
    });
}

// -------------------------------------------------------------------------------------------------
bool AutoPresentation::hasWindow(const QString& windowClass) const
{
  return std::any_of(m_windows.cbegin(), m_windows.cend(),
    [&windowClass](const auto& window) { return window.first == windowClass; });
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::updateDetection()
{
  watchSystem(detectionEnabled());
  if (detectionEnabled()) {
    updateInhibitions();
    loadScript(); // reports the active window right away
    apply();
  }
  else {
    unloadScript();
    m_windows.clear(); // would get outdated
    m_fullScreenClasses.clear();
    m_windowClass.clear();
    m_appClass.clear();
    m_presentationRunning = false;
    apply();
    emit activeWindowChanged();
  }
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::watchScreen(const QScreen* screen)
{
  connect(screen, &QScreen::geometryChanged, this, &AutoPresentation::apply, Qt::UniqueConnection);
}

// -------------------------------------------------------------------------------------------------
// Screen changes and the screen locking blocks are only of interest while detecting.
void AutoPresentation::watchSystem(bool watch)
{
  if (watch == m_watching) { return; }
  m_watching = watch;

  auto bus = QDBusConnection::sessionBus();
  const auto signal = QStringLiteral("PropertiesChanged");
  if (!watch) {
    bus.disconnect(policyAgentService, policyAgentPath, propertiesInterface, signal,
                   this, SLOT(updateInhibitions()));
    disconnect(qGuiApp, nullptr, this, nullptr);
    for (const auto screen : QGuiApplication::screens()) { disconnect(screen, nullptr, this, nullptr); }
    return;
  }

  // Apply again when screens are added, removed or rearranged (duplicated <-> extended).
  for (const auto screen : QGuiApplication::screens()) { watchScreen(screen); }
  connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](const QScreen* screen) {
    watchScreen(screen);
    apply();
  });
  connect(qGuiApp, &QGuiApplication::screenRemoved, this, &AutoPresentation::apply, Qt::QueuedConnection);

  // Presentation programs block the screen locking while a slide show runs (LibreOffice with
  // the reason "presentation"). Plasma lists these blocks and signals changes.
  bus.connect(policyAgentService, policyAgentPath, propertiesInterface, signal,
              this, SLOT(updateInhibitions()));
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::loadScript()
{
  if (m_scriptLoaded) { return; }

  // KWin needs a file on disk.
  const QDir dir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
  const auto path = dir.filePath(QStringLiteral("activewindow.js"));
  dir.mkpath(QStringLiteral("."));
  QFile::remove(path);
  if (!QFile::copy(QStringLiteral(":/activewindow.js"), path)) {
    qCWarning(PRESENTER_MAIN_LOG) << "Could not write the KWin script to" << path;
    return;
  }

  scriptingCall(QStringLiteral("unloadScript"), {scriptName}); // left over from a crash
  const auto reply = scriptingCall(QStringLiteral("loadScript"), {path, scriptName});
  if (reply.type() == QDBusMessage::ErrorMessage) {
    qCWarning(PRESENTER_MAIN_LOG) << "Could not load the KWin script:" << reply.errorMessage();
    return;
  }
  scriptingCall(QStringLiteral("start"));
  m_scriptLoaded = true;
}

// -------------------------------------------------------------------------------------------------
// A KWin that just started may not take scripts yet, or not answer at all: ask without blocking
// first, loadScript() waits for its replies.
void AutoPresentation::reloadScript(int attempts)
{
  if (!detectionEnabled()) { return; }

  auto message = QDBusMessage::createMethodCall(
    QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
    QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("isScriptLoaded"));
  message.setArguments({scriptName});
  auto* watcher = new QDBusPendingCallWatcher(
    QDBusConnection::sessionBus().asyncCall(message, 2000), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, attempts](QDBusPendingCallWatcher* call) {
    call->deleteLater();
    if (!detectionEnabled()) { return; }
    if (!call->isError()) { loadScript(); }
    if (!m_scriptLoaded && attempts > 1) {
      QTimer::singleShot(1000, this, [this, attempts]() { reloadScript(attempts - 1); });
    }
  });
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::unloadScript()
{
  if (!m_scriptLoaded) { return; }
  scriptingCall(QStringLiteral("unloadScript"), {scriptName});
  m_scriptLoaded = false;
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::reportActiveWindow(const QString& windowClass, bool fullScreen)
{
  m_windowClass = windowClass;
  m_fullScreen = fullScreen;
  if (!isShellWindow(windowClass)) {
    m_appClass = windowClass;
    m_appFullScreen = fullScreen;
  }

  if (!windowClass.isEmpty()) {
    constexpr int maxRecent = 15;
    m_recent.removeAll(windowClass);
    m_recent.prepend(windowClass);
    if (m_recent.size() > maxRecent) { m_recent.resize(maxRecent); }
  }
  apply();
  emit activeWindowChanged();
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::apply()
{
  // While the shell has the focus the window used before counts, as long as it is shown.
  const bool shell = isShellWindow(m_windowClass);
  const auto windowClass = !shell ? m_windowClass : hasWindow(m_appClass) ? m_appClass : QString();
  const bool met = conditionMet(windowClass, shell ? m_appFullScreen : m_fullScreen);

  const bool match = detectionEnabled()
    && m_settings->mirrorAutoEnabled()
    && hasExtendedScreens()
    && met;

  // A mode switched off by hand may be switched on again once the match has ended.
  // Without a known window it has not ended: e.g. while the presenter is disconnected, or with
  // the focus on the shell right after that.
  const bool unknown = shell && m_appClass.isEmpty(); // no window at all counts as shell
  if (!match && !unknown) { m_dismissed = false; }

  m_applying = true;
  if (match && !m_dismissed && !m_settings->mirrorEnabled()) {
    m_enabledByUs = true;
    m_settings->setMirrorEnabled(true);
  }
  else if (!match && m_enabledByUs) {
    m_enabledByUs = false;
    m_settings->setMirrorEnabled(false);
  }
  m_applying = false;

  const bool newMatch = match && !m_matching;
  m_matching = match;
  if (newMatch) { emit matched(windowClass); }

  // The overlay also without the presentation mode, e.g. with one or duplicated screens.
  const bool running = detectionEnabled() && met;
  m_spotlight->setPresentationRunning(running);
  const bool presenting = running && m_settings->mirrorAutoOverlay();
  if (presenting != m_presenting) {
    m_presenting = presenting;
    emit presentingChanged(presenting);
  }
}

// -------------------------------------------------------------------------------------------------
void AutoPresentation::onMirrorEnabledChanged(bool enabled)
{
  if (m_applying) { return; }
  m_dismissed = !enabled && m_settings->mirrorAutoEnabled() && detectionEnabled();
  if (!enabled) { m_enabledByUs = false; }
}
