// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include "devicescan.h"

#include <QApplication>
#include <QPointer>
#include <QSet>

#include <map>
#include <memory>

class KAboutApplicationDialog;
class KActionCollection;
class KDBusService;
class LinuxDesktop;
class PreferencesDialog;
class PresentationTimer;
class QAction;
class PresenterControl;
class AutoPresentation;
class Highlighter;
class QQmlApplicationEngine;
class QQmlComponent;
class Settings;
class Spotlight;

class PresenterApplication : public QApplication
{
  Q_OBJECT
  Q_PROPERTY(bool overlayVisible READ overlayVisible NOTIFY overlayVisibleChanged)
  Q_PROPERTY(quint64 currentSpotScreen READ currentSpotScreen NOTIFY currentSpotScreenChanged)
  Q_PROPERTY(QPointF currentCursorPos READ currentCursorPos NOTIFY currentCursorPosChanged)
  Q_PROPERTY(QRect pointerArea READ pointerArea NOTIFY pointerAreaChanged)

public:
  struct Options {
    QString configFile;
    bool enableUInput = true; // enable virtual uinput device
    bool showPreferencesOnStart = false;
    bool dialogMinimizeOnly = false;
    bool disableOverlay = false;
    bool hideSysTrayIcon = false;
    QStringList commands;
    std::vector<SupportedDevice> additionalDevices;
  };

  explicit PresenterApplication(int &argc, char **argv, const Options& options);
  virtual ~PresenterApplication() override;

  KDBusService* dbusService() const { return m_dbusService; }
  bool isPrimaryInstance() const { return m_primaryInstance; }
  int startupExitCode() const { return m_startupExitCode; }
  bool overlayVisible() const { return m_overlayVisible; }
  void activate();
  /// The highlighter is independent of the spotlight overlay and its presets.
  bool highlighterEnabled() const { return m_highlighting; }
  /// Drawings stay on the screen while it is off, until they are erased or cleared.
  void setHighlighterEnabled(bool enable);
  Q_INVOKABLE void endHighlighter() { setHighlighterEnabled(false); }
  /// With a button on the screen that switches the highlighter off again.
  void startHighlighterWithExitButton();
  void clearHighlighter();
  /// Type a text note next to the pointer; switches the highlighter on if needed.
  void startTextNote();
  void applyCommands(const QStringList& commands);
  void reportActiveWindow(const QString& windowClass, bool fullScreen);
  void reportPointerOverPreview(bool over); // from the KWin script

signals:
  /// Preview frame, detection result or recently used applications changed.
  void presentationStateChanged();
  void screenLayoutChanged(); //!< a screen was moved or resized
  void previewFrameShownChanged(bool shown);
  void overlayVisibleChanged(bool visible);
  void currentSpotScreenChanged(quint64 screen);
  void currentCursorPosChanged(const QPointF& pos);
  void pointerAreaChanged();

public slots:
  void cursorExitedWindow();
  void cursorEntered(quint64 screen);
  void spotlightWindowClicked();
  void cursorPositionChanged(const QPointF& pos);
  void selectPreviewArea();
  void showPreviewFrame(bool show);
  void detectPreviewArea(int attempts = 1, bool automatic = false);
  void detectPreviewAreaOnce();
  void forgetDetectedArea();
  void updateEscapeShortcut();
  void refocusAfterNote();
  void runKWinScript(const QString& name, const QString& code);
  void beginTextNote(const QString& activeWindow);
  void reportWindowMoved(const QString& windowClass, const QRect& before);
  void setDetectionState(const QString& state);
  void previewAreaSelected(int x, int y, int width, int height);
  void closeAreaSelection();
  void newAreaStarted();

private:
  friend class PresenterControl;

  void applyCommand(const QString& command);
  void showAndActivate(QWidget* widget);
  void showPreferences(bool show = true);
  void showPreferencesBehind();
  void showPreferencesNow(); //!< second half of showPreferencesBehind
  void showAbout();
  void setScreenForCursorPos();
  QScreen* screenAtCursorPos() const;
  QWindow* createOverlayWindow();
  void createHighlighterWindows();
  void followScreens(); //!< adjusts drawings, notes and frames to moved screens
  void removeHighlighterWindows();
  void toggleSpotlight();
  void raiseOverlayWindows();
  void setHighlighterWindowsActive(bool active);
  void updateOverlayWindow(QWindow* window, QScreen* screen);
  void dropBrokenStream(QWindow* window, QObject* stream);
  void setupScreenOverlays();
  quint64 currentSpotScreen() const;
  void setCurrentSpotScreen(quint64 screen);
  QPointF currentCursorPos() const;
  QRect pointerArea() const { return m_pointerArea; }
  void updatePointerArea();
  void setCurrentCursorPos(const QPointF& pos);

  void setupControlService(Options const& options);
  void setupGlobalShortcuts();
  void setupNotifications();
  void setupSpotlight();

private:
  std::unique_ptr<PreferencesDialog> m_dialog;
  QPointer<KAboutApplicationDialog> m_aboutDialog;
  KActionCollection* m_actionCollection = nullptr;
  KDBusService* m_dbusService = nullptr;
  PresenterControl* m_control = nullptr;
  Settings* m_settings = nullptr;
  Spotlight* m_spotlight = nullptr;
  PresentationTimer* m_presentationTimer = nullptr;
  LinuxDesktop* m_linuxDesktop = nullptr;
  QQmlApplicationEngine* m_qmlEngine = nullptr;
  QQmlComponent* m_windowQmlComponent = nullptr;
  bool m_primaryInstance = false;
  int m_startupExitCode = 0;
  bool m_overlayVisible = false;

  QList<QWindow*> m_overlayWindows;
  QList<QWindow*> m_areaSelectors; // open while the preview area is selected
  bool m_restoreDialog = false;
  bool m_preferencesPending = false;
  bool m_followScreensPending = false;
  bool m_raisePending = false; // the overlay windows are to be mapped again once the spot ends
  QTimer* m_raiseTimer = nullptr;
  QTimer* m_streamIdleTimer = nullptr;
  QAction* m_escapeAction = nullptr; // global Esc while the highlighter is on
  bool m_notePending = false;
  QString m_focusBeforeNote; // window id
  QSet<QString> m_twinMonitors; // identities that more than one monitor reported
  QList<QWindow*> m_previewFrames; // frame around the preview area, if it is shown
  Highlighter* m_highlighter = nullptr;
  QList<QWindow*> m_highlighterWindows; // one per screen while it is on or something is drawn
  bool m_highlighting = false;
  bool m_highlighterExitButton = false;
  bool m_detecting = false;
  bool m_areaDetected = false; // automatically: not again until the presentation ends
  bool m_detectionScheduled = false;
  int m_detectionRound = 0; // counts the reasons to detect again
  int m_areaEdits = 0;      // changes of area or screen, a search started before is outdated
  bool m_detectAgain = false; // requested while a search was running
  bool m_detectAgainByUser = false;
  int m_searchSerial = 0;     // to drop the retry of a search that was followed by another
  QString m_detectionState; // result of the last preview detection: "", searching, found, notfound
  AutoPresentation* m_autoPresentation = nullptr;
  std::map<QScreen*, QWindow*> m_screenWindowMap;
  quint64 m_currentSpotScreen = 0;
  QPointF m_currentCursorPos;
  void updateAutoOverlay();
  bool m_noAutoOverlay = false;          // --disable-overlay
  void updatePointerWatch(bool stop = false);
  QRect m_watchedArea; // the preview area the KWin script of updatePointerWatch() watches
  bool m_presenting = false;             // a presentation runs, see AutoPresentation
  bool m_autoOverlayWanted = false;      // by presentation mode or a running presentation
  bool m_overlayEnabledByPresentation = false; // switched on automatically
  QRect m_pointerArea; // spot and pointer are kept in it (presentation mode)
};
