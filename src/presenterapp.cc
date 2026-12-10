// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "presenterapp.h"

#include "deviceswidget.h"

#include "autopresentation.h"

#include "imageitem.h"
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

#include <algorithm>
#include <QWindow>

#include <memory>
#include <utility>

namespace {
constexpr auto notificationComponent = "swiftpoint-presenter";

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
    QTimer::singleShot(0, this, [this](){ m_dialog->show(); m_dialog->showMinimized(); });
  }

  // Create qml engine and register context properties
  m_qmlEngine = new QQmlApplicationEngine(this);
  m_qmlEngine->rootContext()->setContextProperty("Settings", m_settings);
  m_qmlEngine->rootContext()->setContextProperty("PreferencesDialog", &*m_dialog);
  m_qmlEngine->rootContext()->setContextProperty("PresenterApp", this);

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
  connect(m_settings, &Settings::overlayDisabledChanged, this, [this]() {
    m_overlayEnabledByPresentation = false;
  });

  // Find the preview of the presenter view automatically. The slide show needs a moment to
  // appear, so wait and retry a few times.
  connect(m_autoPresentation, &AutoPresentation::matched, this, [this]() {
    if (m_settings->mirrorAutoDetectArea()) {
      QTimer::singleShot(1500, this, [this]() { detectPreviewArea(4); });
    }
  });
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

  setupNotifications();

  connect(this, &PresenterApplication::aboutToQuit, this, [this](){
    delete m_autoPresentation; // unloads the KWin script
    m_autoPresentation = nullptr;
    m_linuxDesktop->setShakeCursorEffectSuppressed(false);
    for (const auto window : m_overlayWindows) { delete window; }
    m_overlayWindows.clear();
    m_screenWindowMap.clear();
  });

  // Setup the spotlight connections.
  setupSpotlight();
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

  // Without the fade out of the usual hiding: a click of the presenter is passed on afterwards.
  connect(m_spotlight, &Spotlight::overlayRemovalRequested, this, [this]() {
    for (const auto window : m_overlayWindows) { window->hide(); }
  });

  // Handling of spotlight window when mouse move events from spotlight device are detected
  connect(m_spotlight, &Spotlight::spotActiveChanged, this,
  [this](bool active)
  {
    if (active) { updatePointerArea(); }
    if (active && !m_settings->overlayDisabled() && m_areaSelectors.isEmpty())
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
            if (stream && streamScreenId != currentScreenId) {
              window->setProperty("desktopStream",
                                  QVariant::fromValue<QObject*>(nullptr));
              stream->deleteLater();
              stream = nullptr;
            }
            if (!stream) {
              stream = m_linuxDesktop->streamScreen(window->screen(), window);
              window->setProperty("desktopStream", QVariant::fromValue(stream));
              window->setProperty("desktopStreamScreenId", currentScreenId);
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
      // Click through at once: the window below gets the pointer right away instead of when the
      // overlay is gone a moment later (otherwise it needed a click before it reacted).
      for (const auto window : m_overlayWindows) { window->setFlag(Qt::WindowTransparentForInput, true); }
      QTimer::singleShot(200, this, [this]() {
        if (m_spotlight->spotActive()) { return; }
        for (const auto window : m_overlayWindows) { window->hide(); }
      });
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

  addAction(
    QStringLiteral("toggle_presentation_mode"), i18n("Enable/Disable Presentation Mode"),
    QStringLiteral("view-presentation"),
    [this]() { m_settings->setMirrorEnabled(!m_settings->mirrorEnabled()); });

  addAction(
    QStringLiteral("toggle_spotlight"), i18n("Toggle Spotlight"),
    QStringLiteral("view-visible"),
    [this]() {
      if (!m_settings->overlayDisabled()) {
        m_control->SetSpotlightActive(!m_control->spotlightActive());
      }
    });
  addAction(
    QStringLiteral("toggle_overlay"), i18n("Enable/Disable Overlay"),
    QStringLiteral("view-hidden"),
    [this]() {
      const bool disable = !m_settings->overlayDisabled();
      m_settings->setOverlayDisabled(disable);
      if (disable) { m_spotlight->setSpotActive(false); }
    });
  addAction(
    QStringLiteral("show_preferences"), i18n("Show Preferences"),
    QStringLiteral("configure"),
    [this]() { m_control->ShowPreferences(); });
  addAction(
    QStringLiteral("start_restart_timer"), i18n("Start or Restart Presentation Timer"),
    QStringLiteral("chronometer"),
    [this]() { m_control->RestartTimer(); });
  addAction(
    QStringLiteral("reset_timer"), i18n("Reset Presentation Timer"),
    QStringLiteral("edit-undo"),
    [this]() { m_control->ResetTimer(); });
  addAction(
    QStringLiteral("next_preset"), i18n("Next Spotlight Preset"),
    QStringLiteral("go-next"),
    [this]() { m_control->loadNextPreset(); });
  addAction(
    QStringLiteral("previous_preset"), i18n("Previous Spotlight Preset"),
    QStringLiteral("go-previous"),
    [this]() { m_control->loadPreviousPreset(); });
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
    const auto text = disabled ? i18n("The spotlight overlay is switched off.")
                               : i18n("The spotlight overlay is switched on.");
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
  if (m_autoPresentation) { m_autoPresentation->reportActiveWindow(windowClass, fullScreen); }
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::selectPreviewArea()
{
  if (!m_areaSelectors.isEmpty()) { return; }

  auto* component = new QQmlComponent(m_qmlEngine, QUrl(QStringLiteral("qrc:/areaselect.qml")), m_qmlEngine);
  if (component->status() != QQmlComponent::Status::Ready) {
    qCWarning(PRESENTER_MAIN_LOG).noquote() << component->errorString();
    component->deleteLater();
    return;
  }

  // The preferences dialog may cover the preview; it is shown again afterwards.
  m_spotlight->setSpotActive(false);
  const bool dialogWasVisible = m_dialog->isVisible();
  m_dialog->hide();
  m_restoreDialog = dialogWasVisible;

  for (const auto screen : screens())
  {
    auto* window = qobject_cast<QWindow*>(component->create());
    if (!window) { continue; }
    window->setProperty("screenOrigin", screen->geometry().topLeft());
    window->setScreen(screen);

    auto layerWindow = LayerShellQt::Window::get(window);
    layerWindow->setScope(QStringLiteral("swiftpoint-presenter-area-selection"));
    layerWindow->setLayer(LayerShellQt::Window::LayerOverlay);
    auto anchors = LayerShellQt::Window::Anchors{LayerShellQt::Window::AnchorTop};
    anchors.setFlag(LayerShellQt::Window::AnchorBottom);
    anchors.setFlag(LayerShellQt::Window::AnchorLeft);
    anchors.setFlag(LayerShellQt::Window::AnchorRight);
    layerWindow->setAnchors(anchors);
    layerWindow->setExclusiveZone(-1); // cover panels too, so coordinates match the screen
    layerWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    layerWindow->setScreen(screen);

    connect(window, SIGNAL(selected(int,int,int,int)), this, SLOT(previewAreaSelected(int,int,int,int)));
    connect(window, SIGNAL(cancelled()), this, SLOT(closeAreaSelection()));
    m_areaSelectors.push_back(window);
    window->setGeometry(screen->geometry());
    window->show();
  }
  component->deleteLater();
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
  m_detectionState = state;
  emit presentationStateChanged();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::detectPreviewArea(int attempts)
{
  if (m_detecting || !m_areaSelectors.isEmpty()) { return; }

  // Take the screenshots here, compare them in a thread. Our own windows are not captured.
  struct Capture { QString name; QRect geometry; QImage image; };
  std::vector<Capture> captures;
  for (const auto screen : screens()) {
    captures.push_back({screen->name(), screen->geometry(),
                        m_linuxDesktop->grabScreen(screen).toImage()});
  }
  // Try the configured presentation screen first.
  std::stable_partition(captures.begin(), captures.end(), [this](const Capture& c) {
    return c.name == m_settings->mirrorTargetScreen();
  });

  m_detecting = true;
  auto* thread = QThread::create([this, attempts, captures]() {
    QString target;
    QRect area;
    double difference = 255.0;
    for (const auto& audience : captures) {
      for (const auto& presenter : captures) {
        if (&audience == &presenter) { continue; }
        const auto result = slidefinder::find(audience.image, presenter.image);
        if (result.area.isEmpty() || result.difference >= difference) { continue; }
        difference = result.difference;
        target = audience.name;
        const auto& g = presenter.geometry;
        area = QRect(g.x() + qRound(result.area.x() * g.width()),
                     g.y() + qRound(result.area.y() * g.height()),
                     qRound(result.area.width() * g.width()),
                     qRound(result.area.height() * g.height()));
      }
      if (!area.isEmpty()) { break; }
    }

    QMetaObject::invokeMethod(this, [this, attempts, target, area]() {
      m_detecting = false;
      if (!area.isEmpty()) {
        qCInfo(PRESENTER_MAIN_LOG).noquote() << "Slide preview found:" << area << "for screen" << target;
        m_settings->setMirrorTargetScreen(target);
        m_settings->setMirrorSourceRect(area);
        setDetectionState(QStringLiteral("found"));
      }
      else if (attempts > 1) {
        QTimer::singleShot(2000, this, [this, attempts]() { detectPreviewArea(attempts - 1); });
      }
      else {
        qCInfo(PRESENTER_MAIN_LOG) << "Slide preview not found.";
        setDetectionState(QStringLiteral("notfound"));
      }
    }, Qt::QueuedConnection);
  });
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  connect(this, &PresenterApplication::aboutToQuit, thread, [thread]() { thread->wait(); });
  thread->start();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::previewAreaSelected(int x, int y, int width, int height)
{
  m_settings->setMirrorSourceRect(QRect(x, y, width, height));
  closeAreaSelection();
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::closeAreaSelection()
{
  for (const auto window : m_areaSelectors) { window->deleteLater(); }
  m_areaSelectors.clear();
  if (m_restoreDialog) { showAndActivate(m_dialog.get()); }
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
  if (wanted && !m_autoOverlayWanted && m_settings->overlayDisabled()) {
    m_settings->setOverlayDisabled(false);
    m_overlayEnabledByPresentation = true; // after the change, which clears it
  }
  else if (!wanted && m_overlayEnabledByPresentation) {
    m_overlayEnabledByPresentation = false;
    m_settings->setOverlayDisabled(true);
  }
  m_autoOverlayWanted = wanted;
}

// -------------------------------------------------------------------------------------------------
void PresenterApplication::updatePointerArea()
{
  // In presentation mode spot and pointer stay in the preview area. With the automatic mode only
  // while one of the presentation applications is in the foreground, otherwise always. Never while
  // the preferences (or one of their dialogs) have the focus; the overlay is not a widget.
  QRect area;
  if (m_settings->mirrorEnabled() && m_settings->mirrorKeepInside() && !activeWindow()
      && (!m_settings->mirrorAutoEnabled()
          || (m_autoPresentation && m_autoPresentation->appInForeground()))
      && !m_settings->overlayDisabled() && m_areaSelectors.isEmpty())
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
    if (cmdValue.isEmpty()) {
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received empty command value for command spot");
    } else if (cmdValue.toLower() == "toggle") {
      m_spotlight->setSpotActive(!m_spotlight->spotActive());
    }
    else {
      const bool active = (cmdValue.toLower() == "on"
                            || cmdValue == "1"
                            || cmdValue.toLower() == "true");
      qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command spot = %1").arg(active);
      m_spotlight->setSpotActive(active);
    }
  }
  else if (cmdKey == "settings" || cmdKey == "preferences")
  {
    const bool show = !(cmdValue.toLower() == "hide" || cmdValue == "0");
    qCDebug(PRESENTER_COMMAND_LOG).noquote() << QStringLiteral("Received command settings = %1").arg(show);
    showPreferences(show);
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
    if (it != m_settings->stringProperties().cend()) {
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
