// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <KConfigDialog>

#include <QProxyStyle>
#include <QToolButton>
#include <QVariantMap>

#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QPushButton;
class QGroupBox;
class KActionCollection;
class KShortcutsEditor;
class Settings;
class Spotlight;
class DevicesWidget;

// -------------------------------------------------------------------------------------------------
class PresetComboCustomStyle : public QProxyStyle
{
public:
  void drawControl(QStyle::ControlElement element, const QStyleOption* option,
                   QPainter* painter, const QWidget* widget = nullptr) const override;
};

// -------------------------------------------------------------------------------------------------
class PreferencesDialog : public KConfigDialog
{
  Q_OBJECT

public:
  enum class Mode : uint8_t{
    ClosableDialog,
    MinimizeOnlyDialog
  };

  explicit PreferencesDialog(Settings* settings, Spotlight* spotlight,
                             KActionCollection* actionCollection,
                             Mode = Mode::ClosableDialog, QWidget* parent = nullptr);
  virtual ~PreferencesDialog() override = default;

  bool dialogActive() const { return m_active; }
  Mode mode() const { return m_dialogMode; }
  void setMode(Mode dialogMode);

public slots:
  void accept() override;
  void reject() override;

signals:
  void dialogActiveChanged(bool active);
  void testButtonClicked();
  void selectPreviewAreaRequested();
  void previewFrameRequested(bool show);
  void detectPreviewAreaRequested();
  /// Screens were moved or resized; emitted by the application.
  void screenLayoutChanged();

public:
  /// Provider for the applications offered in the "Add application" menu.
  void showDetectionResult(bool found);
  void clearDetectionResult();
  void setPreviewFrameShown(bool shown);
  /// Wayland does not tell whether a window is minimized, so this is remembered here.
  void minimize();
  bool minimized() const { return m_minimized; }
  /// Before showing it: a minimized window only comes back as a new one.
  void unminimize();
  DevicesWidget* devicesWidget() const { return m_deviceswidget; }
  void setRecentWindowClasses(std::function<QStringList()> provider)
  { m_recentWindowClasses = std::move(provider); }

signals:
  void exitApplicationRequested();

protected slots:
  void updateSettings() override;
  void updateWidgets() override;
  void updateWidgetsDefault() override;

protected:
  bool event(QEvent* event) override;
  void closeEvent(QCloseEvent* e) override;
  bool eventFilter(QObject* watched, QEvent* event) override;
  void keyPressEvent(QKeyEvent* e) override;
  bool hasChanged() override;
  bool isDefault() override;

private:
  void setDialogActive(bool active);
  void setDialogMode(Mode dialogMode);
  void settingsModified();
  void restoreAppliedSettings();
  bool shortcutsAreDefault() const;
  void resetPresetCombo();

  QWidget* createPresentationPage(Settings* settings);
  QWidget* createHighlighterPage(Settings* settings);
  QWidget* createTextNotePage(Settings* settings);
  QWidget* createSettingsTabWidget(Settings* settings);
  QGroupBox* createShapeGroupBox(Settings* settings);
  QGroupBox* createSpotGroupBox(Settings* settings);
  QGroupBox* createDotGroupBox(Settings* settings);
  QGroupBox* createBorderGroupBox(Settings* settings);
  QGroupBox* createCursorGroupBox(Settings* settings);
  QWidget* createMultiScreenWidget(Settings* settings);
  QGroupBox* createZoomGroupBox(Settings* settings);
  QWidget* createPresetSelector(Settings* settings);

private:
  Settings* const m_settings;
  KActionCollection* const m_actionCollection;
  QVariantMap m_appliedSpotlightSettings;
  std::unique_ptr<PresetComboCustomStyle> m_presetComboStyle;
  QComboBox* m_presetCombo = nullptr;
  std::function<QStringList()> m_recentWindowClasses;
  QLabel* m_detectionLabel = nullptr;
  QPushButton* m_frameButton = nullptr;
  QPushButton* m_presentationDefaults = nullptr;
  QPushButton* m_highlighterDefaults = nullptr;
  QPushButton* m_textNoteDefaults = nullptr;
  DevicesWidget* m_deviceswidget = nullptr;
  KShortcutsEditor* m_shortcutsEditor = nullptr;
  bool m_active = false;
  bool m_minimized = false; // by minimize()
  Mode m_dialogMode = Mode::ClosableDialog;
};
