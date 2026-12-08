// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <chrono>

#include <QObject>

class QTimer;
class Settings;
class Spotlight;

class PresentationTimer : public QObject
{
  Q_OBJECT

public:
  enum class State { Idle, Running, Completed };
  Q_ENUM(State)

  PresentationTimer(Settings* settings, Spotlight* spotlight,
                    QObject* parent = nullptr);

  State state() const { return m_state; }
  QString stateName() const;
  bool enabled() const { return m_enabled; }
  int durationSeconds() const { return m_durationSeconds; }
  int remainingSeconds() const { return m_remainingSeconds; }

public slots:
  void setEnabled(bool enabled);
  void start();
  void restart();
  void reset();
  void setDurationSeconds(int seconds);

signals:
  void enabledChanged(bool enabled);
  void stateChanged(PresentationTimer::State state);
  void durationSecondsChanged(int seconds);
  void remainingSecondsChanged(int seconds);

private slots:
  void updateRemaining();

private:
  using Clock = std::chrono::steady_clock;

  void beginCountdown();
  void setState(State state);
  void setRemainingSeconds(int seconds);

  Settings* const m_settings;
  Spotlight* const m_spotlight;
  QTimer* const m_updateTimer;
  Clock::time_point m_deadline;
  bool m_enabled = false;
  State m_state = State::Idle;
  int m_durationSeconds = 15 * 60;
  int m_remainingSeconds = m_durationSeconds;
};
