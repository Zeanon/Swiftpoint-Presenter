// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "presenterapp.h"

#include "deviceswidget.h"
#include "highlighter.h"

#include "autopresentation.h"

#include "imageitem.h"
#include "kwinscreencast.h"
#include "linuxdesktop.h"
#include "preferencesdlg.h"
#include "presentationtimer.h"
#include "presenter_command_debug.h"
#include "presenter_main_debug.h"
#include "presentercontrol.h"
#include "settings.h"
#include "slidefinder.h"
#include "spotlight.h"

#include <KAboutApplicationDialog>
#include <KAboutData>
#include <KActionCollection>
#include <KDBusService>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KMessageBox>
#include <KNotification>
#include <KWindowSystem>
#include <LayerShellQt/Window>

#include <QAction>
#include <QStandardPaths>
#include <QFile>
#include <QDir>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDBusConnection>
#include <QFontDatabase>
#include <QIcon>
#include <QPointer>
#include <QHash>
#include <QSet>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QScreen>
#include <QThread>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <QWindow>

#include <memory>
#include <optional>
#include <utility>

namespace {
  // The value of a command that switches something, nothing if it is none of these.
  std::optional<bool> switchValue(const QString& value, bool current)
  {
    const auto v = value.toLower();
    if (v == QLatin1String("toggle")) { return !current; }
    if (v == QLatin1String("on") || v == QLatin1String("1") || v == QLatin1String("true")) { return true; }
    if (v == QLatin1String("off") || v == QLatin1String("0") || v == QLatin1String("false")) { return false; }
    return std::nullopt;
  }

constexpr auto notificationComponent = "swiftpoint-presenter";

// Names the monitor itself, whatever port it is connected to. Without a serial number two
// monitors of a kind cannot be told apart.
QString monitorIdentity(const QScreen* screen)
{
  if (screen->serialNumber().isEmpty()) { return {}; }
  return screen->manufacturer() + QLatin1Char('/') + screen->model() + QLatin1Char('/')
         + screen->serialNumber();
}

void sendNotification(const QString& eventId, const QString& title, const QString& text,
                      const QString& iconName = QStringLiteral("swiftpoint-presenter"))
{
  KNotification::event(
    eventId, title, text, iconName, KNotification::CloseOnTimeout,
    QString::fromLatin1(notificationComponent));
}
}

// -------------------------------------------------------------------------------------------------
PresenterApplication::PresenterApplication(int &argc, char **argv, const Options& options)
  : QApplication(argc, argv)
{
  {
    // KDBusService derives its D-Bus name from the organization domain ("swiftpoint.org") and the
    // application name. It has to be "org.swiftpoint.Presenter" (see PresenterControl::ServiceName),
    // while the application name stays "swiftpoint-presenter" for settings and notifications.
    const auto appName = applicationName();
    setApplicationName(QStringLiteral("Presenter"));
    m_dbusService = new KDBusService(
      KDBusService::Unique | KDBusService::NoExitOnFailure, this);
    setApplicationName(appName);
  }
  if (!m_dbusService->isRegistered()) {
    return;
  }
  m_primaryInstance = true;
  setWindowIcon(QIcon::fromTheme(
    QStringLiteral("swiftpoint-presenter"), QIcon(QStringLiteral(":/icons/swiftpoint-presenter-tray.svg"))));

  if (!options.commands.isEmpty()) {
    const auto commands = options.commands.join(QStringLiteral("; "));
    qCWarning(PRESENTER_MAIN_LOG).noquote()
      << QStringLiteral("Cannot send commands '%1' - no running application instance found.").arg(commands);
    m_startupExitCode = 43;
    m_dbusService->unregister();
    m_primaryInstance = false;
    return;
  }

  m_linuxDesktop = new LinuxDesktop(this);

  if (screens().empty())
  {
    const auto title = i18n("No Screens detected");
    const auto text = i18n("screens().size() returned a size < 1. Exiting.");
    qCCritical(PRESENTER_MAIN_LOG).noquote()
      << "No screens detected; screens().size() returned a size below one. Exiting.";
    KMessageBox::error(nullptr, text, title);
    QTimer::singleShot(0, this, [this](){ this->exit(2); });
    return;
  }

  // don't quit application when last windows (usually preferences dialog) is closed
  setQuitOnLastWindowClosed(false);
  QFontDatabase::addApplicationFont(":/icons/swiftpoint-presenter-icons.ttf");

  m_settings = options.configFile.isEmpty() ? new Settings(this)
                                            : new Settings(options.configFile, this);
  m_spotlight = new Spotlight(this, Spotlight::Options{options.enableUInput, options.additionalDevices},
                              m_settings);

  m_presentationTimer =
    new PresentationTimer(m_settings, m_spotlight, this);

  // The overlay state is restored from the settings; --disable-overlay overrides it.
  m_noAutoOverlay = options.disableOverlay;
  if (options.disableOverlay) { m_settings->setOverlayDisabled(true); }
  setupControlService(options);
  setupGlobalShortcuts();

  m_dialog = std::make_unique<PreferencesDialog>(m_settings, m_spotlight, m_actionCollection,
                                                  options.dialogMinimizeOnly
                                                  ? PreferencesDialog::Mode::MinimizeOnlyDialog
                                                  : PreferencesDialog::Mode::ClosableDialog);

  connect(&*m_dialog, &PreferencesDialog::testButtonClicked, this, [this](){
    m_spotlight->setSpotActive(true);
  });
  connect(&*m_dialog, &PreferencesDialog::exitApplicationRequested, this, [this]() {
    qCDebug(PRESENTER_MAIN_LOG).noquote() << QStringLiteral("Exit request from preferences dialog.");
    quit();
  });

  const QString desktopEnv = m_linuxDesktop->type() == LinuxDesktop::Type::KDE
                               ? QStringLiteral("KDE")
                               : QStringLiteral("Unknown");

  qCDebug(PRESENTER_MAIN_LOG).noquote() << QStringLiteral("Qt platform plugin: %1;").arg(QGuiApplication::platformName())
                    << QStringLiteral("Desktop Environment: %1;").arg(desktopEnv)
                    << QStringLiteral("Wayland: %1").arg(m_linuxDesktop->isWayland() ? "true" : "false");

  if (options.showPreferencesOnStart) {
    QTimer::singleShot(0, this, [this](){ showPreferences(true); });
  }
  else if (options.dialogMinimizeOnly) {
    QTimer::singleShot(0, this, [this](){ m_dialog->show(); m_dialog->minimize(); });
  }

  // Create qml engine and register context properties
  m_qmlEngine = new QQmlApplicationEngine(this);
  m_qmlEngine->rootContext()->setContextProperty("Settings", m_settings);
  m_qmlEngine->rootContext()->setContextProperty("PreferencesDialog", &*m_dialog);
  m_qmlEngine->rootContext()->setContextProperty("PresenterApp", this);
  m_highlighter = new Highlighter(this);
  m_qmlEngine->rootContext()->setContextProperty("HighlighterStrokes", m_highlighter);
  m_qmlEngine->rootContext()->setContextProperty("HighlighterEndText", i18n("End highlighter"));
  // A note is typed independently of the highlighter: its windows take pointer and keyboard until
  // the note is placed or dropped.
  connect(m_highlighter, &Highlighter::notingChanged, this, [this](bool noting) {
    // Only one window takes the keyboard, not the one on the presentation screen: the slide
    // show would not be the active window anymore and the panels would show up above it.
    const auto target = m_settings->mirrorTargetScreen();
    const auto other = std::find_if(m_highlighterWindows.cbegin(), m_highlighterWindows.cend(),
      [&target](const QWindow* window) { return window->property("screenName").toString() != target; });
    const auto typing = other != m_highlighterWindows.cend() ? *other
                        : m_highlighterWindows.value(0, nullptr);
    for (const auto window : m_highlighterWindows) {
      LayerShellQt::Window::get(window)->setKeyboardInteractivity(
        noting && window == typing ? LayerShellQt::Window::KeyboardInteractivityExclusive
                                   : LayerShellQt::Window::KeyboardInteractivityNone);
      window->requestUpdate(); // the change takes effect with the next frame
    }
    if (!m_highlighting) {
      setHighlighterWindowsActive(noting);
    }
    // Meanwhile the presenter buttons act as with the highlighter and no spotlight appears.
    m_spotlight->setHighlighting(noting || m_highlighting);
    m_spotlight->setTypingNote(noting);
    if (noting) { m_spotlight->setSpotActive(false); }
    else if (!m_highlighting && m_highlighter->rowCount() == 0) { removeHighlighterWindows(); }
    // The window that had the keyboard stays the active one, even without it: give the focus
    // back, once the compositor has taken the change.
    if (!noting) { QTimer::singleShot(300, this, &PresenterApplication::refocusAfterNote); }
    updateEscapeShortcut();
    updatePointerArea();
  });

  // Create qml overlay window component
  m_windowQmlComponent = new QQmlComponent(m_qmlEngine, QUrl(QStringLiteral("qrc:/main.qml")), m_qmlEngine);
  if (m_windowQmlComponent->status() != QQmlComponent::Status::Ready) {
    const auto title = i18n("Overlay window error.");
    const auto text = i18n("Qml component has status '%1'. Exiting.",
                           static_cast<int>(m_windowQmlComponent->status()));

    qCCritical(PRESENTER_MAIN_LOG).noquote()
      << "Overlay QML component has unexpected status:"
      << static_cast<int>(m_windowQmlComponent->status());
    for (const auto& error : m_windowQmlComponent->errors()) {
      qCCritical(PRESENTER_MAIN_LOG).noquote() << error.toString();
    }

    KMessageBox::error(nullptr, text, title);
    QTimer::singleShot(0, this, [this](){ this->exit(2); });
    return;
  }

  // Setup screen overlay windows
  setupScreenOverlays();

  // React to multi-screen and overlay disabled changes in settings.
  connect(m_settings, &Settings::multiScreenOverlayEnabledChanged, this, [this](){ setupScreenOverlays(); });
  connect(m_settings, &Settings::mirrorEnabledChanged, this, [this](){ setupScreenOverlays(); });
  connect(m_settings, &Settings::mirrorEnabledChanged, this, [this](){ updatePointerArea(); });
  // Queued: the active widget window is updated after this signal.
  connect(this, &QGuiApplication::focusWindowChanged, this, [this](){ updatePointerArea(); },
          Qt::QueuedConnection);
  // The D-Bus control object is registered already, so the KWin script can report right away.
  m_autoPresentation = new AutoPresentation(m_settings, m_spotlight, this);
  connect(m_autoPresentation, &AutoPresentation::activeWindowChanged,
          this, &PresenterApplication::updatePointerArea);
  connect(m_autoPresentation, &AutoPresentation::activeWindowChanged,
          this, &PresenterApplication::presentationStateChanged);
  connect(m_settings, &Settings::mirrorKeepInsideChanged, this, [this](){ updatePointerArea(); });
  connect(this, &PresenterApplication::previewFrameShownChanged,
          m_dialog.get(), &PreferencesDialog::setPreviewFrameShown);
  const auto devicesWidget = m_dialog->devicesWidget();
  devicesWidget->setBatteryLevelProvider(
    [this](const DeviceId& id) { return m_control->batteryLevel(id); });
  connect(m_control, &PresenterControl::connectedDeviceBatteryLevelsChanged,
          devicesWidget, &DevicesWidget::updateBattery);
  m_dialog->setRecentWindowClasses([this]() { return m_autoPresentation->recentWindowClasses(); });
  connect(m_dialog.get(), &PreferencesDialog::detectPreviewAreaRequested, this,
          [this]() { detectPreviewArea(); });
  // Presentation mode or a running presentation switch the overlay on, if wanted.
  connect(m_settings, &Settings::mirrorEnabledChanged, this, [this](){ updateAutoOverlay(); });
  connect(m_settings, &Settings::mirrorEnablesOverlayChanged, this, [this](){ updateAutoOverlay(); });
  connect(m_autoPresentation, &AutoPresentation::presentingChanged, this, [this](bool presenting) {
    m_presenting = presenting;
    updateAutoOverlay();
  });
  connect(m_settings, &Settings::overlayDisabledChanged, this, [this](bool disabled) {
    m_overlayEnabledByPresentation = false;
    m_settings->setOverlayDismissed(disabled && m_autoOverlayWanted);
  });

  // Find the preview of the presenter view automatically, once per presentation: when an
  // application of the list comes to the foreground or the mode is switched on by hand.
  connect(m_autoPresentation, &AutoPresentation::matched,
          this, &PresenterApplication::detectPreviewAreaOnce);
  connect(m_settings, &Settings::mirrorEnabledChanged, this, [this](bool enabled) {
    if (enabled && !m_autoPresentation->enabledByUs()) { detectPreviewAreaOnce(); }
  });
  connect(m_autoPresentation, &AutoPresentation::presentationEnded,
          this, &PresenterApplication::forgetDetectedArea);
  connect(this, &PresenterApplication::screenAdded, this, &PresenterApplication::forgetDetectedArea);
  connect(this, &PresenterApplication::screenRemoved, this, &PresenterApplication::forgetDetectedArea);
  connect(this, &PresenterApplication::screenLayoutChanged,
          this, &PresenterApplication::forgetDetectedArea);
  connect(m_settings, &Settings::mirrorSourceRectChanged, this, [this](const QRect& area) {
    if (area.isEmpty()) { forgetDetectedArea(); }
  });
  // A running search must not overwrite what was set meanwhile.
  const auto areaEdited = [this]() { ++m_areaEdits; m_detectAgain = false; };
  connect(m_settings, &Settings::mirrorSourceRectChanged, this, areaEdited);
  // E.g. found at the start of a presentation: the pointer is to be kept in the new area.
  connect(m_settings, &Settings::mirrorSourceRectChanged, this, [this](){ updatePointerArea(); });
  connect(m_settings, &Settings::overlayDisabledChanged, this, [this](){ updatePointerArea(); });
  connect(m_settings, &Settings::mirrorTargetScreenChanged, this, areaEdited);
  connect(m_settings, &Settings::mirrorAutoDetectAreaChanged, this, [this](bool detect) {
    if (detect) { forgetDetectedArea(); }
  });
  connect(this, &PresenterApplication::screenLayoutChanged,
          m_dialog.get(), &PreferencesDialog::screenLayoutChanged, Qt::QueuedConnection);
  connect(m_dialog.get(), &PreferencesDialog::selectPreviewAreaRequested,
          this, &PresenterApplication::selectPreviewArea);
  connect(m_dialog.get(), &PreferencesDialog::previewFrameRequested,
          this, &PresenterApplication::showPreviewFrame);
  connect(m_settings, &Settings::overlayDisabledChanged, this, [this](bool disabled){
    if (disabled) {
      if (m_spotlight->spotActive()) { m_spotlight->setSpotActive(false); }
      else { emit m_spotlight->spotActiveChanged(false); }
    }
  });

  // Re-setup screen overlay(s) when a screen is added or removed
  connect(this, &PresenterApplication::screenAdded, this, [this](){ setupScreenOverlays(); });
  connect(this, &PresenterApplication::screenRemoved, this, [this](){ setupScreenOverlays(); });
  const auto updatePreviewFrame = [this]() { // one window per screen: create them again
    if (m_previewFrames.isEmpty()) { return; }
    showPreviewFrame(false);
    showPreviewFrame(true);
  };
  connect(this, &PresenterApplication::screenAdded, this, updatePreviewFrame);
  connect(this, &PresenterApplication::screenRemoved, this, updatePreviewFrame);

  // The mode may be on already, e.g. it was not switched off before quitting. Before the
  // notifications: nothing to tell at the start.
  // Switched off by hand while the mode wanted it: it stays off.
  if (m_settings->overlayDismissed() && m_settings->mirrorEnablesOverlay()
      && m_settings->mirrorEnabled()) {
    m_autoOverlayWanted = true;
  } else {
    updateAutoOverlay();
  }

  setupNotifications();

  // Monitors that report the same serial number can only be told apart by their connector. They
  // are noted as soon as they are connected: once one of them is gone, the other looks unique.
  const auto noteTwins = [this]() {
    QSet<QString> seen;
    for (const auto screen : screens()) {
      const auto identity = monitorIdentity(screen);
      if (identity.isEmpty()) { continue; }
      if (seen.contains(identity)) { m_twinMonitors.insert(identity); }
      seen.insert(identity);
    }
  };
  noteTwins();
  connect(this, &PresenterApplication::screenAdded, this, noteTwins);

  const auto restartHighlighter = [this]() { // one window per screen: create them again
    if (m_highlighterWindows.isEmpty() && !m_highlighter->hasSetAside() && !m_highlighting) {
      return;
    }
    followScreens(); // the remaining screens may have moved
    // A note being typed is continued in the new windows.
    const bool noting = m_highlighter->noting();
    const auto draft = m_highlighter->property("draft").toString();
    m_highlighter->cancelNote();
    removeHighlighterWindows();
    if (m_highlighting || noting || m_highlighter->rowCount() > 0) { createHighlighterWindows(); }
    setHighlighterWindowsActive(m_highlighting);
    if (noting && !m_highlighterWindows.isEmpty()) { m_highlighter->startNote(draft); }
  };
  connect(this, &PresenterApplication::screenAdded, this, restartHighlighter);
  connect(this, &PresenterApplication::screenRemoved, this, restartHighlighter);

  // Moving or resizing screens: queued, so that all of them have their new geometry.
  connect(this, &PresenterApplication::screenLayoutChanged, this, [this]() {
    if (std::exchange(m_followScreensPending, true)) { return; }
    QTimer::singleShot(0, this, [this]() {
      m_followScreensPending = false;
      followScreens();
    });
  });
  // The area selection has one window per screen with its position: start over after a change.
  const auto cancelSelection = [this]() {
    if (!m_areaSelectors.isEmpty()) { closeAreaSelection(); }
  };
  connect(this, &PresenterApplication::screenAdded, this, cancelSelection);
  connect(this, &PresenterApplication::screenRemoved, this, cancelSelection);
  connect(this, &PresenterApplication::screenLayoutChanged, this, cancelSelection);

  connect(this, &PresenterApplication::aboutToQuit, this, [this](){
    if (m_escapeAction) { KGlobalAccel::self()->removeAllShortcuts(m_escapeAction); }
    // Ending the automatic mode must not switch the overlay off again and tell about it: an
    // overlay switched on automatically is not stored as enabled anyway.
    m_overlayEnabledByPresentation = false;
    delete m_autoPresentation; // unloads the KWin script
    m_autoPresentation = nullptr;
    updatePointerWatch(true);
    m_linuxDesktop->setShakeCursorEffectSuppressed(false);
    for (const auto window : m_overlayWindows) { delete window; }
    m_overlayWindows.clear();
    m_screenWindowMap.clear();
    for (const auto window : m_highlighterWindows) { delete window; }
    m_highlighterWindows.clear();
  });

  // Setup the spotlight connections.
  setupSpotlight();

  // Where the pointer is, decides what a short press does in presentation mode.
  const auto watchPointer = [this]() { updatePointerWatch(); };
  connect(m_settings, &Settings::mirrorEnabledChanged, this, watchPointer);
  connect(m_settings, &Settings::mirrorSourceRectChanged, this, watchPointer);
  connect(m_spotlight, &Spotlight::anySpotlightDeviceConnectedChanged, this, watchPointer);
  // A restarted KWin has lost the script. Not at once: it may not take scripts yet.
  const auto kwin = new QDBusServiceWatcher(QStringLiteral("org.kde.KWin"),
    QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
  connect(kwin, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
    m_watchedArea = {};
    m_spotlight->setPointerOverPreview(std::nullopt);
    QTimer::singleShot(3000, this, [this]() { updatePointerWatch(); });
  });
  updatePointerWatch();
}

// -------------------------------------------------------------------------------------------------
PresenterApplication::~PresenterApplication()
{
  if (m_control) { m_control->unregisterObject(); }
  for (const auto window : m_overlayWindows) { delete window; }
  m_overlayWindows.clear();
  m_screenWindowMap.clear();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setupSpotlight()
{
  // KWin's Shake Cursor effect would enlarge the cursor while pointing. It stays unloaded as long
  // as the overlay can appear: loading it again whenever the overlay disappears makes the screens
  // flicker.
  const auto updateShakeCursor = [this]() {
    m_linuxDesktop->setShakeCursorEffectSuppressed(
      m_spotlight->anySpotlightDeviceConnected() && !m_settings->overlayDisabled());
  };
  connect(m_spotlight, &Spotlight::anySpotlightDeviceConnectedChanged, this, updateShakeCursor);
  connect(m_settings, &Settings::overlayDisabledChanged, this, updateShakeCursor);
  updateShakeCursor();

  // Queued: not while the events of the presenter are still read.
  connect(m_spotlight, &Spotlight::toggleHighlighterRequested, this,
    [this]() { setHighlighterEnabled(!highlighterEnabled()); }, Qt::QueuedConnection);
  connect(m_spotlight, &Spotlight::endHighlighterRequested, this,
    [this]() { setHighlighterEnabled(false); }, Qt::QueuedConnection);
  connect(m_spotlight, &Spotlight::toggleOverlayRequested, this,
    [this]() { toggleSpotlight(); }, Qt::QueuedConnection);
  connect(m_spotlight, &Spotlight::textNoteRequested, this, [this]() {
    m_spotlight->setSpotActive(false); // a kept overlay would lie over the note
    startTextNote();
  }, Qt::QueuedConnection);
  connect(m_spotlight, &Spotlight::clearHighlighterRequested, this,
    [this]() { clearHighlighter(); }, Qt::QueuedConnection);
  // Without the fade out of the usual hiding: a click of the presenter is passed on afterwards.
  connect(m_spotlight, &Spotlight::overlayRemovalRequested, this, [this]() {
    for (const auto window : m_overlayWindows) { window->hide(); }
  });

  // Handling of spotlight window when mouse move events from spotlight device are detected
  connect(m_spotlight, &Spotlight::spotActiveChanged, this,
  [this](bool active)
  {
    if (active) {
      updatePointerArea();
      if (m_streamIdleTimer) { m_streamIdleTimer->stop(); }
    }
    if (active && m_spotlight->overlayShown() && m_areaSelectors.isEmpty()
        && !highlighterEnabled() && !m_highlighter->noting())
    {
      QScreen* const cursorScreen = screenAtCursorPos();
      if (!m_settings->overlayOnAllScreens()) {
        updateOverlayWindow(m_overlayWindows.first(), cursorScreen);
      }
      if (cursorScreen) {
        setCurrentSpotScreen(quint64(cursorScreen));
      }

      for (const auto window : m_overlayWindows)
      {
        if (window->screen())
        {
          if (m_settings->zoomEnabled()) {
            auto* stream = window->property("desktopStream").value<QObject*>();
            const auto streamScreenId =
              window->property("desktopStreamScreenId").toULongLong();
            const auto currentScreenId = quint64(window->screen());
            // The stream shows a fixed region of the desktop.
            const auto region = window->screen()->geometry();
            if (stream && (streamScreenId != currentScreenId
                           || window->property("desktopStreamRegion").toRect() != region)) {
              window->setProperty("desktopStream",
                                  QVariant::fromValue<QObject*>(nullptr));
              stream->deleteLater();
              stream = nullptr;
            }
            if (!stream) {
              stream = m_linuxDesktop->streamScreen(window->screen(), window);
              window->setProperty("desktopStream", QVariant::fromValue(stream));
              window->setProperty("desktopStreamScreenId", currentScreenId);
              window->setProperty("desktopStreamRegion", region);
              if (stream) {
                // Not the screenshot of an earlier fallback until the first frame is there. After
                // a pause that ended the stream: the current screen, not an empty magnifier.
                const bool afterPause = window->property("desktopStreamEnded").toBool();
                window->setProperty("desktopStreamEnded", false);
                window->setProperty("desktopPixmap",
                                    afterPause ? m_linuxDesktop->grabScreen(window->screen()) : QPixmap());
                dropBrokenStream(window, stream);
              }
            }
            if (!stream) {
              window->setProperty("desktopPixmap",
                                  m_linuxDesktop->grabScreen(window->screen()));
            }
          }

          const auto screenGeometry = window->screen()->geometry();
          if (window->geometry() != screenGeometry) {
            window->setGeometry(screenGeometry);
          }
          window->setPosition(screenGeometry.topLeft());
        }
        window->setFlag(Qt::WindowTransparentForInput, false);
        window->show();
      }
      m_overlayVisible = true;
      emit overlayVisibleChanged(true);
    }
    else
    {
      m_overlayVisible = false;
      emit overlayVisibleChanged(false);
      // Click through at once: the window below gets the pointer right away. The windows stay
      // mapped, empty and transparent: showing them anew with every activation made the screen
      // flicker for a moment.
      for (const auto window : m_overlayWindows) { window->setFlag(Qt::WindowTransparentForInput, true); }
      // The screen stream of the magnifier would keep the idle windows busy: after a pause it
      // ends, the next activation starts it again.
      if (!m_streamIdleTimer) {
        m_streamIdleTimer = new QTimer(this);
        m_streamIdleTimer->setSingleShot(true);
        m_streamIdleTimer->setInterval(5000);
        connect(m_streamIdleTimer, &QTimer::timeout, this, [this]() {
          if (m_spotlight->spotActive()) { return; }
          for (const auto window : m_overlayWindows) {
            const auto stream = window->property("desktopStream").value<QObject*>();
            if (!stream) { continue; }
            window->setProperty("desktopStream", QVariant::fromValue<QObject*>(nullptr));
            window->setProperty("desktopStreamEnded", true);
            stream->deleteLater();
          }
        });
      }
      m_streamIdleTimer->start();
      if (std::exchange(m_raisePending, false)) { m_raiseTimer->start(100); }
    }
  });
}

void PresenterApplication::setupControlService(Options const& options)
{
  m_control = new PresenterControl(this, m_settings, m_spotlight, m_presentationTimer,
                                    !options.hideSysTrayIcon);
  if (!m_control->registerObject()) {
    qCCritical(PRESENTER_MAIN_LOG).noquote() << QStringLiteral("Could not register the D-Bus control object.");
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setupGlobalShortcuts()
{
  m_actionCollection = new KActionCollection(this);
  m_actionCollection->setComponentDisplayName(i18n("Swiftpoint Presenter"));

  const auto addAction =
    [this](const QString& id, const QString& text, const QString& iconName, auto callback)
    {
      auto* action = new QAction(QIcon::fromTheme(iconName), text, m_actionCollection);
      m_actionCollection->addAction(id, action);
      connect(action, &QAction::triggered, this, std::move(callback));
      if (!KGlobalAccel::setGlobalShortcut(action, QList<QKeySequence>{})) {
        qCWarning(PRESENTER_MAIN_LOG).noquote() << QStringLiteral("Could not register global shortcut action '%1'.").arg(id);
      }
    };

  // The shortcuts are listed in this order in the preferences.
  addAction(
    QStringLiteral("toggle_overlay"), i18n("Enable/Disable Overlay"),
    QStringLiteral("view-hidden"),
    [this]() {
      const bool disable = !m_settings->overlayDisabled();
      m_settings->setOverlayDisabled(disable);
      if (disable) { m_spotlight->setSpotActive(false); }
    });
  addAction(
    QStringLiteral("toggle_presentation_mode"), i18n("Enable/Disable Presentation Mode"),
    QStringLiteral("view-presentation"),
    [this]() { m_settings->setMirrorEnabled(!m_settings->mirrorEnabled()); });
  addAction(
    QStringLiteral("toggle_highlighter"), i18n("Enable/Disable Highlighter"),
    QStringLiteral("draw-highlight"),
    [this]() { setHighlighterEnabled(!highlighterEnabled()); });
  addAction(
    QStringLiteral("add_text_note"), i18n("Add Text Note"),
    QStringLiteral("draw-text"),
    [this]() { startTextNote(); });
  addAction(
    QStringLiteral("clear_highlighter"), i18n("Remove All Drawings and Notes"),
    QStringLiteral("edit-clear-all"),
    [this]() { clearHighlighter(); });
  addAction(
    QStringLiteral("toggle_spotlight"), i18n("Toggle Overlay"),
    QStringLiteral("view-visible"),
    [this]() { toggleSpotlight(); });
  addAction(
    QStringLiteral("start_restart_timer"), i18n("Start or Restart Presentation Timer"),
    QStringLiteral("chronometer"),
    [this]() { m_control->RestartTimer(); });
  addAction(
    QStringLiteral("reset_timer"), i18n("Reset Presentation Timer"),
    QStringLiteral("edit-undo"),
    [this]() { m_control->ResetTimer(); });
  addAction(
    QStringLiteral("next_preset"), i18n("Next Overlay Preset"),
    QStringLiteral("go-next"),
    [this]() { m_control->loadNextPreset(); });
  addAction(
    QStringLiteral("previous_preset"), i18n("Previous Overlay Preset"),
    QStringLiteral("go-previous"),
    [this]() { m_control->loadPreviousPreset(); });
  addAction(
    QStringLiteral("show_preferences"), i18n("Show Preferences"),
    QStringLiteral("configure"),
    [this]() { m_control->ShowPreferences(); });
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setupNotifications()
{
  // While the notification is still visible it is updated instead of showing a new one.
  const auto overlayNotification = std::make_shared<QPointer<KNotification>>();
  connect(m_settings, &Settings::overlayDisabledChanged, this,
          [this, overlayNotification](bool disabled) {
    if (!m_settings->overlayToggleNotification()) { return; }
    const auto title = disabled ? i18n("Overlay disabled") : i18n("Overlay enabled");
    const auto text = disabled ? i18n("The overlay is switched off.")
                               : i18n("The overlay is switched on.");
    if (!*overlayNotification) {
      *overlayNotification = new KNotification(
        QStringLiteral("overlayToggled"), KNotification::CloseOnTimeout, this);
      (*overlayNotification)->setComponentName(QString::fromLatin1(notificationComponent));
      (*overlayNotification)->setIconName(QStringLiteral("swiftpoint-presenter"));
    }
    (*overlayNotification)->setTitle(title);
    (*overlayNotification)->setText(text);
    (*overlayNotification)->sendEvent();
  });

  connect(m_presentationTimer, &PresentationTimer::stateChanged, this,
          [this](PresentationTimer::State state) {
    if (state == PresentationTimer::State::Completed) {
      sendNotification(
        QStringLiteral("presentationTimerFinished"),
        i18n("Presentation timer finished"),
        i18n("The configured presentation time has elapsed."),
        QStringLiteral("chronometer"));
    }
  });

  connect(m_spotlight, &Spotlight::deviceConnected, this,
          [this](const DeviceId&, const QString& name) {
    if (!m_settings->deviceNotification()) { return; }
    sendNotification(
      QStringLiteral("presenterConnected"),
      i18n("Presenter connected"),
      i18n("%1 is ready.", name),
      QStringLiteral("input-mouse"));
  });
  connect(m_spotlight, &Spotlight::deviceDisconnected, this,
          [this](const DeviceId&, const QString& name) {
    if (!m_settings->deviceNotification()) { return; }
    sendNotification(
      QStringLiteral("presenterDisconnected"),
      i18n("Presenter disconnected"),
      i18n("%1 is no longer available.", name),
      QStringLiteral("input-mouse"));
  });

  const auto inaccessiblePaths = std::make_shared<QSet<QString>>();
  connect(m_spotlight, &Spotlight::deviceAccessError, this,
          [this, inaccessiblePaths](const QString& name, const QString& path) {
    if (inaccessiblePaths->contains(path)) { return; }
    inaccessiblePaths->insert(path);
    sendNotification(
      QStringLiteral("deviceAccessError"),
      i18n("Presenter access failed"),
      i18n("%1 cannot access %2. Check the installed udev rules and device permissions.",
           name, path),
      QStringLiteral("dialog-warning"));
  });
  connect(m_spotlight, &Spotlight::subDeviceConnected, this,
          [inaccessiblePaths](const DeviceId&, const QString&, const QString& path) {
    inaccessiblePaths->remove(path);
  });
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::showAbout()
{
  if (!m_aboutDialog) {
    m_aboutDialog = new KAboutApplicationDialog(KAboutData::applicationData());
    m_aboutDialog->setAttribute(Qt::WA_DeleteOnClose);
  }

  showAndActivate(m_aboutDialog);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::showAndActivate(QWidget* widget)
{
  if (!widget) { return; }
  if (widget == m_dialog.get()) { m_dialog->unminimize(); }
  widget->show();
  widget->raise();
  if (auto* window = widget->windowHandle()) {
    KWindowSystem::updateStartupId(window);
    KWindowSystem::activateWindow(window);
  }
}

// -------------------------------------------------------------------------------------------------
QWindow* PresenterApplication::createOverlayWindow()
{
  QObject *object = m_windowQmlComponent->create();
  object->setParent(m_qmlEngine);
  const auto window = qobject_cast<QWindow*>(object);
  auto layerWindow = LayerShellQt::Window::get(window);
  layerWindow->setScope(QStringLiteral("swiftpoint-presenter-overlay"));
  layerWindow->setLayer(LayerShellQt::Window::LayerOverlay);
  auto anchors = LayerShellQt::Window::Anchors{LayerShellQt::Window::AnchorTop};
  anchors.setFlag(LayerShellQt::Window::AnchorBottom);
  anchors.setFlag(LayerShellQt::Window::AnchorLeft);
  anchors.setFlag(LayerShellQt::Window::AnchorRight);
  layerWindow->setAnchors(anchors);
  // Cover panels too: zoom and presentation mode assume that the window is the whole screen.
  layerWindow->setExclusiveZone(-1);
  layerWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
  layerWindow->setActivateOnShow(false);
  layerWindow->setCloseOnDismissed(false);
  return window;
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::reportActiveWindow(const QString& windowClass, bool fullScreen)
{
  // While a note is typed our own window has the focus: that is no change of application.
  if (m_highlighter && m_highlighter->noting()) { return; }
  if (m_autoPresentation) { m_autoPresentation->reportActiveWindow(windowClass, fullScreen); }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::selectPreviewArea()
{
  if (!m_areaSelectors.isEmpty()) { return; }
  m_highlighter->cancelNote(); // both would cover the selection
  setHighlighterEnabled(false);

  auto* component = new QQmlComponent(m_qmlEngine, QUrl(QStringLiteral("qrc:/areaselect.qml")), m_qmlEngine);
  if (component->status() != QQmlComponent::Status::Ready) {
    qCWarning(PRESENTER_MAIN_LOG).noquote() << component->errorString();
    component->deleteLater();
    return;
  }

  // The preferences dialog may cover the preview; it is shown again afterwards.
  m_spotlight->setSpotActive(false);
  // Minimized they are out of the way already, and stay so.
  const bool dialogWasVisible = m_dialog->isVisible() && !m_dialog->minimized();
  if (!m_dialog->minimized()) { m_dialog->hide(); }
  m_restoreDialog = dialogWasVisible;

  for (const auto screen : screens())
  {
    auto* window = qobject_cast<QWindow*>(component->create());
    if (!window) { continue; }
    window->setProperty("screenOrigin", screen->geometry().topLeft());
    window->setScreen(screen);
    // The current area is shown on its screen, to be adjusted.
    const auto current = m_settings->mirrorSourceRect();
    if (screen->geometry().contains(current.center()) && !current.isEmpty()) {
      window->setProperty("box", QRectF(current.translated(-screen->geometry().topLeft())));
    }

    auto layerWindow = LayerShellQt::Window::get(window);
    layerWindow->setScope(QStringLiteral("swiftpoint-presenter-area-selection"));
    layerWindow->setLayer(LayerShellQt::Window::LayerOverlay);
    auto anchors = LayerShellQt::Window::Anchors{LayerShellQt::Window::AnchorTop};
    anchors.setFlag(LayerShellQt::Window::AnchorBottom);
    anchors.setFlag(LayerShellQt::Window::AnchorLeft);
    anchors.setFlag(LayerShellQt::Window::AnchorRight);
    layerWindow->setAnchors(anchors);
    layerWindow->setExclusiveZone(-1); // cover panels too, so coordinates match the screen
    // One window takes the keyboard right away: the one on the screen with the area, else on
    // the primary screen. So the arrow keys work, and switching to another window is noticed.
    const bool hasKeyboard = (screen->geometry().contains(current.center()) && !current.isEmpty())
      || (screen == primaryScreen() && (current.isEmpty() || !screenAt(current.center())));
    layerWindow->setKeyboardInteractivity(hasKeyboard
      ? LayerShellQt::Window::KeyboardInteractivityExclusive
      : LayerShellQt::Window::KeyboardInteractivityOnDemand);
    layerWindow->setScreen(screen);

    connect(window, SIGNAL(selected(int,int,int,int)), this, SLOT(previewAreaSelected(int,int,int,int)));
    connect(window, SIGNAL(cancelled()), this, SLOT(closeAreaSelection()));
    connect(window, SIGNAL(started()), this, SLOT(newAreaStarted()));
    // Switching to another window (e.g. Alt+Tab) cancels. Not at once: the keyboard may only
    // move to the selection on another screen.
    connect(window, &QWindow::activeChanged, this, [this, window]() {
      if (window->isActive()) { return; }
      QTimer::singleShot(60, window, [this]() {
        const bool active = std::any_of(m_areaSelectors.cbegin(), m_areaSelectors.cend(),
                                        [](const QWindow* w) { return w->isActive(); });
        if (active || m_areaSelectors.isEmpty()) { return; }
        // The preferences must not take the focus back from the window switched to.
        const bool restore = std::exchange(m_restoreDialog, false);
        closeAreaSelection();
        if (restore) { showPreferencesBehind(); }
      });
    });
    m_areaSelectors.push_back(window);
    window->setGeometry(screen->geometry());
    window->show();
  }
  component->deleteLater();
  // Holding the middle button of the presenter drags, as with the highlighter.
  m_spotlight->setHighlighting(!m_areaSelectors.isEmpty(), true);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::newAreaStarted()
{
  // The keyboard follows the area.
  for (const auto window : m_areaSelectors) {
    const bool own = window == sender();
    if (!own) { window->setProperty("box", QRectF()); }
    LayerShellQt::Window::get(window)->setKeyboardInteractivity(
      own ? LayerShellQt::Window::KeyboardInteractivityExclusive
          : LayerShellQt::Window::KeyboardInteractivityOnDemand);
    window->requestUpdate();
  }
}

// -------------------------------------------------------------------------------------------------
// Esc ends the highlighter. Its windows do not take the keyboard, so Esc is grabbed globally, only
// while drawing: a note being typed handles it itself.
void PresenterApplication::updateEscapeShortcut()
{
  const bool grab = m_highlighting && !m_highlighter->noting();
  if (grab == (m_escapeAction != nullptr)) { return; }
  if (!grab) {
    KGlobalAccel::self()->removeAllShortcuts(m_escapeAction);
    delete m_escapeAction;
    m_escapeAction = nullptr;
    return;
  }
  m_escapeAction = new QAction(i18n("End Highlighter"), this);
  m_escapeAction->setObjectName(QStringLiteral("end_highlighter"));
  connect(m_escapeAction, &QAction::triggered, this, [this]() { setHighlighterEnabled(false); });
  KGlobalAccel::self()->setShortcut(m_escapeAction, {QKeySequence(Qt::Key_Escape)},
                                    KGlobalAccel::NoAutoloading);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setHighlighterEnabled(bool enable)
{
  if (!m_qmlEngine) { return; }
  if (!enable) { m_highlighter->cancelNote(); } // also without the highlighter
  if (enable == m_highlighting) { return; }

  if (!enable) {
    m_highlighter->end();
    m_highlighting = false;
    m_highlighterExitButton = false;
    m_spotlight->setHighlighting(false);
    setHighlighterWindowsActive(false);
    // Without drawings there is nothing to show. As with the overlay: click through and a normal
    // cursor first, then the windows can go.
    if (m_highlighter->rowCount() == 0) { removeHighlighterWindows(); }
    updateEscapeShortcut();
    updatePointerArea();
    return;
  }

  if (!m_areaSelectors.isEmpty()) { return; }
  if (m_highlighterWindows.isEmpty()) { createHighlighterWindows(); }
  if (m_highlighterWindows.isEmpty()) { return; }

  m_highlighting = true;
  setHighlighterWindowsActive(true);
  m_spotlight->setHighlighting(true);
  m_spotlight->setSpotActive(false);
  updateEscapeShortcut();
  updatePointerArea();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::startHighlighterWithExitButton()
{
  if (m_highlighting) { return; }
  m_highlighterExitButton = true;
  setHighlighterEnabled(true);
  if (!m_highlighting) { m_highlighterExitButton = false; }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::toggleSpotlight()
{
  if (!m_settings->overlayDisabled()) {
    m_control->SetSpotlightActive(!m_control->spotlightActive());
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::clearHighlighter()
{
  m_highlighter->clear();
  if (!m_highlighting && !m_highlighter->noting()) { removeHighlighterWindows(); }
}

// -------------------------------------------------------------------------------------------------
// The windows take the pointer only while the highlighter is on.
// When a window starts or stops taking input, KWin moves the resting pointer only with its next
// movement: until then the cursor stays wrong and clicks go to the window it was on. A tiny
// movement of the pointer there and back settles that, without creating the windows anew.
void PresenterApplication::setHighlighterWindowsActive(bool active)
{
  const bool changed = !m_highlighterWindows.isEmpty()
    && m_highlighterWindows.first()->property("active").toBool() != active;
  if (changed) { QTimer::singleShot(60, this, [this]() { m_spotlight->nudgePointer(); }); }
  for (const auto window : m_highlighterWindows) {
    window->setProperty("active", active);
    window->setProperty("exitButton", m_highlighting && m_highlighterExitButton);
    window->setFlag(Qt::WindowTransparentForInput, !active);
    window->requestUpdate();
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::removeHighlighterWindows()
{
  for (const auto window : m_highlighterWindows) {
    QTimer::singleShot(200, window, [window]() { window->deleteLater(); });
  }
  m_highlighterWindows.clear();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::createHighlighterWindows()
{
  auto* component = new QQmlComponent(m_qmlEngine, QUrl(QStringLiteral("qrc:/highlighter.qml")), m_qmlEngine);
  if (component->status() != QQmlComponent::Status::Ready) {
    qCWarning(PRESENTER_MAIN_LOG).noquote() << component->errorString();
    component->deleteLater();
    return;
  }

  for (const auto screen : screens())
  {
    auto* window = qobject_cast<QWindow*>(component->create());
    if (!window) { continue; }
    window->setProperty("screenOrigin", screen->geometry().topLeft());
    window->setProperty("screenName", screen->name());
    window->setProperty("screenGeometry", screen->geometry());
    window->setProperty("screenIdentity", monitorIdentity(screen));
    window->setScreen(screen);

    auto layerWindow = LayerShellQt::Window::get(window);
    layerWindow->setScope(QStringLiteral("swiftpoint-presenter-highlighter"));
    layerWindow->setLayer(LayerShellQt::Window::LayerOverlay);
    auto anchors = LayerShellQt::Window::Anchors{LayerShellQt::Window::AnchorTop};
    anchors.setFlag(LayerShellQt::Window::AnchorBottom);
    anchors.setFlag(LayerShellQt::Window::AnchorLeft);
    anchors.setFlag(LayerShellQt::Window::AnchorRight);
    layerWindow->setAnchors(anchors);
    layerWindow->setExclusiveZone(-1);
    layerWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layerWindow->setActivateOnShow(false);
    layerWindow->setScreen(screen);

    m_highlighterWindows.push_back(window);
    window->setGeometry(screen->geometry());
    window->show();
  }
  component->deleteLater();

  // The overlay windows stay mapped, so these new windows would lie above them and draw the
  // strokes again over the magnifier. Mapping the overlay windows again puts them on top.
  if (!m_raiseTimer) {
    m_raiseTimer = new QTimer(this);
    m_raiseTimer->setSingleShot(true);
    connect(m_raiseTimer, &QTimer::timeout, this, &PresenterApplication::raiseOverlayWindows);
  }
  m_raiseTimer->start(100);
}

// -------------------------------------------------------------------------------------------------
// Only while no overlay is shown, and while there are highlighter windows: otherwise later.
void PresenterApplication::raiseOverlayWindows()
{
  if (m_highlighterWindows.isEmpty()) { return; }
  if (m_spotlight->spotActive()) { m_raisePending = true; return; }
  for (const auto window : m_overlayWindows) {
    if (!window->isVisible()) { continue; }
    window->hide();
    window->show();
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::followScreens()
{
  // What was drawn on a screen stays on it.
  QList<std::pair<QRect, QPoint>> moves;
  QList<QRect> remaining; // old areas of the screens that are still there
  QList<const QWindow*> removed; // windows of screens that are gone
  for (const auto window : m_highlighterWindows) {
    const auto name = window->property("screenName").toString();
    const auto before = window->property("screenGeometry").toRect();
    const auto all = screens();
    const auto it = std::find_if(all.cbegin(), all.cend(),
      [&name](const QScreen* screen) { return screen->name() == name; });
    if (it == all.cend()) {
      removed.push_back(window);
      continue;
    }
    remaining.push_back(before);
    moves.push_back({before, (*it)->geometry().topLeft() - before.topLeft()});
    window->setProperty("screenGeometry", (*it)->geometry());
    window->setProperty("screenOrigin", (*it)->geometry().topLeft());
  }
  // Before the others move into their place.
  for (const auto window : removed) {
    const auto identity = window->property("screenIdentity").toString();
    m_highlighter->setAside(window->property("screenName").toString(), identity,
                            window->property("screenGeometry").toRect(), remaining,
                            m_twinMonitors.contains(identity));
  }
  m_highlighter->moveScreens(moves);
  for (const auto screen : screens()) {
    m_highlighter->restore(screen->name(), monitorIdentity(screen), screen->geometry().topLeft());
  }

  for (const auto window : m_previewFrames) {
    if (window->screen()) {
      window->setProperty("screenOrigin", window->screen()->geometry().topLeft());
    }
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::startTextNote()
{
  if (!m_qmlEngine || !m_areaSelectors.isEmpty() || m_highlighter->noting()
      || m_notePending) { return; }
  // First remember the active window, to give it the focus back afterwards.
  m_notePending = true;
  runKWinScript(QStringLiteral("remember"), QStringLiteral(
    "const w = workspace.activeWindow;\n"
    "callDBus('org.swiftpoint.Presenter', '/org/swiftpoint/Presenter/Control',\n"
    "         'org.swiftpoint.Presenter', 'NoteFocus',\n"
    // Our overlay still has the focus right after a note: keep the window remembered then.
    "         !w ? '' : w.pid === %1 && w.skipTaskbar ? 'keep' : String(w.internalId));\n"));
  QTimer::singleShot(300, this, [this]() { beginTextNote({}); }); // if the script cannot report
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::beginTextNote(const QString& activeWindow)
{
  const bool pending = std::exchange(m_notePending, false);
  // Empty: no window was active, or the script did not report in time. A late report counts too.
  if (activeWindow != QLatin1String("keep") && (pending || !activeWindow.isEmpty())) {
    m_focusBeforeNote = activeWindow;
  }
  if (!pending || !m_areaSelectors.isEmpty()) { return; }
  if (m_highlighterWindows.isEmpty()) { createHighlighterWindows(); }
  if (!m_highlighterWindows.isEmpty()) { m_highlighter->startNote(); }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::showPreviewFrame(bool show)
{
  if (show != m_previewFrames.isEmpty()) { return; } // already shown or hidden
  if (!show) {
    for (const auto window : m_previewFrames) { window->deleteLater(); }
    m_previewFrames.clear();
    emit previewFrameShownChanged(false);
    emit presentationStateChanged();
    return;
  }

  auto* component = new QQmlComponent(m_qmlEngine, QUrl(QStringLiteral("qrc:/areaframe.qml")), m_qmlEngine);
  if (component->status() != QQmlComponent::Status::Ready) {
    qCWarning(PRESENTER_MAIN_LOG).noquote() << component->errorString();
    component->deleteLater();
    return;
  }

  for (const auto screen : screens())
  {
    auto* window = qobject_cast<QWindow*>(component->create());
    if (!window) { continue; }
    window->setProperty("screenOrigin", screen->geometry().topLeft());
    window->setScreen(screen);

    auto layerWindow = LayerShellQt::Window::get(window);
    layerWindow->setScope(QStringLiteral("swiftpoint-presenter-area-frame"));
    layerWindow->setLayer(LayerShellQt::Window::LayerOverlay);
    auto anchors = LayerShellQt::Window::Anchors{LayerShellQt::Window::AnchorTop};
    anchors.setFlag(LayerShellQt::Window::AnchorBottom);
    anchors.setFlag(LayerShellQt::Window::AnchorLeft);
    anchors.setFlag(LayerShellQt::Window::AnchorRight);
    layerWindow->setAnchors(anchors);
    layerWindow->setExclusiveZone(-1);
    layerWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layerWindow->setActivateOnShow(false);
    layerWindow->setScreen(screen);

    m_previewFrames.push_back(window);
    window->setGeometry(screen->geometry());
    window->show();
  }
  component->deleteLater();
  emit previewFrameShownChanged(!m_previewFrames.isEmpty());
  emit presentationStateChanged();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setDetectionState(const QString& state)
{
  if (state == QLatin1String("found") || state == QLatin1String("notfound")) {
    m_dialog->showDetectionResult(state == QLatin1String("found"));
  }
  else if (state.isEmpty()) {
    m_dialog->clearDetectionResult();
  }
  if (state == QLatin1String("searching")) { ++m_searchSerial; } // before the search starts
  m_detectionState = state;
  emit presentationStateChanged();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::detectPreviewArea(int attempts, bool automatic)
{
  if (m_detecting) {
    m_detectAgain = true;
    m_detectAgainByUser = m_detectAgainByUser || !automatic;
    return;
  }
  // Not if the area is selected by hand. An automatic search also not if it or presentation mode
  // was switched off meanwhile.
  if (!m_areaSelectors.isEmpty()
      || (automatic && (!m_settings->mirrorAutoDetectArea() || !m_settings->mirrorEnabled()))) {
    if (m_detectionState == QLatin1String("searching")) { setDetectionState({}); }
    return;
  }

  // Take the screenshots here, compare them in a thread. Our own windows are not captured.
  struct Capture { QString name; QRect geometry; QImage image; QList<QRect> windows; };
  std::vector<Capture> captures;
  // On screens with windows of the presentation programs, only those are searched.
  const auto appWindows = m_autoPresentation ? m_autoPresentation->appWindows() : QList<QRect>();
  for (const auto screen : screens()) {
    QList<QRect> windows;
    for (const auto& window : appWindows) {
      const auto visible = window.intersected(screen->geometry());
      constexpr int minSize = 200; // smaller ones cannot show a usable preview
      if (visible.width() >= minSize && visible.height() >= minSize) { windows.push_back(visible); }
    }
    captures.push_back({screen->name(), screen->geometry(),
                        m_linuxDesktop->grabScreen(screen).toImage(), windows});
  }
  // Try the configured presentation screen first.
  std::stable_partition(captures.begin(), captures.end(), [this](const Capture& c) {
    return c.name == m_settings->mirrorTargetScreen();
  });

  m_detecting = true;
  m_detectAgain = false;
  m_detectAgainByUser = false;
  const int serial = ++m_searchSerial;
  const int round = m_detectionRound;
  const int edits = m_areaEdits;
  auto* thread = QThread::create([this, attempts, automatic, serial, round, edits, captures]() {
    QString target;
    QRect area;
    double difference = 255.0;

    // Searches the slide of the audience screen in a part of the presenter screen.
    const auto search = [&](const Capture& audience, const Capture& presenter, const QRect& part) {
      if (QThread::currentThread()->isInterruptionRequested()) { return; }
      const auto& g = presenter.geometry;
      const double scale = double(presenter.image.width()) / g.width(); // image pixels
      const QRect pixels(qRound((part.x() - g.x()) * scale), qRound((part.y() - g.y()) * scale),
                         qRound(part.width() * scale), qRound(part.height() * scale));
      const auto result = slidefinder::find(audience.image, presenter.image.copy(pixels));
      if (result.area.isEmpty() || result.difference >= difference) { return; }
      difference = result.difference;
      target = audience.name;
      area = QRect(part.x() + qRound(result.area.x() * part.width()),
                   part.y() + qRound(result.area.y() * part.height()),
                   qRound(result.area.width() * part.width()),
                   qRound(result.area.height() * part.height()));
    };

    // Nothing in the windows at the last try: they may not be the right ones, search it all.
    for (const bool wholeScreens : {false, true}) {
      if (wholeScreens && (attempts > 1 || !area.isEmpty())) { break; }
      for (const auto& audience : captures) {
        for (const auto& presenter : captures) {
          if (&audience == &presenter) { continue; }
          if (wholeScreens) { // those without windows are searched already
            if (!presenter.windows.isEmpty()) { search(audience, presenter, presenter.geometry); }
          }
          else if (presenter.windows.isEmpty()) {
            search(audience, presenter, presenter.geometry);
          }
          else {
            for (const auto& window : presenter.windows) { search(audience, presenter, window); }
          }
        }
        if (!area.isEmpty()) { break; }
      }
    }

    QMetaObject::invokeMethod(this, [this, attempts, automatic, serial, round, edits, target, area]() {
      m_detecting = false;
      const bool edited = edits != m_areaEdits;
      const bool byUser = !automatic || (m_detectAgain && m_detectAgainByUser);
      if (!byUser && (!m_settings->mirrorAutoDetectArea() || !m_settings->mirrorEnabled())) {
        setDetectionState({}); // switched off meanwhile: keep the values
      }
      else if (edited || round != m_detectionRound) {
        // The screenshots are outdated. Search again, unless the area was just set by hand.
        if (m_detectAgain || !edited) {
          QTimer::singleShot(1500, this, [this, byUser]() { detectPreviewArea(4, !byUser); });
        }
        else {
          setDetectionState({});
        }
      }
      else if (!area.isEmpty()) {
        m_areaDetected = true;
        qCInfo(PRESENTER_MAIN_LOG).noquote() << "Slide preview found:" << area << "for screen" << target;
        m_settings->setMirrorTargetScreen(target);
        m_settings->setMirrorSourceRect(area);
        setDetectionState(QStringLiteral("found"));
      }
      else if (attempts > 1) {
        QTimer::singleShot(2000, this, [this, attempts, automatic, serial, edits]() {
          if (serial != m_searchSerial) { return; } // a newer search took over
          if (edits == m_areaEdits) { detectPreviewArea(attempts - 1, automatic); }
          else { setDetectionState({}); }
        });
      }
      else {
        qCInfo(PRESENTER_MAIN_LOG) << "Slide preview not found.";
        setDetectionState(QStringLiteral("notfound"));
      }
    }, Qt::QueuedConnection);
  });
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  connect(this, &PresenterApplication::aboutToQuit, thread, [thread]() {
    thread->requestInterruption();
    thread->wait();
  });
  thread->start();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::detectPreviewAreaOnce()
{
  if (!m_settings->mirrorAutoDetectArea() || m_areaDetected || m_detectionScheduled) { return; }
  // The slide show needs a moment to appear, so wait and retry a few times.
  m_detectionScheduled = true;
  QTimer::singleShot(1500, this, [this]() {
    m_detectionScheduled = false;
    if (m_settings->mirrorEnabled() && !m_areaDetected) { detectPreviewArea(4, true); }
  });
}

// -------------------------------------------------------------------------------------------------
// The window with the slide preview was moved or resized: search the preview again.
void PresenterApplication::reportWindowMoved(const QString& windowClass, const QRect& before)
{
  const auto apps = m_settings->mirrorAutoApps();
  if (std::none_of(apps.cbegin(), apps.cend(), [&windowClass](const QString& app) {
        return auto_app::matches(auto_app::name(app), windowClass);
      })) {
    return;
  }
  // As long as nothing was found, any window of these applications may be the one.
  const auto area = m_settings->mirrorSourceRect();
  if (m_areaDetected && !before.contains(area.center())) { return; }
  forgetDetectedArea();
  if (m_settings->mirrorEnabled()) { detectPreviewAreaOnce(); }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::forgetDetectedArea()
{
  m_areaDetected = false;
  ++m_detectionRound;
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::previewAreaSelected(int x, int y, int width, int height)
{
  m_settings->setMirrorSourceRect(QRect(x, y, width, height));
  ++m_areaEdits; // also if confirmed unchanged
  m_detectAgain = false;
  closeAreaSelection();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::closeAreaSelection()
{
  for (const auto window : m_areaSelectors) { window->deleteLater(); }
  m_areaSelectors.clear();
  m_spotlight->setHighlighting(false);
  if (m_restoreDialog) { showAndActivate(m_dialog.get()); }
}

namespace {
const auto keepFocusScript = QStringLiteral("swiftpoint-presenter-keepfocus");

QDBusMessage kwinScripting(const QString& method, const QVariantList& arguments)
{
  auto message = QDBusMessage::createMethodCall(
    QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
    QStringLiteral("org.kde.kwin.Scripting"), method);
  message.setArguments(arguments);
  return QDBusConnection::sessionBus().call(message);
}
} // namespace

// -------------------------------------------------------------------------------------------------
// Shows the preferences without taking the focus. Wayland has no request for that, and KWin
// focuses new windows: a short-lived KWin script hands the focus back.
void PresenterApplication::showPreferencesBehind()
{
  const QDir dir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
  dir.mkpath(QStringLiteral("."));
  QFile script(dir.filePath(QStringLiteral("keepfocus.js"))); // KWin needs a file on disk
  if (script.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    // Only until the preferences are there: afterwards switching to them has to work.
    script.write(QStringLiteral(
      "let previous = workspace.activeWindow;\n"
      "const ours = window => window && window.pid === %1;\n"
      "function giveBack(window) {\n"
      "    window.demandsAttention = false;\n"
      "    if (previous) { workspace.activeWindow = previous; workspace.raiseWindow(previous); }\n"
      "}\n"
      "function activated(window) {\n"
      "    if (ours(window) && window.normalWindow) giveBack(window);\n"
      "    else if (window && !ours(window)) previous = window;\n"
      "}\n"
      // Activated once and given back, they are next in the window switcher.
      "function added(window) {\n"
      "    if (!ours(window) || !window.normalWindow) return;\n"
      "    workspace.activeWindow = window;\n"
      "    giveBack(window);\n"
      "    workspace.windowActivated.disconnect(activated);\n"
      "    workspace.windowAdded.disconnect(added);\n"
      "}\n"
      "workspace.windowActivated.connect(activated);\n"
      "workspace.windowAdded.connect(added);\n"
      "callDBus('org.swiftpoint.Presenter', '/org/swiftpoint/Presenter/Control',\n"
      "         'org.swiftpoint.Presenter', 'KeepFocusReady');\n").arg(applicationPid()).toUtf8());
    script.close();
    kwinScripting(QStringLiteral("unloadScript"), {keepFocusScript});
    kwinScripting(QStringLiteral("loadScript"), {script.fileName(), keepFocusScript});
    kwinScripting(QStringLiteral("start"), {});
  }

  // The script reports when it is in place; the timer is in case it cannot.
  m_preferencesPending = true;
  QTimer::singleShot(500, this, &PresenterApplication::showPreferencesNow);
}

// -------------------------------------------------------------------------------------------------
// Runs a one-shot KWin script, "%1" in it stands for our process id.
void PresenterApplication::runKWinScript(const QString& name, const QString& code)
{
  const QDir dir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
  dir.mkpath(QStringLiteral("."));
  QFile script(dir.filePath(name + QStringLiteral(".js"))); // KWin needs a file on disk
  if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)) { return; }
  script.write(code.arg(applicationPid()).toUtf8());
  script.close();
  const auto scriptName = QStringLiteral("swiftpoint-presenter-") + name;
  kwinScripting(QStringLiteral("unloadScript"), {scriptName});
  kwinScripting(QStringLiteral("loadScript"), {script.fileName(), scriptName});
  kwinScripting(QStringLiteral("start"), {});
}

// -------------------------------------------------------------------------------------------------
// In presentation mode a KWin script tells whether the pointer is over the slide preview.
void PresenterApplication::updatePointerWatch(bool stop)
{
  const auto area = !stop && m_settings->mirrorEnabled()
                    && m_spotlight->anySpotlightDeviceConnected()
                    ? m_settings->mirrorSourceRect() : QRect();
  if (area.isEmpty() && m_watchedArea.isEmpty()) { return; }
  if (area == m_watchedArea) { return; }
  m_watchedArea = area;
  m_spotlight->setPointerOverPreview(std::nullopt);
  if (area.isEmpty()) {
    kwinScripting(QStringLiteral("unloadScript"),
                  {QStringLiteral("swiftpoint-presenter-pointerwatch")});
    return;
  }

  // The script only calls when the pointer enters or leaves the area.
  runKWinScript(QStringLiteral("pointerwatch"), QStringLiteral(
    "// Of process %1.\n"
    "const area = {x: ") + QString::number(area.x()) + QStringLiteral(", y: ")
    + QString::number(area.y()) + QStringLiteral(", width: ") + QString::number(area.width())
    + QStringLiteral(", height: ") + QString::number(area.height()) + QStringLiteral("};\n"
    "let last = null;\n"
    "function check() {\n"
    "    const p = workspace.cursorPos;\n"
    "    const over = p.x >= area.x && p.x < area.x + area.width\n"
    "        && p.y >= area.y && p.y < area.y + area.height;\n"
    "    if (over === last) return;\n"
    "    last = over;\n"
    // Only call a running instance: the call would otherwise start the application again.
    "    callDBus('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus',\n"
    "             'NameHasOwner', 'org.swiftpoint.Presenter', running => {\n"
    "        if (running) callDBus('org.swiftpoint.Presenter',\n"
    "            '/org/swiftpoint/Presenter/Control', 'org.swiftpoint.Presenter',\n"
    "            'ReportPointerOverPreview', over);\n"
    "    });\n"
    "}\n"
    "workspace.cursorPosChanged.connect(check);\n"
    "check();\n"));
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::reportPointerOverPreview(bool over)
{
  if (!m_watchedArea.isEmpty()) { m_spotlight->setPointerOverPreview(over); }
}

// -------------------------------------------------------------------------------------------------
// After a note: activate the window that was active before. Our overlay would stay the active one.
void PresenterApplication::refocusAfterNote()
{
  const auto id = QUuid(m_focusBeforeNote);
  if (id.isNull() || m_highlighter->noting() || !m_areaSelectors.isEmpty()) { return; }
  runKWinScript(QStringLiteral("refocus"), QStringLiteral(
    "const active = workspace.activeWindow;\n"
    // Not if something else was activated meanwhile.
    "if (!active || (active.pid === %1 && active.skipTaskbar)) {\n"
    "    const previous = workspace.windowList().find(w => String(w.internalId) === '")
    + id.toString() + QStringLiteral("');\n"
    "    if (previous) workspace.activeWindow = previous;\n"
    "}\n"));
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::showPreferencesNow()
{
  if (!std::exchange(m_preferencesPending, false)) { return; }
  m_dialog->unminimize();
  m_dialog->show();
  QTimer::singleShot(2000, this, []() {
    kwinScripting(QStringLiteral("unloadScript"), {keepFocusScript});
  });
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::spotlightWindowClicked()
{
  m_spotlight->setSpotActive(false);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::cursorExitedWindow()
{
  if (m_spotlight->spotActive() && !m_settings->overlayOnAllScreens()) { setScreenForCursorPos(); }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::cursorEntered(quint64 screen)
{
  setCurrentSpotScreen(screen);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::cursorPositionChanged(const QPointF& pos)
{
  m_spotlight->setPointerPosition(pos.toPoint());
  setCurrentCursorPos(pos);
}

// -------------------------------------------------------------------------------------------------
// Switches the overlay on when it becomes wanted and off again afterwards. Not if it was on
// before, or was switched by the user in the meantime.
void PresenterApplication::updateAutoOverlay()
{
  const bool wanted = m_presenting
    || (m_settings->mirrorEnablesOverlay() && m_settings->mirrorEnabled());
  const bool newlyWanted = wanted && !m_autoOverlayWanted;
  m_autoOverlayWanted = wanted; // before the changes below, see overlayDisabledChanged
  if (newlyWanted && m_settings->overlayDisabled() && !m_noAutoOverlay) {
    // Not stored: it is not the user's choice, however the application ends.
    m_settings->setOverlayDisabled(false, false);
    m_overlayEnabledByPresentation = true; // after the change, which clears it
  }
  else if (!wanted && m_overlayEnabledByPresentation) {
    m_overlayEnabledByPresentation = false;
    m_settings->setOverlayDisabled(true);
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::updatePointerArea()
{
  // In presentation mode spot, highlighter and pointer stay in the preview area. With the automatic mode only
  // while one of the presentation applications is in the foreground, otherwise always. Never while
  // the preferences (or one of their dialogs) have the focus; the overlay is not a widget.
  QRect area;
  if (m_settings->mirrorEnabled() && m_settings->mirrorKeepInside() && !activeWindow()
      && (!m_settings->mirrorAutoEnabled()
          || (m_autoPresentation && m_autoPresentation->appInForeground()))
      // The highlighter works without the overlay.
      && (!m_settings->overlayDisabled() || highlighterEnabled() || m_highlighter->noting())
      && m_areaSelectors.isEmpty())
  {
    // Only if the area is on a screen at all, otherwise the pointer could never reach it.
    const auto currentScreens = screens();
    const auto preview = m_settings->mirrorSourceRect();
    const bool previewVisible = std::any_of(currentScreens.cbegin(), currentScreens.cend(),
      [&preview](const QScreen* s) { return s->geometry().intersects(preview); });
    if (previewVisible) { area = preview; }
  }

  m_spotlight->setPointerArea(area);
  if (m_pointerArea == area) { return; }
  m_pointerArea = area;
  qCInfo(PRESENTER_MAIN_LOG).noquote() << "Pointer limited to:" << area;
  emit pointerAreaChanged();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::dropBrokenStream(QWindow* window, QObject* stream)
{
  const auto screencast = qobject_cast<KWinScreencastStream*>(stream);
  if (!screencast) { return; }
  // A screenshot takes its place, the next time a new stream is tried.
  const auto drop = [this, window, screencast]() {
    if (window->property("desktopStream").value<QObject*>() != screencast) { return; }
    window->setProperty("desktopStream", QVariant::fromValue<QObject*>(nullptr));
    screencast->deleteLater();
    if (window->screen()) {
      window->setProperty("desktopPixmap", m_linuxDesktop->grabScreen(window->screen()));
    }
  };
  connect(screencast, &KWinScreencastStream::errorChanged, this, drop);
  connect(screencast, &KWinScreencastStream::closed, this, drop);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::updateOverlayWindow(QWindow* window, QScreen* screen)
{
  if (screen == nullptr) {
    return;
  }

  if (window->screen() == screen && screen->geometry() == window->geometry()) {
    return;
  }

  window->setProperty("screenId", quint64(screen));
  window->setProperty("screenName", screen->name());

  const bool wasSpotActive = m_spotlight->spotActive();

  m_overlayVisible = false;
  emit overlayVisibleChanged(false);

  window->hide();

  auto layerWindow = LayerShellQt::Window::get(window);
  layerWindow->setScreen(screen);
  layerWindow->setDesiredSize(QSize(0, 0));
  window->setScreen(screen);

  if (wasSpotActive) {
    QTimer::singleShot(0, this, [this](){
      if (m_spotlight->spotActive()) {
        emit m_spotlight->spotActiveChanged(true);
      } else {
        m_spotlight->setSpotActive(true);
      }
    });
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setScreenForCursorPos()
{
  updateOverlayWindow(m_overlayWindows.first(), screenAtCursorPos());
}

// -------------------------------------------------------------------------------------------------
QScreen* PresenterApplication::screenAtCursorPos() const
{
  return this->screenAt(QCursor::pos());
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setupScreenOverlays()
{
  m_screenWindowMap.clear();

  const auto currentScreens = screens();
  if (currentScreens.empty())
  {
    for (const auto window : m_overlayWindows) { window->deleteLater(); }
    m_overlayWindows.clear();
    return;
  }

  // disconnect any connected screen signals previously connected to `this`
  // and connect to geometryChanged signal to update overlay windows on screen geometry changes
  for (const auto screen : currentScreens) {
    disconnect(screen, nullptr, this, nullptr);
    connect(screen, &QScreen::geometryChanged, this, [this, screen]()
    {
      emit screenLayoutChanged();
      if (m_settings->overlayOnAllScreens())
      {
        const auto it = m_screenWindowMap.find(screen);
        if (it == m_screenWindowMap.cend()) { return; }
        updateOverlayWindow(it->second, it->first);
      }
      else {
        setScreenForCursorPos();
      }
    });
  }

  // Adapt number of overlay windows depending on multiScreenOverlayEnabled() and
  // the number of screens
  const int numOverlayWindows = m_settings->overlayOnAllScreens() ? currentScreens.size() : 1;
  const bool wasSpotActive = m_spotlight->spotActive();

  while (m_overlayWindows.size() > numOverlayWindows) {
    m_overlayWindows.back()->deleteLater();
    m_overlayWindows.pop_back();
 }

  while (m_overlayWindows.size() < numOverlayWindows) {
    m_overlayWindows.push_back(createOverlayWindow());
  }

  // Default behavior - only one overlay window that is moved across sreens
  if (!m_settings->overlayOnAllScreens())
  {
    for (const auto screen : currentScreens) {
      m_screenWindowMap[screen] = m_overlayWindows.front();
    }
  }
  else
  { // multi-screen overlays enabled: assign overlay windows to screens
    auto wit = m_overlayWindows.cbegin();
    for (const auto screen : currentScreens) {
      m_screenWindowMap[screen] = (*wit);
      updateOverlayWindow(*wit, screen);
      ++wit;
    }
  }

  // If the spotlight was active was active when calling the setup function,
  // make sure it will be activated again.
  if (wasSpotActive) {
    QTimer::singleShot(0, this, [this](){
      if (m_spotlight->spotActive()) {
        emit m_spotlight->spotActiveChanged(true);
      } else {
        m_spotlight->setSpotActive(true);
      }
    });
  }
}

// -------------------------------------------------------------------------------------------------
quint64 PresenterApplication::currentSpotScreen() const
{
  return m_currentSpotScreen;
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setCurrentSpotScreen(quint64 screen)
{
  if (m_currentSpotScreen == screen) { return; }
  m_currentSpotScreen = screen;
  emit currentSpotScreenChanged(m_currentSpotScreen);
}

// -------------------------------------------------------------------------------------------------
QPointF PresenterApplication::currentCursorPos() const
{
  return m_currentCursorPos;
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::setCurrentCursorPos(const QPointF& pos)
{
  if (pos == m_currentCursorPos) { return; }
  m_currentCursorPos = pos;
  emit currentCursorPosChanged(m_currentCursorPos);
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::activate()
{
  if (m_dialog) {
    showPreferences(true);
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::applyCommands(const QStringList& commands)
{
  for (const auto& command : commands) {
    const auto trimmedCommand = command.trimmed();
    if (!trimmedCommand.isEmpty()) {
      applyCommand(trimmedCommand);
    }
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::applyCommand(const QString& command)
{
  const QString cmdKey = command.section('=', 0, 0).trimmed();
  const QString cmdValue = command.section('=', 1).trimmed();

  if (cmdKey == "quit")
  {
    qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received quit command.");
    this->quit();
  }
  else if (cmdKey == "spot.size.adjust")
  {
    bool ok = false;
    int const sizeAdjust = cmdValue.toInt(&ok);
    if (ok) {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command spot.size.adjust = %1%2").arg(sizeAdjust > 0 ? "+" : "").arg(sizeAdjust);
      m_settings->setSpotSize(m_settings->spotSize() + sizeAdjust);
    } else {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received invalid value for command spot.size.adjust");
    }
  }
  else if (cmdKey == "spot")
  {
    const auto active = switchValue(cmdValue, m_spotlight->spotActive());
    if (!active) {
      // A typo must not switch anything.
      qCWarning(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received invalid value '%1' for command 'spot'").arg(cmdValue);
    } else {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command spot = %1").arg(*active);
      m_spotlight->setSpotActive(*active);
    }
  }
  else if (cmdKey == "highlighter")
  {
    const auto value = cmdValue.toLower();
    qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command highlighter = %1").arg(value);
    if (value == "note") { startTextNote(); }
    else if (value == "clear") { clearHighlighter(); }
    else if (const auto enable = switchValue(value, highlighterEnabled())) {
      setHighlighterEnabled(*enable);
    }
    else {
      qCWarning(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received invalid value '%1' for command 'highlighter'").arg(cmdValue);
    }
  }
  else if (cmdKey == "settings" || cmdKey == "preferences")
  {
    // Without a value they are shown.
    const auto value = cmdValue.toLower();
    std::optional<bool> show;
    if (value.isEmpty() || value == "show") { show = true; }
    else if (value == "hide") { show = false; }
    // Minimized they count as not shown: with --minimize-only that is how they are hidden.
    else { show = switchValue(value, m_dialog->isVisible() && !m_dialog->minimized()); }
    if (!show) {
      qCWarning(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received invalid value '%1' for command 'settings'").arg(cmdValue);
    } else {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command settings = %1").arg(*show);
      showPreferences(*show);
    }
  }
  else if (cmdKey == "preset")
  {
    qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command preset = %1").arg(cmdValue);
    if (!cmdValue.isEmpty()) { m_settings->loadPreset(cmdValue); }
  }
  else if (cmdValue.size())
  {
    const auto& properties = m_settings->stringProperties();
    const auto it = std::find_if(properties.cbegin(), properties.cend(),
    [&cmdKey](const auto& pair){
      return (pair.first == cmdKey);
    });
    if (it != m_settings->stringProperties().cend() && !it->second.accepts(cmdValue)) {
      // A typo must not overwrite the stored setting.
      qCWarning(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received invalid value '%1' for command '%2'").arg(cmdValue, cmdKey);
    }
    else if (it != m_settings->stringProperties().cend()) {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command '%1'='%2'").arg(cmdKey).arg(cmdValue);
      it->second.setFunction(cmdValue);
    }
    else {
      // string property not found...
      qCWarning(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received unknown command key (%1)").arg(cmdKey);
    }
  }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::showPreferences(bool show)
{
  if (show)
  {
    showAndActivate(m_dialog.get());
  }
  else {
    m_dialog->reject();
  }
}
