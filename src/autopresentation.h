// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QList>
#include <QObject>
#include <QRect>
#include <QStringList>

class QScreen;
class Settings;
class Spotlight;

/// Knows whether one of the configured applications is in the foreground and, if enabled,
/// switches the presentation mode on while the condition of that application is met. The active window is reported by a KWin script
/// loaded at runtime. Nothing is detected while no presenter device is connected.
class AutoPresentation : public QObject
{
  Q_OBJECT

public:
  AutoPresentation(Settings* settings, Spotlight* spotlight, QObject* parent = nullptr);
  ~AutoPresentation() override;

  void reportActiveWindow(const QString& windowClass, bool fullScreen);
  /// Window classes that were in the foreground since the start, most recent first.
  const QStringList& recentWindowClasses() const { return m_recent; }
  /// One of the configured applications is in the foreground.
  bool appInForeground() const;
  /// The visible windows, as reported by the KWin script: window class and geometry. And the
  /// classes of those that are fullscreen.
  void setWindows(const QList<std::pair<QString, QRect>>& windows, const QStringList& fullScreenClasses)
  { m_windows = windows; m_fullScreenClasses = fullScreenClasses; apply(); }
  /// Geometries of the visible windows of the configured applications.
  QList<QRect> appWindows() const;
  /// The presentation mode is on because it was switched on automatically.
  bool enabledByUs() const { return m_enabledByUs; }

signals:
  /// One of the configured applications came to the foreground.
  void matched(const QString& windowClass);
  void activeWindowChanged();
  /// A configured application meets its condition and the overlay shall be shown for that.
  void presentingChanged(bool presenting);
  /// A program stopped blocking the screen locking for its presentation.
  void presentationEnded();

private slots:
  void updateInhibitions();

private:
  bool detectionEnabled() const;
  bool conditionMet(const QString& windowClass, bool fullScreen) const;
  bool hasWindow(const QString& windowClass) const;
  void updateDetection();
  void watchSystem(bool watch);
  void watchScreen(const QScreen* screen);
  void loadScript();
  void reloadScript(int attempts);
  void unloadScript();
  void apply();
  void onMirrorEnabledChanged(bool enabled);

  Settings* const m_settings;
  Spotlight* const m_spotlight;
  QStringList m_recent;
  QList<std::pair<QString, QRect>> m_windows;
  QStringList m_fullScreenClasses; // classes with a fullscreen window, e.g. a slide show
  QString m_windowClass;
  bool m_fullScreen = false;
  QString m_appClass; // active window before the panel, a popup or one of our own got the focus
  bool m_appFullScreen = false;
  bool m_scriptLoaded = false;
  bool m_watching = false;
  bool m_presentationRunning = false;
  bool m_matching = false;
  bool m_presenting = false;
  bool m_enabledByUs = false; // only switch off what was switched on automatically
  bool m_applying = false;    // apply() is switching the mode, not the user
  bool m_dismissed = false;   // switched off by hand: stays off while the application matches
};
