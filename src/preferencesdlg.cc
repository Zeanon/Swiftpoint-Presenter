// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "preferencesdlg.h"

#include "deviceswidget.h"
#include "nowheelwidgets.h"
#include "iconwidgets.h"
#include "settings.h"

#include <KActionCollection>
#include <KColorButton>
#include <KGlobalAccel>
#include <KLazyLocalizedString>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardGuiItem>
#include <KPageWidgetModel>
#include <KShortcutsEditor>

#include <utility>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QMenu>
#include <QSignalBlocker>
#include <QScreen>
#include <QTimer>
#include <QScrollBar>
#include <QScrollArea>
#include <QGuiApplication>
#include <QFormLayout>
#include <QRegularExpression>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QGridLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QQmlPropertyMap>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QStyle>

#include <algorithm>
#include <array>
#include <map>

// -------------------------------------------------------------------------------------------------
namespace {
  #define CURSOR_PATH ":/icons/cursors/"
  static const std::map<const QString, const QPair<const KLazyLocalizedString, const Qt::CursorShape>> cursorMap {
    { "", {kli18n("No Cursor"), Qt::BlankCursor}},
    { CURSOR_PATH "cursor-arrow.png", {kli18n("Arrow Cursor"), Qt::ArrowCursor}},
    { CURSOR_PATH "cursor-busy.png", {kli18n("Busy Cursor"), Qt::BusyCursor}},
    { CURSOR_PATH "cursor-cross.png", {kli18n("Cross Cursor"), Qt::CrossCursor}},
    { CURSOR_PATH "cursor-hand.png", {kli18n("Pointing Hand Cursor"), Qt::PointingHandCursor}},
    { CURSOR_PATH "cursor-openhand.png", {kli18n("Open Hand Cursor"), Qt::OpenHandCursor}},
    { CURSOR_PATH "cursor-uparrow.png", {kli18n("Up Arrow Cursor"), Qt::UpArrowCursor}},
    { CURSOR_PATH "cursor-whatsthis.png", {kli18n("What's This Cursor"), Qt::WhatsThisCursor}},
  };

  // KShortcutsEditor sorts by name and offers no way to turn that off, so put the
  // entries of its list back into the order of the action collection.
  void keepShortcutOrder(KShortcutsEditor* editor, const KActionCollection* actionCollection)
  {
    auto* tree = editor->findChild<QTreeWidget*>();
    if (!tree) { return; }
    tree->setSortingEnabled(false);

    QStringList order;
    for (const auto* action : actionCollection->actions()) {
      order << KLocalizedString::removeAcceleratorMarker(action->text());
    }

    const auto reorder = [&order](auto&& self, QTreeWidgetItem* parent) -> void {
      // Items taken out of the tree lose whether they were expanded.
      QList<QTreeWidgetItem*> expanded;
      for (int i = 0; i < parent->childCount(); ++i) {
        if (parent->child(i)->isExpanded()) { expanded << parent->child(i); }
      }
      auto items = parent->takeChildren();
      std::stable_sort(items.begin(), items.end(),
        [&order](const QTreeWidgetItem* left, const QTreeWidgetItem* right) {
          return order.indexOf(left->text(0)) < order.indexOf(right->text(0));
        });
      parent->addChildren(items);
      for (auto* item : items) {
        item->setExpanded(expanded.contains(item));
        self(self, item);
      }
    };
    reorder(reorder, tree->invisibleRootItem());
  }
} // end anonymous namespace

// -------------------------------------------------------------------------------------------------
PreferencesDialog::PreferencesDialog(Settings* settings, Spotlight* spotlight,
                                     KActionCollection* actionCollection,
                                     Mode dialogMode, QWidget* parent)
  : KConfigDialog(parent, QStringLiteral("preferences"), settings->configSkeleton())
  , m_settings(settings)
  , m_actionCollection(actionCollection)
  , m_presetComboStyle(std::make_unique<PresetComboCustomStyle>())
{
  setAttribute(Qt::WA_DeleteOnClose, false);
  setWindowTitle(QCoreApplication::applicationName() + " - " + i18n("Preferences"));
  setWindowIcon(QIcon(":/icons/swiftpoint-presenter-tray.svg"));
  setFaceType(KPageDialog::Tabbed);

  setDialogMode(dialogMode);

  const auto settingsWidget = createSettingsTabWidget(settings);
  settingsWidget->setDisabled(settings->overlayDisabled());

  const auto spotlightPage = new QWidget(this);
  const auto spotlightLayout = new QVBoxLayout(spotlightPage);
  const auto overlayCheckBox = new QCheckBox(i18n("Enable"), spotlightPage);
  overlayCheckBox->setChecked(!settings->overlayDisabled());
  const auto notifyButton = new QToolButton(spotlightPage);
  notifyButton->setAutoRaise(true);
  notifyButton->setIconSize(QSize(24, 24));
  notifyButton->setToolTip(i18n("Show a notification when the overlay is switched on or off"));
  const auto updateNotifyIcon = [notifyButton](bool enabled) {
    notifyButton->setIcon(QIcon::fromTheme(enabled ? QStringLiteral("notification-active")
                                                   : QStringLiteral("notification-disabled")));
  };
  updateNotifyIcon(settings->overlayToggleNotification());
  connect(notifyButton, &QToolButton::clicked, settings, [settings]() {
    settings->setOverlayToggleNotification(!settings->overlayToggleNotification());
  });
  connect(settings, &Settings::overlayToggleNotificationChanged, notifyButton, updateNotifyIcon);
  const auto overlayRow = new QHBoxLayout();
  overlayRow->addWidget(overlayCheckBox);
  overlayRow->addStretch();
  overlayRow->addWidget(notifyButton);
  spotlightLayout->addLayout(overlayRow);
  spotlightLayout->addWidget(settingsWidget);

  addPage(spotlightPage, i18n("Overlay"), QStringLiteral("preferences-desktop-display"),
          QString(), false);
  const auto presentationPage = addPage(createPresentationPage(settings), i18n("Presentation"),
                                        QStringLiteral("view-presentation"), QString(), false);
  const auto highlighterPage = addPage(createHighlighterPage(settings), i18n("Highlighter"),
                                       QStringLiteral("draw-highlight"), QString(), false);
  const auto textNotePage = addPage(createTextNotePage(settings), i18n("Text Notes"),
                                    QStringLiteral("draw-text"), QString(), false);
  m_deviceswidget = new DevicesWidget(settings, spotlight, this);
  const auto devicesPage = addPage(m_deviceswidget, i18n("Devices"), QStringLiteral("input-mouse"),
                                   QString(), false);
  m_shortcutsEditor = new KShortcutsEditor(
    actionCollection, this, KShortcutsEditor::GlobalAction,
    KShortcutsEditor::LetterShortcutsDisallowed);
  keepShortcutOrder(m_shortcutsEditor, actionCollection);
  addPage(m_shortcutsEditor, i18n("Shortcuts"), QStringLiteral("configure-shortcuts"),
          QString(), false);

  if (auto* helpButton = buttonBox()->button(QDialogButtonBox::Help)) {
    helpButton->hide();
  }
  // Enter must not press OK, see eventFilter() and keyPressEvent().
  if (auto* okButton = buttonBox()->button(QDialogButtonBox::Ok)) {
    okButton->installEventFilter(this);
  }

  // The settings on these pages apply right away: only their own "Defaults" button is shown
  // there. A window without close button keeps the others: they are needed to get rid of it.
  const auto devicesDefaults = m_deviceswidget->defaultsButton();
  for (const auto button : {m_presentationDefaults, m_highlighterDefaults, m_textNoteDefaults,
                            devicesDefaults}) {
    buttonBox()->addButton(button, QDialogButtonBox::ResetRole);
    button->hide();
  }
  connect(this, &KPageDialog::currentPageChanged, this,
          [=, this](KPageWidgetItem* page) {
    const bool immediate = page == presentationPage || page == devicesPage
                           || page == highlighterPage || page == textNotePage;
    m_presentationDefaults->setVisible(page == presentationPage);
    m_highlighterDefaults->setVisible(page == highlighterPage);
    m_textNoteDefaults->setVisible(page == textNotePage);
    devicesDefaults->setVisible(page == devicesPage);
    if (auto* button = buttonBox()->button(QDialogButtonBox::RestoreDefaults)) {
      // Look exactly like the button of the other pages.
      for (const auto own : {m_presentationDefaults, m_highlighterDefaults, m_textNoteDefaults,
                             devicesDefaults}) {
        own->setText(button->text());
        own->setIcon(button->icon());
      }
      button->setVisible(!immediate);
    }
    for (const auto role : {QDialogButtonBox::Ok, QDialogButtonBox::Apply, QDialogButtonBox::Cancel}) {
      if (auto* button = buttonBox()->button(role)) {
        button->setVisible(!immediate || m_dialogMode == Mode::MinimizeOnlyDialog);
      }
    }
  });

  connect(overlayCheckBox, &QCheckBox::toggled, this, [settings](bool checked){
    settings->setOverlayDisabled(!checked);
  });

  connect(settings, &Settings::overlayDisabledChanged, this,
  [overlayCheckBox, settingsWidget](bool disabled){
    overlayCheckBox->setChecked(!disabled);
    settingsWidget->setDisabled(disabled);
  });

  const auto modified = [this]() { settingsModified(); };
  connect(settings, &Settings::showSpotShadeChanged, this, modified);
  connect(settings, &Settings::spotSizeChanged, this, modified);
  connect(settings, &Settings::showCenterDotChanged, this, modified);
  connect(settings, &Settings::dotSizeChanged, this, modified);
  connect(settings, &Settings::dotColorChanged, this, modified);
  connect(settings, &Settings::dotOpacityChanged, this, modified);
  connect(settings, &Settings::dotModeChanged, this, modified);
  connect(settings, &Settings::dotTrailEnabledChanged, this, modified);
  connect(settings, &Settings::dotMotionBlurChanged, this, modified);
  connect(settings, &Settings::shadeColorChanged, this, modified);
  connect(settings, &Settings::shadeOpacityChanged, this, modified);
  connect(settings, &Settings::cursorChanged, this, modified);
  connect(settings, &Settings::spotShapeChanged, this, modified);
  connect(settings, &Settings::spotRotationChanged, this, modified);
  connect(settings, &Settings::showBorderChanged, this, modified);
  connect(settings, &Settings::borderColorChanged, this, modified);
  connect(settings, &Settings::borderSizeChanged, this, modified);
  connect(settings, &Settings::borderOpacityChanged, this, modified);
  connect(settings, &Settings::zoomEnabledChanged, this, modified);
  connect(settings, &Settings::zoomFactorChanged, this, modified);
  connect(settings, &Settings::zoomModeChanged, this, modified);
  connect(settings, &Settings::multiScreenOverlayEnabledChanged, this, modified);
  for (const auto& shape : Settings::spotShapes()) {
    if (auto* shapeSettings = settings->shapeSettings(shape.name())) {
      connect(shapeSettings, &QQmlPropertyMap::valueChanged, this, modified);
    }
  }
  connect(m_shortcutsEditor, &KShortcutsEditor::keyChange,
          this, &PreferencesDialog::updateButtons);

  m_appliedSpotlightSettings = settings->spotlightSettings();
  updateButtons();
}

QWidget* PreferencesDialog::createSettingsTabWidget(Settings* settings)
{
  const auto widget = new QWidget(this);
  const auto mainHBox = new QHBoxLayout;
  const auto spotScreenVBoxLeft = new QVBoxLayout();
  spotScreenVBoxLeft->addWidget(createShapeGroupBox(settings));
  spotScreenVBoxLeft->addWidget(createZoomGroupBox(settings));
  spotScreenVBoxLeft->addWidget(createCursorGroupBox(settings));
  spotScreenVBoxLeft->addWidget(createMultiScreenWidget(settings));
  const auto spotScreenVBoxRight = new QVBoxLayout();
  spotScreenVBoxRight->addWidget(createSpotGroupBox(settings));
  spotScreenVBoxRight->addWidget(createDotGroupBox(settings));
  spotScreenVBoxRight->addWidget(createBorderGroupBox(settings));
  mainHBox->addLayout(spotScreenVBoxLeft);
  mainHBox->addLayout(spotScreenVBoxRight);

  const auto presetSelector = createPresetSelector(settings);

  const auto testBtn = new QPushButton(i18n("&Show test..."), widget);
  connect(testBtn, &QPushButton::clicked, this, &PreferencesDialog::testButtonClicked);

  const auto hbox = new QHBoxLayout;
  hbox->addWidget(testBtn);
  hbox->addStretch(1);

  const auto mainVBox = new QVBoxLayout(widget);
  mainVBox->addLayout(mainHBox);
  mainVBox->addWidget(presetSelector);
  mainVBox->addLayout(hbox);

  return widget;
}

// -------------------------------------------------------------------------------------------------
QWidget* PreferencesDialog::createHighlighterPage(Settings* settings)
{
  const auto page = new QWidget(this);
  const auto layout = new QFormLayout(page);

  const auto color = new KColorButton(settings->highlighterColor(), page);
  const auto width = new NoWheelSpinBox(page);
  width->setRange(2, 60);
  width->setSuffix(i18n(" px"));
  width->setValue(settings->highlighterWidth());
  const auto opacity = new NoWheelSpinBox(page);
  opacity->setRange(10, 100);
  opacity->setSingleStep(5);
  opacity->setSuffix(i18n(" %"));
  opacity->setValue(qRound(settings->highlighterOpacity() * 100));

  layout->addRow(i18n("Color"), color);
  layout->addRow(i18n("Line width"), width);
  layout->addRow(i18n("Opacity"), opacity);
  const auto hint = new QLabel(i18n("Switch the highlighter on and off with its global shortcut "
                                    "(page Shortcuts). Drag with the left button to draw, with "
                                    "the right button to erase. With the ProPoint hold the middle "
                                    "button to draw and the back button to erase.\n\nDrawings stay when the "
                                    "highlighter is switched off, until you erase them or use the "
                                    "shortcut Remove All Drawings and Notes."), page);
  hint->setWordWrap(true);
  layout->addRow(hint);

  connect(color, &KColorButton::changed, settings, &Settings::setHighlighterColor);
  connect(width, &QSpinBox::valueChanged, settings, &Settings::setHighlighterWidth);
  connect(opacity, &QSpinBox::valueChanged, settings,
          [settings](int percent) { settings->setHighlighterOpacity(percent / 100.0); });
  m_highlighterDefaults = new QPushButton(page);
  KStandardGuiItem::assign(m_highlighterDefaults, KStandardGuiItem::Defaults);
  connect(m_highlighterDefaults, &QPushButton::clicked, settings, &Settings::setHighlighterDefaults);

  const auto update = [=, defaults = m_highlighterDefaults]() {
    // Showing the settings must not write them back.
    const QSignalBlocker blockers[] = {QSignalBlocker(color), QSignalBlocker(width),
                                       QSignalBlocker(opacity)};
    color->setColor(settings->highlighterColor());
    width->setValue(settings->highlighterWidth());
    opacity->setValue(qRound(settings->highlighterOpacity() * 100));
    defaults->setEnabled(!settings->highlighterIsDefault());
  };
  update();
  connect(settings, &Settings::highlighterChanged, page, update);
  return page;
}

namespace {
// A color button with the opacity of the color right of it.
QHBoxLayout* colorRow(KColorButton* button, QSpinBox* opacity)
{
  const auto row = new QHBoxLayout;
  row->addWidget(button);
  row->addWidget(opacity);
  row->addStretch();
  return row;
}

QColor withoutAlpha(QColor color)
{
  color.setAlpha(255);
  return color;
}
}

// -------------------------------------------------------------------------------------------------
QWidget* PreferencesDialog::createTextNotePage(Settings* settings)
{
  const auto page = new QWidget(this);
  const auto layout = new QFormLayout(page);
  layout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint); // all color buttons alike

  const auto color = new KColorButton(settings->highlighterTextColor(), page);
  const auto opacity = new NoWheelSpinBox(page);
  opacity->setRange(10, 100);
  opacity->setSingleStep(5);
  opacity->setSuffix(i18n(" %"));
  const auto background = new KColorButton(withoutAlpha(settings->highlighterTextBackground()), page);
  const auto backgroundOpacity = new NoWheelSpinBox(page);
  backgroundOpacity->setRange(0, 100);
  backgroundOpacity->setSingleStep(5);
  backgroundOpacity->setSuffix(i18n(" %"));
  const auto border = new KColorButton(withoutAlpha(settings->highlighterTextBorder()), page);
  const auto borderOpacity = new NoWheelSpinBox(page);
  borderOpacity->setRange(0, 100);
  borderOpacity->setSingleStep(5);
  borderOpacity->setSuffix(i18n(" %"));
  const auto borderWidth = new NoWheelSpinBox(page);
  borderWidth->setRange(0, 20);
  borderWidth->setSuffix(i18n(" px"));
  borderWidth->setSpecialValueText(i18n("(automatic)")); // 0: follows the text size
  const auto size = new NoWheelSpinBox(page);
  size->setRange(10, 120);
  size->setSuffix(i18n(" px"));

  layout->addRow(i18n("Text color"), color);
  layout->addRow(i18n("Background color"), colorRow(background, backgroundOpacity));
  layout->addRow(i18n("Border color"), colorRow(border, borderOpacity));
  layout->addRow(i18n("Border width"), borderWidth);
  layout->addRow(i18n("Opacity"), opacity);
  layout->addRow(i18n("Text size"), size);
  const auto hint = new QLabel(i18n("The global shortcut Add Text Note (page Shortcuts) opens a "
                                    "note next to the pointer. Type it and click to place it; Esc "
                                    "drops it. To remove a placed note, erase it with the "
                                    "highlighter or use the shortcut Remove All Drawings and "
                                    "Notes.\n\nBackground and border are drawn as a box with round "
                                    "corners; at 0 % they are left out."), page);
  hint->setWordWrap(true);
  layout->addRow(hint);

  // Background and border keep their opacity in the alpha channel of the color.
  m_textNoteDefaults = new QPushButton(page);
  KStandardGuiItem::assign(m_textNoteDefaults, KStandardGuiItem::Defaults);
  connect(m_textNoteDefaults, &QPushButton::clicked, settings, &Settings::setTextNoteDefaults);

  const auto update = [=, defaults = m_textNoteDefaults]() {
    // Showing the settings must not write them back: a color button would otherwise store
    // its color with the opacity that is still shown.
    const QSignalBlocker blockers[] = {
      QSignalBlocker(color), QSignalBlocker(opacity), QSignalBlocker(background),
      QSignalBlocker(backgroundOpacity), QSignalBlocker(border), QSignalBlocker(borderOpacity),
      QSignalBlocker(borderWidth), QSignalBlocker(size)};
    defaults->setEnabled(!settings->textNoteIsDefault());
    const auto percent = [](const QColor& c) { return qRound(c.alphaF() * 100); };
    color->setColor(settings->highlighterTextColor());
    opacity->setValue(qRound(settings->highlighterTextOpacity() * 100));
    background->setColor(withoutAlpha(settings->highlighterTextBackground()));
    backgroundOpacity->setValue(percent(settings->highlighterTextBackground()));
    border->setColor(withoutAlpha(settings->highlighterTextBorder()));
    borderOpacity->setValue(percent(settings->highlighterTextBorder()));
    borderWidth->setValue(settings->highlighterTextBorderWidth());
    size->setValue(settings->highlighterTextSize());
  };
  update();

  const auto withOpacity = [](QColor c, int percent) {
    c.setAlpha(qRound(percent * 2.55));
    return c;
  };
  connect(color, &KColorButton::changed, settings, &Settings::setHighlighterTextColor);
  connect(opacity, &QSpinBox::valueChanged, settings,
          [settings](int percent) { settings->setHighlighterTextOpacity(percent / 100.0); });
  connect(background, &KColorButton::changed, settings,
          [settings, backgroundOpacity, withOpacity](const QColor& c) {
    settings->setHighlighterTextBackground(withOpacity(c, backgroundOpacity->value()));
  });
  connect(backgroundOpacity, &QSpinBox::valueChanged, settings,
          [settings, background, withOpacity](int percent) {
    settings->setHighlighterTextBackground(withOpacity(background->color(), percent));
  });
  connect(border, &KColorButton::changed, settings,
          [settings, borderOpacity, withOpacity](const QColor& c) {
    settings->setHighlighterTextBorder(withOpacity(c, borderOpacity->value()));
  });
  connect(borderOpacity, &QSpinBox::valueChanged, settings,
          [settings, border, withOpacity](int percent) {
    settings->setHighlighterTextBorder(withOpacity(border->color(), percent));
  });
  connect(borderWidth, &QSpinBox::valueChanged, settings, &Settings::setHighlighterTextBorderWidth);
  connect(size, &QSpinBox::valueChanged, settings, &Settings::setHighlighterTextSize);
  connect(settings, &Settings::highlighterChanged, page, update);
  return page;
}

// -------------------------------------------------------------------------------------------------
QWidget* PreferencesDialog::createPresentationPage(Settings* settings)
{
  const auto page = new QWidget(this);
  const auto layout = new QVBoxLayout(page);

  const auto info = new QLabel(
    i18n("Presentation mode shows the pointer on the presentation screen at the same place as "
         "in the slide preview of your presenter view. Select the screen the audience sees, then "
         "draw a rectangle around the slide preview."), page);
  info->setWordWrap(true);
  layout->addWidget(info);

  const auto enableCb = new QCheckBox(i18n("Enable presentation mode"), page);
  enableCb->setChecked(settings->mirrorEnabled());
  layout->addWidget(enableCb);

  const auto form = new QFormLayout();
  const auto screenCombo = new NoWheelComboBox(page);
  form->addRow(i18n("Presentation screen"), screenCombo);
  const auto areaButton = new QPushButton(i18n("Select preview area…"), page);
  // The preview area in desktop coordinates: x, y, width and height.
  const auto areaRow = new QHBoxLayout();
  std::array<QSpinBox*, 4> areaBoxes{};
  const std::array<QString, 4> areaPrefixes{i18n("X: "), i18n("Y: "), i18n("W: "), i18n("H: ")};
  const std::array<const char*, 4> areaNames{"previewAreaX", "previewAreaY",
                                             "previewAreaWidth", "previewAreaHeight"};
  for (size_t i = 0; i < areaBoxes.size(); ++i) {
    const auto box = new NoWheelSpinBox(page);
    box->setObjectName(QLatin1String(areaNames[i]));
    box->setPrefix(areaPrefixes[i]);
    box->setRange(i < 2 ? -100000 : 0, 100000);
    box->setKeyboardTracking(false); // not with every digit that is typed
    box->setToolTip(i18n("Preview area in desktop coordinates. It is set as soon as width and "
                         "height are not zero."));
    // Wide enough for screen coordinates with a sign (also on a second screen to the left or
    // above), with some room around them, and the arrows.
    box->setFixedWidth(box->fontMetrics().horizontalAdvance(areaPrefixes[i]
                       + QStringLiteral("-00000")) + 48);
    areaRow->addWidget(box);
    areaBoxes[i] = box;
  }
  areaRow->addStretch(1);
  form->addRow(areaButton, areaRow);
  const auto resetButton = new QPushButton(i18n("Reset"), page);
  resetButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear")));
  resetButton->setToolTip(i18n("Remove the selected preview area."));
  resetButton->setEnabled(!settings->mirrorSourceRect().isEmpty());
  connect(resetButton, &QPushButton::clicked, this, [this, settings]() {
    settings->setMirrorSourceRect(QRect());
    if (m_detectionLabel) { m_detectionLabel->clear(); }
  });
  const auto frameRow = new QHBoxLayout();
  const auto frameButton = new QPushButton(page);
  m_frameButton = frameButton;
  frameButton->setObjectName(QStringLiteral("previewFrameButton"));
  frameButton->setToolTip(i18n("Draw a frame around the preview area on the screen."));
  frameButton->setCheckable(true);
  // The button names what a click does.
  const auto updateFrameButton = [frameButton](bool shown) {
    frameButton->setText(shown ? i18n("Hide frame") : i18n("Show frame"));
    frameButton->setIcon(QIcon::fromTheme(shown ? QStringLiteral("view-hidden")
                                                : QStringLiteral("view-visible")));
  };
  updateFrameButton(false);
  connect(frameButton, &QPushButton::toggled, frameButton, updateFrameButton);
  connect(frameButton, &QPushButton::toggled, this, &PreferencesDialog::previewFrameRequested);
  // Do not leave the frame behind when the preferences are closed.
  connect(this, &QDialog::finished, frameButton, [frameButton]() { frameButton->setChecked(false); });
  frameRow->addWidget(frameButton);
  frameRow->addWidget(resetButton);
  // The area is in desktop coordinates: after changing screens it may not be visible anymore.
  const auto outsideLabel = new QLabel(i18n("The preview area is outside of the connected screens. "
                                            "Select or detect it again."), page);
  outsideLabel->setObjectName(QStringLiteral("previewOutsideLabel"));
  outsideLabel->setWordWrap(true);
  form->addRow(QString(), outsideLabel);
  const auto updateOutside = [settings, outsideLabel]() {
    const auto area = settings->mirrorSourceRect();
    const auto screens = QGuiApplication::screens();
    outsideLabel->setVisible(!area.isEmpty() && std::none_of(screens.cbegin(), screens.cend(),
      [&area](const QScreen* screen) { return screen->geometry().intersects(area); }));
  };
  updateOutside();
  connect(settings, &Settings::mirrorSourceRectChanged, outsideLabel, updateOutside);
  connect(qApp, &QGuiApplication::screenAdded, outsideLabel, updateOutside);
  connect(qApp, &QGuiApplication::screenRemoved, outsideLabel, updateOutside);
  connect(this, &PreferencesDialog::screenLayoutChanged, outsideLabel, updateOutside);
  // Also covers screens that only moved.
  connect(frameButton, &QPushButton::toggled, outsideLabel, updateOutside);
  const auto detectButton = new QPushButton(i18n("Detect automatically"), page);
  detectButton->setToolTip(i18n("Start the slide show first: the slide on the presentation screen "
                                "is searched in the presenter view."));
  m_detectionLabel = new QLabel(page);
  frameRow->addWidget(m_detectionLabel, 1);
  form->addRow(detectButton, frameRow);
  // Both buttons are in the label column: with the same width their edges line up.
  const int buttonWidth = std::max(areaButton->sizeHint().width(), detectButton->sizeHint().width());
  areaButton->setMinimumWidth(buttonWidth);
  detectButton->setMinimumWidth(buttonWidth);
  connect(detectButton, &QPushButton::clicked, this, [this]() {
    m_detectionLabel->setText(i18n("Searching…"));
    emit detectPreviewAreaRequested();
  });
  connect(settings, &Settings::mirrorTargetScreenChanged, screenCombo, [screenCombo](const QString& name) {
    screenCombo->setCurrentIndex(screenCombo->findData(name));
  });
  layout->addLayout(form);

  const auto autoDetectCb = new QCheckBox(i18n("Detect the preview area automatically"), page);
  autoDetectCb->setChecked(settings->mirrorAutoDetectArea());
  autoDetectCb->setToolTip(i18n("When presentation mode is enabled, search the preview area and "
                                "the presentation screen. Once found, it is searched again after "
                                "the presentation has ended or the screens have changed. Switch "
                                "this off to keep the values set here."));
  const auto overlayCombo = new NoWheelComboBox(page);
  overlayCombo->addItem(i18n("Never"), QStringLiteral("off"));
  overlayCombo->addItem(i18n("While presentation mode is on"), QStringLiteral("mode"));
  overlayCombo->addItem(i18n("While a presentation is running"), QStringLiteral("running"));
  overlayCombo->setToolTip(i18n("The overlay is switched on, if it was off, and off again "
                                "afterwards. A running presentation is one of the applications "
                                "below with its condition, also without presentation mode, for "
                                "example with one or duplicated screens."));
  const auto updateOverlayCombo = [settings, overlayCombo]() {
    overlayCombo->setCurrentIndex(overlayCombo->findData(settings->mirrorOverlayTrigger()));
  };
  updateOverlayCombo();
  connect(overlayCombo, QOverload<int>::of(&QComboBox::activated), settings,
          [settings, overlayCombo](int index) {
    settings->setMirrorOverlayTrigger(overlayCombo->itemData(index).toString());
  });
  connect(settings, &Settings::mirrorEnablesOverlayChanged, overlayCombo, updateOverlayCombo);
  connect(settings, &Settings::mirrorAutoOverlayChanged, overlayCombo, updateOverlayCombo);
  const auto overlayRow = new QHBoxLayout;
  overlayRow->addWidget(new QLabel(i18n("Automatically enable the overlay"), page));
  overlayRow->addWidget(overlayCombo);
  overlayRow->addStretch();

  connect(autoDetectCb, &QCheckBox::toggled, settings, &Settings::setMirrorAutoDetectArea);
  connect(settings, &Settings::mirrorAutoDetectAreaChanged, autoDetectCb, &QCheckBox::setChecked);
  layout->addWidget(autoDetectCb);

  const auto keepInsideCb = new QCheckBox(i18n("Keep spot, highlighter and pointer inside the preview area"), page);
  keepInsideCb->setChecked(settings->mirrorKeepInside());
  keepInsideCb->setToolTip(i18n("The presenter cannot leave the preview area while presentation mode "
                                "is on. With the automatic mode below this applies only while one "
                                "of its applications is in the foreground. Not while the preferences "
                                "have the focus. Other mice and the touchpad are not limited."));
  connect(keepInsideCb, &QCheckBox::toggled, settings, &Settings::setMirrorKeepInside);
  layout->addWidget(keepInsideCb);
  layout->addLayout(overlayRow);

  const auto autoGroup = new QGroupBox(i18n("Enable automatically for these applications"), page);
  autoGroup->setCheckable(true);
  autoGroup->setChecked(settings->mirrorAutoEnabled());
  const auto autoLayout = new QVBoxLayout(autoGroup);

  // One row per application: name, condition and a button to remove it. Only this list
  // scrolls, the check box of the group and the button to add applications stay in place.
  const auto appsScroll = new QScrollArea(autoGroup);
  appsScroll->setFrameShape(QFrame::NoFrame);
  appsScroll->setWidgetResizable(true);
  appsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  appsScroll->setMinimumHeight(3 * QComboBox().sizeHint().height());
  // Takes the space that is left on the page, however long the list is.
  appsScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
  const auto appsWidget = new QWidget();
  const auto appsLayout = new QVBoxLayout(appsWidget);
  appsLayout->setContentsMargins(0, 0, 0, 0);
  const auto appsGrid = new QGridLayout();
  appsGrid->setColumnStretch(0, 1);
  appsLayout->addLayout(appsGrid);
  appsLayout->addStretch(1);
  appsScroll->setWidget(appsWidget);
  appsScroll->viewport()->setAutoFillBackground(false);
  appsWidget->setAutoFillBackground(false);
  autoLayout->addWidget(appsScroll, 1);
  const auto fillApps = [settings, appsScroll, appsWidget, appsGrid]() {
    const auto scrollBar = appsScroll->verticalScrollBar();
    const int position = scrollBar->value();
    const int previousCount = appsGrid->count() / 3;
    while (const auto item = appsGrid->takeAt(0)) {
      if (const auto widget = item->widget()) {
        widget->hide();
        widget->deleteLater(); // may be the sender of the signal that led here
      }
      delete item;
    }
    int row = 0;
    for (const auto& entry : settings->mirrorAutoApps()) {
      const auto name = auto_app::name(entry);
      const auto combo = new NoWheelComboBox(appsWidget);
      if (auto_app::canDetectPresentation(name)) {
        combo->addItem(i18n("Presentation running"), auto_app::presentation);
        combo->setItemData(0, i18n("The program blocks the screen locking for a presentation, as "
                                   "LibreOffice Impress does during a slide show."), Qt::ToolTipRole);
      }
      combo->addItem(i18n("Fullscreen"), auto_app::fullscreen);
      combo->addItem(i18n("In foreground"), auto_app::foreground);
      const bool builtIn = auto_app::builtIn.contains(name, Qt::CaseInsensitive);
      if (builtIn) { combo->addItem(i18n("Disabled"), auto_app::off); }
      combo->setCurrentIndex(combo->findData(auto_app::condition(entry)));
      connect(combo, &QComboBox::activated, settings, [settings, combo, name]() {
        settings->setMirrorAutoAppCondition(name, combo->currentData().toString());
      });
      // The built-in entries can only be disabled; an empty widget keeps the columns.
      QWidget* last = nullptr;
      if (builtIn) {
        last = new QWidget(appsWidget);
      }
      else {
        const auto removeButton = new QToolButton(appsWidget);
        removeButton->setAutoRaise(true);
        removeButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete-remove")));
        removeButton->setToolTip(i18n("Remove %1", name));
        connect(removeButton, &QToolButton::clicked, settings,
                [settings, name]() { settings->removeMirrorAutoApp(name); });
        last = removeButton;
      }
      appsGrid->addWidget(new QLabel(name, appsWidget), row, 0);
      appsGrid->addWidget(combo, row, 1);
      appsGrid->addWidget(last, row, 2);
      ++row;
    }
    // Keep the position, but show an application that was just added. Delayed: the size of
    // the list is only known after the layout was updated.
    const bool added = previousCount > 0 && row > previousCount;
    QTimer::singleShot(50, scrollBar, [scrollBar, position, added]() {
      scrollBar->setValue(added ? scrollBar->maximum() : position);
    });
  };
  fillApps();

  const auto addAppButton = new QPushButton(i18n("Add…"), autoGroup);
  const auto addAppMenu = new QMenu(addAppButton);
  addAppButton->setMenu(addAppMenu);
  autoLayout->addWidget(addAppButton, 0, Qt::AlignLeft);

  layout->addWidget(autoGroup, 1);

  // Added to the button box of the dialog, see the constructor.
  const auto defaultsButton = new QPushButton(page);
  m_presentationDefaults = defaultsButton;
  KStandardGuiItem::assign(defaultsButton, KStandardGuiItem::Defaults);
  defaultsButton->setObjectName(QStringLiteral("presentationDefaultsButton"));
  // Like on the other pages the button is only enabled if there is something to reset.
  const auto updateDefaultsButton = [settings, defaultsButton]() {
    defaultsButton->setEnabled(!settings->mirrorIsDefault());
  };
  updateDefaultsButton();
  for (const auto signal : {&Settings::mirrorEnabledChanged, &Settings::mirrorAutoEnabledChanged,
                            &Settings::mirrorKeepInsideChanged,
                            &Settings::mirrorAutoDetectAreaChanged,
                            &Settings::mirrorEnablesOverlayChanged,
                            &Settings::mirrorAutoOverlayChanged}) {
    connect(settings, signal, defaultsButton, updateDefaultsButton);
  }
  connect(settings, &Settings::mirrorSourceRectChanged, defaultsButton, updateDefaultsButton);
  connect(settings, &Settings::mirrorTargetScreenChanged, defaultsButton, updateDefaultsButton);
  connect(settings, &Settings::mirrorAutoAppsChanged, defaultsButton, updateDefaultsButton);
  defaultsButton->setToolTip(i18n("Reset all settings of the presentation mode."));
  connect(defaultsButton, &QPushButton::clicked, this, [this, settings, frameButton]() {
    const auto answer = KMessageBox::warningContinueCancel(this,
      i18n("Reset all settings of the presentation mode? This also removes the preview area."),
      i18n("Defaults"), KStandardGuiItem::reset());
    if (answer != KMessageBox::Continue) { return; }
    frameButton->setChecked(false);
    settings->setMirrorDefaults();
    m_detectionLabel->clear();
  });

  connect(autoGroup, &QGroupBox::toggled, settings, &Settings::setMirrorAutoEnabled);
  // The settings can be changed elsewhere too (system tray applet, automatic mode).
  connect(settings, &Settings::mirrorAutoEnabledChanged, autoGroup, &QGroupBox::setChecked);
  connect(settings, &Settings::mirrorKeepInsideChanged, keepInsideCb, &QCheckBox::setChecked);
  connect(settings, &Settings::mirrorAutoAppsChanged, autoGroup, fillApps);
  // An unchecked group disables its content, but the list of applications is also used by the
  // automatic overlay.
  const auto updateAppsEnabled = [settings, autoGroup]() {
    const bool enabled = autoGroup->isChecked() || settings->mirrorAutoOverlay();
    for (const auto child : autoGroup->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
      child->setEnabled(enabled);
    }
  };
  connect(autoGroup, &QGroupBox::toggled, autoGroup, updateAppsEnabled);
  connect(settings, &Settings::mirrorAutoOverlayChanged, autoGroup, updateAppsEnabled);
  updateAppsEnabled();
  connect(addAppMenu, &QMenu::aboutToShow, this, [this, settings, addAppMenu]() {
    addAppMenu->clear();
    connect(addAppMenu->addAction(i18n("Enter a name…")), &QAction::triggered, this,
            [this, settings]() {
      settings->addMirrorAutoApp(QInputDialog::getText(this, i18n("Add application"),
        i18n("Window class of the application. A part of the name is enough.")));
    });
    addAppMenu->addSeparator();
    const auto classes = m_recentWindowClasses ? m_recentWindowClasses() : QStringList();
    if (classes.isEmpty()) {
      addAppMenu->addAction(i18n("Switch to the application first, then open this menu again"))
        ->setEnabled(false);
    }
    for (const auto& windowClass : classes) {
      connect(addAppMenu->addAction(windowClass), &QAction::triggered, settings,
              [settings, windowClass]() { settings->addMirrorAutoApp(windowClass); });
    }
  });

  const auto fillScreens = [settings, screenCombo]() {
    const QSignalBlocker blocker(screenCombo);
    screenCombo->clear();
    screenCombo->addItem(i18n("None"), QString());
    for (const auto screen : QGuiApplication::screens()) {
      const auto size = screen->geometry().size();
      screenCombo->addItem(QStringLiteral("%1 (%2×%3)").arg(screen->name()).arg(size.width())
                             .arg(size.height()), screen->name());
    }
    screenCombo->setCurrentIndex(screenCombo->findData(settings->mirrorTargetScreen()));
  };
  const auto updateArea = [areaBoxes](const QRect& r) {
    const bool empty = r.isEmpty();
    const std::array<int, 4> values{r.x(), r.y(), r.width(), r.height()};
    for (size_t i = 0; i < areaBoxes.size(); ++i) {
      const QSignalBlocker blocker(areaBoxes[i]);
      // Only without an area width and height can be zero.
      if (i >= 2) { areaBoxes[i]->setMinimum(empty ? 0 : 1); }
      areaBoxes[i]->setValue(empty ? 0 : values[i]);
    }
  };
  const auto storeArea = [this, settings, areaBoxes]() {
    const QRect area(areaBoxes[0]->value(), areaBoxes[1]->value(),
                     areaBoxes[2]->value(), areaBoxes[3]->value());
    if (area.isEmpty()) { return; } // not complete yet
    settings->setMirrorSourceRect(area);
    if (m_detectionLabel) { m_detectionLabel->clear(); }
  };
  fillScreens();
  updateArea(settings->mirrorSourceRect());

  connect(qApp, &QGuiApplication::screenAdded, page, fillScreens);
  connect(qApp, &QGuiApplication::screenRemoved, page, fillScreens);
  connect(this, &PreferencesDialog::screenLayoutChanged, page, fillScreens);
  connect(enableCb, &QCheckBox::toggled, settings, &Settings::setMirrorEnabled);
  connect(settings, &Settings::mirrorEnabledChanged, enableCb, &QCheckBox::setChecked);
  connect(screenCombo, QOverload<int>::of(&QComboBox::activated), settings,
          [settings, screenCombo](int index) {
    settings->setMirrorTargetScreen(screenCombo->itemData(index).toString());
  });
  for (const auto box : areaBoxes) {
    connect(box, &QSpinBox::valueChanged, settings, storeArea);
  }
  connect(settings, &Settings::mirrorSourceRectChanged, areaBoxes[0], updateArea);
  connect(settings, &Settings::mirrorSourceRectChanged, resetButton,
          [resetButton](const QRect& r) { resetButton->setEnabled(!r.isEmpty()); });
  connect(areaButton, &QPushButton::clicked, this, &PreferencesDialog::selectPreviewAreaRequested);
  return page;
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::setPreviewFrameShown(bool shown)
{
  if (m_frameButton) { m_frameButton->setChecked(shown); }
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::showDetectionResult(bool found)
{
  if (m_detectionLabel) {
    m_detectionLabel->setText(found ? i18n("Preview found") : i18n("No slide preview found"));
  }
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::clearDetectionResult()
{
  if (m_detectionLabel) { m_detectionLabel->clear(); }
}

// -------------------------------------------------------------------------------------------------
QWidget* PreferencesDialog::createPresetSelector(Settings* settings)
{
  const auto widget = new QFrame(this);
  widget->setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
  const auto hbox = new QHBoxLayout(widget);
  hbox->addWidget(new QLabel(i18n("Presets"), widget));

  m_presetCombo = new NoWheelComboBox(widget);
  m_presetCombo->setModel(settings->presetModel());

  const auto normalComboStyle = m_presetCombo->style();
  m_presetCombo->setStyle(&*m_presetComboStyle); // style when no preset is selected
  m_presetCombo->setInsertPolicy(QComboBox::NoInsert);

  const auto deleteBtn = new IconButton(Font::Icon::trash_can_1, widget);
  deleteBtn->setToolTip(i18n("Delete currently selected preset."));
  deleteBtn->setEnabled(m_presetCombo->currentIndex() > 0);
  const auto saveBtn = new QToolButton(widget);
  saveBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-save")));
  saveBtn->setToolTip(i18n("Save the current overlay settings as a preset (asks for a name)."));

  const std::vector<QWidget*> widgets{m_presetCombo, saveBtn, deleteBtn};
  for (const auto w : widgets) {
    w->setSizePolicy(w->sizePolicy().horizontalPolicy(), QSizePolicy::Minimum);
    hbox->addWidget(w);
  }

  hbox->setStretch(1, 1); // stretch combobox

  connect(m_presetCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), widget,
  [deleteBtn, settings, normalComboStyle, this](int index)
  {
    deleteBtn->setEnabled(index > 0);
    m_presetCombo->setStyle(index == 0 ? &*m_presetComboStyle : normalComboStyle);

    if (index > 0 && !m_presetCombo->currentText().isEmpty()) {
      settings->loadPreset(m_presetCombo->currentText());
    }
  });

  // Ask for a name and store the current settings under it (overwrites an existing preset).
  connect(saveBtn, &QToolButton::clicked, this, [this, settings]()
  {
    bool ok = false;
    auto name = QInputDialog::getText(this, i18n("Save Preset"), i18n("Preset name:"),
                                      QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) { return; }

    // The config file would read it as a nested group.
    if (name.contains(QLatin1Char('/'))) {
      QMessageBox::warning(this, i18n("Save Preset"), i18n("A preset name must not contain \"/\"."));
      return;
    }

    if (settings->presetModel()->hasPreset(name)
        && QMessageBox::question(this, i18n("Save Preset"),
             i18n("A preset named \"%1\" already exists. Overwrite it?", name)) != QMessageBox::Yes)
    {
      return;
    }
    settings->savePreset(name);
  });

  connect(deleteBtn, &QPushButton::clicked, this, [this, settings]()
  {
    if (m_presetCombo->currentIndex() < 0) { return; }
    const auto name = m_presetCombo->currentText();
    // Otherwise the combo box moves on to a neighbor, which would load that preset.
    resetPresetCombo();
    settings->removePreset(name);
  });

  connect(settings, &Settings::presetLoaded, this,
  [normalComboStyle, deleteBtn, this](const QString& preset)
  {
    const auto idx = m_presetCombo->findText(preset);
    if (idx >= 0 && idx != m_presetCombo->currentIndex())
    {
      m_presetCombo->blockSignals(true);
      m_presetCombo->setCurrentIndex(idx);
      m_presetCombo->blockSignals(false);
      m_presetCombo->setStyle(idx == 0 ? &*m_presetComboStyle : normalComboStyle);
      deleteBtn->setEnabled(idx > 0);
    }
  });

  return widget;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createShapeGroupBox(Settings* settings)
{
  const auto shapeGroup = new QGroupBox(i18n("Shape"), this);

  const auto spotSizeSpinBox = new QSpinBox(this);
  spotSizeSpinBox->setMaximum(settings->spotSizeRange().max);
  spotSizeSpinBox->setMinimum(settings->spotSizeRange().min);
  spotSizeSpinBox->setValue(settings->spotSize());
  const auto spotsizeHBox = new QHBoxLayout;
  spotsizeHBox->addWidget(spotSizeSpinBox);
  spotsizeHBox->addWidget(new QLabel(QString("% ")+i18n("of screen height")));
  connect(spotSizeSpinBox, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
          settings, &Settings::setSpotSize);
  connect(settings, &Settings::spotSizeChanged, spotSizeSpinBox, &QSpinBox::setValue);
  connect(settings, &Settings::spotSizeChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto spotGrid = new QGridLayout(shapeGroup);
  spotGrid->addWidget(new QLabel(i18n("Size"), this), 0, 0);
  spotGrid->addLayout(spotsizeHBox, 0, 1);

  // Spotlight shape setting
  const auto shapeCombo = new NoWheelComboBox(this);
  for (const auto& shape : settings->spotShapes()) {
    shapeCombo->addItem(shape.displayName(), shape.qmlComponent());
  }
  connect(settings, &Settings::spotShapeChanged, shapeCombo,
  [shapeCombo, this](const QString& spotShape){
    const int idx = shapeCombo->findData(spotShape);
    if (idx != -1) {
      shapeCombo->setCurrentIndex(idx);
    }
    resetPresetCombo();
  });
  emit settings->spotShapeChanged(settings->spotShape());
  spotGrid->addWidget(new QLabel(i18n("Type"), this), 4, 0);
  spotGrid->addWidget(shapeCombo, 4, 1);

  // Spotlight rotation setting
  const auto shapeRotationSb = new QDoubleSpinBox(this);
  shapeRotationSb->setMaximum(settings->spotRotationRange().max);
  shapeRotationSb->setMinimum(settings->spotRotationRange().min);
  shapeRotationSb->setDecimals(1);
  shapeRotationSb->setSingleStep(1.0);
  shapeRotationSb->setValue(settings->spotRotation());
  connect(shapeRotationSb, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
          settings, &Settings::setSpotRotation);
  connect(settings, &Settings::spotRotationChanged, shapeRotationSb, &QDoubleSpinBox::setValue);
  connect(settings, &Settings::spotRotationChanged, this, &PreferencesDialog::resetPresetCombo);
  const auto shapeRotationLabel = new QLabel(i18n("Rotation"), this);
  spotGrid->addWidget(shapeRotationLabel, 5, 0);
  spotGrid->addWidget(shapeRotationSb, 5, 1);

  // Function for updating all spotlight shape related widgets
  auto updateShapeSettingsWidgets = [settings, shapeCombo, shapeRotationSb, shapeRotationLabel, spotGrid, this]()
  {
    if (shapeCombo->currentIndex() == -1) { return; }
    const QString shapeQml = shapeCombo->itemData(shapeCombo->currentIndex()).toString();
    const auto& shapes = settings->spotShapes();
    auto it = std::find_if(shapes.cbegin(), shapes.cend(), [&shapeQml](const Settings::SpotShape& s) {
      return shapeQml == s.qmlComponent();
    });

    constexpr int startRow = 100;
    constexpr int maxRows = 10;

    for (int row = startRow; row < startRow + maxRows; ++row) {
      if (const auto li = spotGrid->itemAtPosition(row, 0)) {
        if (const auto w = li->widget()) {
          w->hide();
          w->deleteLater();
        }
      }
      if (const auto li = spotGrid->itemAtPosition(row, 1)) {
        if (const auto w = li->widget()) {
          w->hide();
          w->deleteLater();
        }
      }
    }

    if (it != shapes.cend())
    {
      shapeRotationLabel->setVisible(it->allowRotation());
      shapeRotationSb->setVisible(it->allowRotation());
      const auto& shape = *it;
      int row = startRow;
      for (const auto& s : it->shapeSettings())
      {
        if (row >= startRow + maxRows) { break; }
        spotGrid->addWidget(new QLabel(s.displayName(), this),row, 0);
        if (s.defaultValue().metaType().id() == QMetaType::Int)
        {
          const auto spinbox = new QSpinBox(this);
          spinbox->setMaximum(s.maxValue().toInt());
          spinbox->setMinimum(s.minValue().toInt());
          spinbox->setValue(s.defaultValue().toInt());
          spotGrid->addWidget(spinbox, row, 1);

          const auto pm = settings->shapeSettings(shape.name());
          if (pm && pm->property(s.settingsKey().toLocal8Bit()).isValid())
          {
            spinbox->setValue(pm->property(s.settingsKey().toLocal8Bit()).toInt());
            connect(spinbox, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), pm,
            [s, pm](int newValue){
              pm->setProperty(s.settingsKey().toLocal8Bit(), newValue);
            });
            connect(pm, &QQmlPropertyMap::valueChanged, spinbox,
            [s, spinbox, this](const QString& key, const QVariant& value)
            {
              if (key != s.settingsKey() || !value.isValid()) { return; }
              spinbox->setValue(value.toInt());
              resetPresetCombo();
            });
          }
        }
        ++row;
      }
    }
  };

  connect(shapeCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
  [settings, shapeCombo, updateShapeSettingsWidgets](int index)
  {
    const QString shapeQml = shapeCombo->itemData(index).toString();
    settings->setSpotShape(shapeQml);
    updateShapeSettingsWidgets();
  });

  updateShapeSettingsWidgets();

  spotGrid->addWidget(new QWidget(this), 200, 0);
  spotGrid->setRowStretch(200, 200);

  spotGrid->setColumnStretch(1, 1);
  return shapeGroup;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createSpotGroupBox(Settings* settings)
{
  const auto spotGroup = new QGroupBox(i18n("Shade"), this);
  spotGroup->setCheckable(true);
  spotGroup->setChecked(settings->showSpotShade());
  connect(spotGroup, &QGroupBox::toggled, settings, &Settings::setShowSpotShade);
  connect(settings, &Settings::showSpotShadeChanged, spotGroup, &QGroupBox::setChecked);
  connect(settings, &Settings::showSpotShadeChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto spotGrid = new QGridLayout(spotGroup);

  // Shade color setting
  const auto shadeColor = new KColorButton(settings->shadeColor(), this);
  shadeColor->setAccessibleName(i18n("Shade Color"));
  connect(shadeColor, &KColorButton::changed, settings, &Settings::setShadeColor);
  connect(settings, &Settings::shadeColorChanged, shadeColor, &KColorButton::setColor);
  connect(settings, &Settings::shadeColorChanged, this, &PreferencesDialog::resetPresetCombo);
  spotGrid->addWidget(new QLabel(i18n("Color"), this), 1, 0);
  spotGrid->addWidget(shadeColor, 1, 1);

  // Spotlight shade opacity setting
  const auto shadeOpacitySb = new QDoubleSpinBox(this);
  shadeOpacitySb->setMaximum(settings->shadeOpacityRange().max);
  shadeOpacitySb->setMinimum(settings->shadeOpacityRange().min);
  shadeOpacitySb->setDecimals(2);
  shadeOpacitySb->setSingleStep(0.1);
  shadeOpacitySb->setValue(settings->shadeOpacity());
  connect(shadeOpacitySb, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
          settings, &Settings::setShadeOpacity);
  connect(settings, &Settings::shadeOpacityChanged, shadeOpacitySb, &QDoubleSpinBox::setValue);
  connect(settings, &Settings::shadeOpacityChanged, this, &PreferencesDialog::resetPresetCombo);
  spotGrid->addWidget(new QLabel(i18n("Opacity"), this), 2, 0);
  spotGrid->addWidget(shadeOpacitySb, 2, 1);

  spotGrid->addWidget(new QWidget(this), 100, 0);
  spotGrid->setRowStretch(100, 100);

  spotGrid->setColumnStretch(1, 1);
  return spotGroup;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createDotGroupBox(Settings* settings)
{
  const auto dotGroup = new QGroupBox(i18n("Laser dot"), this);
  dotGroup->setCheckable(true);
  dotGroup->setChecked(settings->showCenterDot());
  connect(dotGroup, &QGroupBox::toggled, settings, &Settings::setShowCenterDot);
  connect(settings, &Settings::showCenterDotChanged, dotGroup, &QGroupBox::setChecked);
  connect(settings, &Settings::showCenterDotChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto dotSizeSpinBox = new QSpinBox(this);
  dotSizeSpinBox->setMaximum(settings->dotSizeRange().max);
  dotSizeSpinBox->setMinimum(settings->dotSizeRange().min);
  dotSizeSpinBox->setValue(settings->dotSize());
  auto dotsizeHBox = new QHBoxLayout;
  dotsizeHBox->addWidget(dotSizeSpinBox);
  dotsizeHBox->addWidget(new QLabel(i18n("pixels")));
  connect(dotSizeSpinBox, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
          settings, &Settings::setDotSize);
  connect(settings, &Settings::dotSizeChanged, dotSizeSpinBox, &QSpinBox::setValue);
  connect(settings, &Settings::dotSizeChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto dotGrid = new QGridLayout(dotGroup);
  const auto dotModeCombo = new NoWheelComboBox(this);
  dotModeCombo->addItem(i18n("Solid"), QStringLiteral("solid"));
  dotModeCombo->addItem(i18n("Diffuse scintillating"), QStringLiteral("diffuse"));
  dotModeCombo->setCurrentIndex(dotModeCombo->findData(settings->dotMode()));
  connect(dotModeCombo, &QComboBox::currentIndexChanged, settings,
    [settings, dotModeCombo](int index) {
      settings->setDotMode(dotModeCombo->itemData(index).toString());
    });
  connect(settings, &Settings::dotModeChanged, dotModeCombo,
    [dotModeCombo](const QString& mode) {
      const auto index = dotModeCombo->findData(mode);
      if (index >= 0) { dotModeCombo->setCurrentIndex(index); }
    });
  connect(settings, &Settings::dotModeChanged, this, &PreferencesDialog::resetPresetCombo);
  dotGrid->addWidget(new QLabel(i18n("Appearance"), this), 0, 0);
  dotGrid->addWidget(dotModeCombo, 0, 1);

  const auto dotTrailCheckBox = new QCheckBox(i18n("Fading trail"), this);
  dotTrailCheckBox->setChecked(settings->dotTrailEnabled());
  connect(dotTrailCheckBox, &QCheckBox::toggled, settings, &Settings::setDotTrailEnabled);
  connect(settings, &Settings::dotTrailEnabledChanged, dotTrailCheckBox, &QCheckBox::setChecked);
  connect(settings, &Settings::dotTrailEnabledChanged, this, &PreferencesDialog::resetPresetCombo);
  dotGrid->addWidget(dotTrailCheckBox, 1, 0, 1, 2);

  const auto dotBlurCheckBox = new QCheckBox(i18n("Motion blur"), this);
  dotBlurCheckBox->setToolTip(i18n("Joins the dot's positions with a streak when it moves fast, "
                                   "against the copies the eye sees."));
  dotBlurCheckBox->setChecked(settings->dotMotionBlur());
  connect(dotBlurCheckBox, &QCheckBox::toggled, settings, &Settings::setDotMotionBlur);
  connect(settings, &Settings::dotMotionBlurChanged, dotBlurCheckBox, &QCheckBox::setChecked);
  connect(settings, &Settings::dotMotionBlurChanged, this, &PreferencesDialog::resetPresetCombo);
  dotGrid->addWidget(dotBlurCheckBox, 2, 0, 1, 2);

  dotGrid->addWidget(new QLabel(i18n("Size"), this), 3, 0);
  dotGrid->addLayout(dotsizeHBox, 3, 1);

  const auto dotColor = new KColorButton(settings->dotColor(), this);
  dotColor->setAccessibleName(i18n("Laser dot color"));
  connect(dotColor, &KColorButton::changed, settings, &Settings::setDotColor);
  connect(settings, &Settings::dotColorChanged, dotColor, &KColorButton::setColor);
  connect(settings, &Settings::dotColorChanged, this, &PreferencesDialog::resetPresetCombo);
  dotGrid->addWidget(new QLabel(i18n("Color"), this), 4, 0);
  dotGrid->addWidget(dotColor, 4, 1);


  // Spotlight dot opacity setting
  const auto dotOpacitySb = new QDoubleSpinBox(this);
  dotOpacitySb->setMaximum(settings->dotOpacityRange().max);
  dotOpacitySb->setMinimum(settings->dotOpacityRange().min);
  dotOpacitySb->setDecimals(2);
  dotOpacitySb->setSingleStep(0.1);
  dotOpacitySb->setValue(settings->dotOpacity());
  connect(dotOpacitySb, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
          settings, &Settings::setDotOpacity);
  connect(settings, &Settings::dotOpacityChanged, dotOpacitySb, &QDoubleSpinBox::setValue);
  connect(settings, &Settings::dotOpacityChanged, this, &PreferencesDialog::resetPresetCombo);
  dotGrid->addWidget(new QLabel(i18n("Opacity"), this), 5, 0);
  dotGrid->addWidget(dotOpacitySb, 5, 1);

  dotGrid->addWidget(new QWidget(this), 101, 0);
  dotGrid->setRowStretch(100, 100);

  dotGrid->setColumnStretch(1, 1);
  return dotGroup;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createBorderGroupBox(Settings* settings)
{
  const auto borderGroup = new QGroupBox(i18n("Border"), this);
  borderGroup->setCheckable(true);
  borderGroup->setChecked(settings->showBorder());
  connect(borderGroup, &QGroupBox::toggled, settings, &Settings::setShowBorder);
  connect(settings, &Settings::showBorderChanged, borderGroup, &QGroupBox::setChecked);
  connect(settings, &Settings::showBorderChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto borderSizeSpinBox = new QSpinBox(this);
  borderSizeSpinBox->setMaximum(settings->borderSizeRange().max);
  borderSizeSpinBox->setMinimum(settings->borderSizeRange().min);
  borderSizeSpinBox->setValue(settings->borderSize());
  auto bordersizeHBox = new QHBoxLayout;
  bordersizeHBox->addWidget(borderSizeSpinBox);
  bordersizeHBox->addWidget(new QLabel(i18n("% of spot size")));
  connect(borderSizeSpinBox, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
          settings, &Settings::setBorderSize);
  connect(settings, &Settings::borderSizeChanged, borderSizeSpinBox, &QSpinBox::setValue);
  connect(settings, &Settings::borderSizeChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto borderGrid = new QGridLayout(borderGroup);
  borderGrid->addWidget(new QLabel(i18n("Size"), this), 0, 0);
  borderGrid->addLayout(bordersizeHBox, 0, 1);

  const auto borderColor = new KColorButton(settings->borderColor(), this);
  borderColor->setAccessibleName(i18n("Border Color"));
  connect(borderColor, &KColorButton::changed, settings, &Settings::setBorderColor);
  connect(settings, &Settings::borderColorChanged, borderColor, &KColorButton::setColor);
  connect(settings, &Settings::borderColorChanged, this, &PreferencesDialog::resetPresetCombo);
  borderGrid->addWidget(new QLabel(i18n("Color"), this), 1, 0);
  borderGrid->addWidget(borderColor, 1, 1);

  // Spotlight border opacity setting
  const auto borderOpacitySb = new QDoubleSpinBox(this);
  borderOpacitySb->setMaximum(settings->borderOpacityRange().max);
  borderOpacitySb->setMinimum(settings->borderOpacityRange().min);
  borderOpacitySb->setDecimals(2);
  borderOpacitySb->setSingleStep(0.1);
  borderOpacitySb->setValue(settings->borderOpacity());
  connect(borderOpacitySb, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
          settings, &Settings::setBorderOpacity);
  connect(settings, &Settings::borderOpacityChanged, borderOpacitySb, &QDoubleSpinBox::setValue);
  connect(settings, &Settings::borderOpacityChanged, this, &PreferencesDialog::resetPresetCombo);
  borderGrid->addWidget(new QLabel(i18n("Opacity"), this), 2, 0);
  borderGrid->addWidget(borderOpacitySb, 2, 1);

  borderGrid->addWidget(new QWidget(this), 100, 0);
  borderGrid->setRowStretch(100, 100);

  borderGrid->setColumnStretch(1, 1);
  return borderGroup;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createZoomGroupBox(Settings* settings)
{
  const auto zoomGroup = new QGroupBox(i18n("Zoom"), this);
  zoomGroup->setCheckable(true);
  zoomGroup->setChecked(settings->zoomEnabled());
  connect(zoomGroup, &QGroupBox::toggled, settings, &Settings::setZoomEnabled);
  connect(settings, &Settings::zoomEnabledChanged, zoomGroup, &QGroupBox::setChecked);
  connect(settings, &Settings::zoomEnabledChanged, this, &PreferencesDialog::resetPresetCombo);

  const auto zoomGrid = new QGridLayout(zoomGroup);

  // zoom level setting
  const auto zoomLevelSb = new QDoubleSpinBox(this);
  zoomLevelSb->setMaximum(settings->zoomFactorRange().max);
  zoomLevelSb->setMinimum(settings->zoomFactorRange().min);
  zoomLevelSb->setDecimals(2);
  zoomLevelSb->setSingleStep(0.1);
  zoomLevelSb->setValue(settings->zoomFactor());
  connect(zoomLevelSb, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
          settings, &Settings::setZoomFactor);
  connect(settings, &Settings::zoomFactorChanged, zoomLevelSb, &QDoubleSpinBox::setValue);
  connect(settings, &Settings::zoomFactorChanged, this, &PreferencesDialog::resetPresetCombo);
  zoomGrid->addWidget(new QLabel(i18n("Level"), this), 0, 0);
  zoomGrid->addWidget(zoomLevelSb, 0, 1);

  const auto zoomModeCombo = new NoWheelComboBox(this);
  zoomModeCombo->addItem(i18n("Smooth (images)"), QStringLiteral("smooth"));
  zoomModeCombo->addItem(i18n("Text and UI"), QStringLiteral("text"));
  zoomModeCombo->addItem(i18n("Pixel-perfect"), QStringLiteral("pixel"));
  zoomModeCombo->setCurrentIndex(zoomModeCombo->findData(settings->zoomMode()));
  zoomModeCombo->setToolTip(
    i18n("Choose edge reconstruction for text, smooth filtering for images, "
         "or nearest-neighbor scaling for pixel inspection."));
  connect(zoomModeCombo, &QComboBox::currentIndexChanged, settings,
    [settings, zoomModeCombo](int index) {
      settings->setZoomMode(zoomModeCombo->itemData(index).toString());
    });
  connect(settings, &Settings::zoomModeChanged, zoomModeCombo,
    [zoomModeCombo](const QString& mode) {
      const auto index = zoomModeCombo->findData(mode);
      if (index >= 0) { zoomModeCombo->setCurrentIndex(index); }
    });
  connect(settings, &Settings::zoomModeChanged, this, &PreferencesDialog::resetPresetCombo);
  zoomGrid->addWidget(new QLabel(i18n("Content Type"), this), 1, 0);
  zoomGrid->addWidget(zoomModeCombo, 1, 1);
  zoomGrid->setColumnStretch(1, 1);
  return zoomGroup;
}

// -------------------------------------------------------------------------------------------------
QGroupBox* PreferencesDialog::createCursorGroupBox(Settings* settings)
{
  const auto cursorGroup = new QGroupBox(i18n("Cursor"), this);
  cursorGroup->setCheckable(false);
  const auto grid = new QGridLayout(cursorGroup);

  const auto cursorCb = new NoWheelComboBox(this);
  for (const auto& item : cursorMap) {
    cursorCb->addItem(
      QIcon(item.first), item.second.first.toString(), static_cast<int>(item.second.second));
  }
  connect(settings, &Settings::cursorChanged, cursorCb, [cursorCb, this](int cursor){
    const int idx = cursorCb->findData(cursor);
    cursorCb->setCurrentIndex((idx == -1) ? Qt::BlankCursor : idx);
    resetPresetCombo();
  });
  emit settings->cursorChanged(settings->cursor()); // set initial value
  connect(cursorCb, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
  [settings, cursorCb](int index) {
    settings->setCursor(static_cast<Qt::CursorShape>(cursorCb->itemData(index).toInt()));
  });

  grid->addWidget(new QLabel(i18n("Cursor"), this), 0, 0);
  grid->addWidget(cursorCb, 0, 1);
  grid->setColumnStretch(1, 1);
  return cursorGroup;
}

// -------------------------------------------------------------------------------------------------
QWidget* PreferencesDialog::createMultiScreenWidget(Settings* settings)
{
  const auto cb = new QCheckBox(i18n("Multi-screen overlay"), this);
  cb->setChecked(settings->multiScreenOverlayEnabled());
  connect(cb, &QCheckBox::toggled, settings, &Settings::setMultiScreenOverlayEnabled);
  connect(settings, &Settings::multiScreenOverlayEnabledChanged, cb, &QCheckBox::setChecked);
  connect(settings, &Settings::multiScreenOverlayEnabledChanged, this, &PreferencesDialog::resetPresetCombo);
  return cb;
}

void PreferencesDialog::setMode(Mode dialogMode)
{
  if (m_dialogMode == dialogMode) {
    return;
  }

  setDialogMode(dialogMode);
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::setDialogMode(Mode dialogMode)
{
  m_dialogMode = dialogMode;

  if (dialogMode == Mode::ClosableDialog)
  {
    setWindowFlags(Qt::Dialog);
  }
  else if (dialogMode == Mode::MinimizeOnlyDialog)
  {
    setWindowFlags(Qt::Window);
    setWindowFlags(windowFlags() & ~Qt::WindowMaximizeButtonHint);
    setWindowFlags(windowFlags() & ~Qt::WindowCloseButtonHint);
  }
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::settingsModified()
{
  if (isVisible()) {
    updateButtons();
  } else {
    m_appliedSpotlightSettings = m_settings->spotlightSettings();
  }
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::restoreAppliedSettings()
{
  m_shortcutsEditor->undo();
  m_settings->setSpotlightSettings(m_appliedSpotlightSettings);
  resetPresetCombo();
  updateButtons();
}

// -------------------------------------------------------------------------------------------------
bool PreferencesDialog::shortcutsAreDefault() const
{
  for (const auto* action : m_actionCollection->actions()) {
    if (KGlobalAccel::self()->shortcut(action)
        != KGlobalAccel::self()->defaultShortcut(action)) {
      return false;
    }
  }
  return true;
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::updateSettings()
{
  KConfigDialog::updateSettings();
  m_shortcutsEditor->save();
  m_appliedSpotlightSettings = m_settings->spotlightSettings();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::updateWidgets()
{
  KConfigDialog::updateWidgets();
  restoreAppliedSettings();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::updateWidgetsDefault()
{
  KConfigDialog::updateWidgetsDefault();
  m_settings->setDefaults();
  m_shortcutsEditor->allDefault();
  resetPresetCombo();
}

// -------------------------------------------------------------------------------------------------
bool PreferencesDialog::hasChanged()
{
  return KConfigDialog::hasChanged()
         || m_settings->spotlightSettings() != m_appliedSpotlightSettings
         || m_shortcutsEditor->isModified();
}

// -------------------------------------------------------------------------------------------------
bool PreferencesDialog::isDefault()
{
  return KConfigDialog::isDefault()
         && m_settings->spotlightSettings() == Settings::defaultSpotlightSettings()
         && shortcutsAreDefault();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::accept()
{
  if (m_dialogMode == Mode::MinimizeOnlyDialog) {
    updateSettings();
    updateButtons();
    minimize();
    return;
  }
  KConfigDialog::accept();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::reject()
{
  restoreAppliedSettings();
  if (m_dialogMode == Mode::MinimizeOnlyDialog) {
    minimize();
    return;
  }
  KConfigDialog::reject();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::resetPresetCombo()
{
  if (m_presetCombo) { m_presetCombo->setCurrentIndex(0); }
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::setDialogActive(bool active)
{
  if (active == m_active) {
    return;
  }

  m_active = active;
  emit dialogActiveChanged(active);
}

// -------------------------------------------------------------------------------------------------
bool PreferencesDialog::event(QEvent* e)
{
  if (e->type() == QEvent::WindowActivate) {
    m_minimized = false; // e.g. restored from the task bar
    setDialogActive(true);
  }
  else if (e->type() == QEvent::WindowDeactivate) {
    setDialogActive(false);
  }
  return KConfigDialog::event(e);
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::minimize()
{
  m_minimized = true;
  showMinimized();
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::unminimize()
{
  if (!std::exchange(m_minimized, false)) { return; }
  hide();
  setWindowState(windowState() & ~Qt::WindowMinimized);
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::closeEvent(QCloseEvent* e)
{
  if (m_dialogMode == Mode::MinimizeOnlyDialog) {
    emit exitApplicationRequested();
    return;
  }
  restoreAppliedSettings();
  KConfigDialog::closeEvent(e);
}

// -------------------------------------------------------------------------------------------------
void PreferencesDialog::keyPressEvent(QKeyEvent* e)
{
  // Esc must not close the dialog; without a tray icon it minimizes it.
  if (e->key() == Qt::Key_Escape)
  {
    if (m_dialogMode == Mode::MinimizeOnlyDialog) { minimize(); }
    return;
  }
  // Enter must not press the default button (OK) and close the dialog.
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { return; }
  KConfigDialog::keyPressEvent(e);
}

// -------------------------------------------------------------------------------------------------
bool PreferencesDialog::eventFilter(QObject* watched, QEvent* event)
{
  // A focused button handles Enter itself: ignore it on OK (the space bar still works).
  if (event->type() == QEvent::KeyPress && watched == buttonBox()->button(QDialogButtonBox::Ok))
  {
    const auto key = static_cast<QKeyEvent*>(event)->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter) { return true; }
  }
  return KConfigDialog::eventFilter(watched, event);
}

// -------------------------------------------------------------------------------------------------
void PresetComboCustomStyle::drawControl(QStyle::ControlElement element, const QStyleOption* option,
                                         QPainter* painter, const QWidget* widget) const
{
  if (element == QStyle::CE_ComboBoxLabel)
  {
    auto fnt = painter->font();
    fnt.setItalic(true);
    painter->setFont(fnt);

    if (option->type == QStyleOption::SO_ComboBox)
    {
      auto custom = *static_cast<const QStyleOptionComboBox*>(option);
      custom.palette.setColor(QPalette::ButtonText,
                              option->palette.color(QPalette::Disabled, QPalette::ButtonText));
      QProxyStyle::drawControl(element, &custom, painter, widget);
      return;
    }
  }
  QProxyStyle::drawControl(element, option, painter, widget);
}
