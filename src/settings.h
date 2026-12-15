// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
# pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include <QAbstractListModel>
#include <QColor>
#include <QRect>
#include <QStringList>
#include <QVariant>

struct DeviceId;
class KCoreConfigSkeleton;
class PresetModel;
class PresenterConfig;
class QQmlPropertyMap;

// -------------------------------------------------------------------------------------------------
/// Buttons of the supported device (Swiftpoint ProPoint).
enum class DeviceButton { Front, Middle, Back };

// What a short press of a button sends while the pointer is over the slide preview.
namespace preview_key {
  constexpr char next[] = "next";          // Page Down
  constexpr char previous[] = "previous";  // Page Up
  constexpr char right[] = "right";        // the arrow keys
  constexpr char left[] = "left";
  constexpr char up[] = "up";
  constexpr char down[] = "down";
  constexpr char unchanged[] = "unchanged";
  constexpr char none[] = "none";          // nothing at all
  constexpr char highlighter[] = "highlighter"; // no key: switches the highlighter on and off
  constexpr char overlay[] = "overlay";          // no key: shows and hides the overlay
  constexpr char note[] = "note";                // no key: a new text note
  constexpr char clear[] = "clear";              // no key: removes all drawings and notes
}

// -------------------------------------------------------------------------------------------------
/// Entries of the automatic presentation mode, stored as "<window class>=<condition>".
namespace auto_app {
  inline const auto presentation = QStringLiteral("presentation"); ///< a presentation is running
  inline const auto fullscreen = QStringLiteral("fullscreen");     ///< the window is fullscreen
  inline const auto foreground = QStringLiteral("foreground");     ///< the window is active
  inline const auto off = QStringLiteral("off");                   ///< entry is switched off

  /// The entries that come with the application: they can be switched off, but not removed.
  inline const auto libreOffice = QStringLiteral("LibreOffice Impress");
  inline const auto openOffice = QStringLiteral("OpenOffice Impress");
  inline const auto softMaker = QStringLiteral("SoftMaker Presentations");
  inline const auto onlyOffice = QStringLiteral("ONLYOFFICE");
  inline const auto okular = QStringLiteral("Okular");
  inline const auto pdfpc = QStringLiteral("pdfpc");
  inline const QStringList builtIn{libreOffice, openOffice, softMaker, onlyOffice, okular, pdfpc};

  inline bool isCondition(const QString& text)
  {
    return text == presentation || text == fullscreen || text == foreground || text == off;
  }
  /// Position of the separator in front of the condition, -1 if the entry has none.
  inline int separator(const QString& entry)
  {
    const int pos = entry.lastIndexOf(QLatin1Char('='));
    return (pos >= 0 && isCondition(entry.mid(pos + 1))) ? pos : -1;
  }
  inline QString name(const QString& entry)
  {
    const int pos = separator(entry);
    return pos < 0 ? entry : entry.left(pos);
  }
  inline QString condition(const QString& entry)
  {
    const int pos = separator(entry);
    return pos < 0 ? presentation : entry.mid(pos + 1);
  }
  /// SoftMaker Presentations does not block the screen locking during a slide show, so there is
  /// no "presentation running" for it; its slide show is fullscreen.
  inline bool canDetectPresentation(const QString& name)
  {
    return name.compare(softMaker, Qt::CaseInsensitive) != 0;
  }
  /// Condition of a new entry, and instead of one that cannot be detected.
  inline QString defaultCondition(const QString& name)
  {
    return canDetectPresentation(name) ? presentation : fullscreen;
  }
  /// Whether a window with this class belongs to the application of the entry \a name. The built-in
  /// entries know their window classes, other entries stand for classes containing their name.
  inline bool matches(const QString& name, const QString& windowClass)
  {
    const auto is = [&name](const QString& entry) { return name.compare(entry, Qt::CaseInsensitive) == 0; };
    const auto contains = [&windowClass](const QString& part) {
      return windowClass.contains(part, Qt::CaseInsensitive);
    };
    if (is(libreOffice)) {
      // Some windows and older versions only report "soffice", whatever the document.
      return contains(QStringLiteral("libreoffice-impress")) || contains(QStringLiteral("soffice"));
    }
    if (is(openOffice)) {
      // All of OpenOffice, except for the windows that name another of its programs.
      static const QStringList others{QStringLiteral("writer"), QStringLiteral("calc"), QStringLiteral("draw"),
        QStringLiteral("math"), QStringLiteral("base"), QStringLiteral("startcenter")};
      return contains(QStringLiteral("openoffice"))
        && std::none_of(others.cbegin(), others.cend(), contains);
    }
    if (is(softMaker)) { // a very short window class, which must match as a whole
      return windowClass.compare(QStringLiteral("pr"), Qt::CaseInsensitive) == 0
        || contains(QStringLiteral("presentations"));
    }
    if (is(onlyOffice)) { // one program for all documents
      return contains(onlyOffice) || contains(QStringLiteral("DesktopEditors"));
    }
    return contains(name);
  }
}

class QTimer;

class Settings : public QObject
{
  Q_OBJECT
  Q_PROPERTY(bool showSpotShade READ showSpotShade WRITE setShowSpotShade NOTIFY showSpotShadeChanged)
  Q_PROPERTY(int spotSize READ spotSize WRITE setSpotSize NOTIFY spotSizeChanged)
  Q_PROPERTY(bool showCenterDot READ showCenterDot WRITE setShowCenterDot NOTIFY showCenterDotChanged)
  Q_PROPERTY(int dotSize READ dotSize WRITE setDotSize NOTIFY dotSizeChanged)
  Q_PROPERTY(QColor dotColor READ dotColor WRITE setDotColor NOTIFY dotColorChanged)
  Q_PROPERTY(double dotOpacity READ dotOpacity WRITE setDotOpacity NOTIFY dotOpacityChanged)
  Q_PROPERTY(QString dotMode READ dotMode WRITE setDotMode NOTIFY dotModeChanged)
  Q_PROPERTY(bool dotTrailEnabled READ dotTrailEnabled WRITE setDotTrailEnabled NOTIFY dotTrailEnabledChanged)
  Q_PROPERTY(bool dotMotionBlur READ dotMotionBlur WRITE setDotMotionBlur NOTIFY dotMotionBlurChanged)
  Q_PROPERTY(QColor shadeColor READ shadeColor WRITE setShadeColor NOTIFY shadeColorChanged)
  Q_PROPERTY(double shadeOpacity READ shadeOpacity WRITE setShadeOpacity NOTIFY shadeOpacityChanged)
  Q_PROPERTY(Qt::CursorShape cursor READ cursor WRITE setCursor NOTIFY cursorChanged)
  Q_PROPERTY(QString spotShape READ spotShape WRITE setSpotShape NOTIFY spotShapeChanged)
  Q_PROPERTY(double spotRotation READ spotRotation WRITE setSpotRotation NOTIFY spotRotationChanged)
  Q_PROPERTY(QObject* shapes READ shapeSettingsRootObject CONSTANT)
  Q_PROPERTY(bool spotRotationAllowed READ spotRotationAllowed NOTIFY spotRotationAllowedChanged)
  Q_PROPERTY(bool showBorder READ showBorder WRITE setShowBorder NOTIFY showBorderChanged)
  Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)
  Q_PROPERTY(int borderSize READ borderSize WRITE setBorderSize NOTIFY borderSizeChanged)
  Q_PROPERTY(double borderOpacity READ borderOpacity WRITE setBorderOpacity NOTIFY borderOpacityChanged)
  Q_PROPERTY(bool zoomEnabled READ zoomEnabled WRITE setZoomEnabled NOTIFY zoomEnabledChanged)
  Q_PROPERTY(double zoomFactor READ zoomFactor WRITE setZoomFactor NOTIFY zoomFactorChanged)
  Q_PROPERTY(QString zoomMode READ zoomMode WRITE setZoomMode NOTIFY zoomModeChanged)
  Q_PROPERTY(QColor highlighterColor READ highlighterColor NOTIFY highlighterChanged)
  Q_PROPERTY(int highlighterWidth READ highlighterWidth NOTIFY highlighterChanged)
  Q_PROPERTY(double highlighterOpacity READ highlighterOpacity NOTIFY highlighterChanged)
  Q_PROPERTY(int highlighterTextSize READ highlighterTextSize NOTIFY highlighterChanged)
  Q_PROPERTY(QColor highlighterTextColor READ highlighterTextColor NOTIFY highlighterChanged)
  Q_PROPERTY(double highlighterTextOpacity READ highlighterTextOpacity NOTIFY highlighterChanged)
  Q_PROPERTY(QColor highlighterTextBackground READ highlighterTextBackground NOTIFY highlighterChanged)
  Q_PROPERTY(QColor highlighterTextBorder READ highlighterTextBorder NOTIFY highlighterChanged)
  Q_PROPERTY(int highlighterTextBorderWidth READ highlighterTextBorderWidth NOTIFY highlighterChanged)
  Q_PROPERTY(bool mirrorEnabled READ mirrorEnabled WRITE setMirrorEnabled NOTIFY mirrorEnabledChanged)
  Q_PROPERTY(QRect mirrorSourceRect READ mirrorSourceRect NOTIFY mirrorSourceRectChanged)
  Q_PROPERTY(QString mirrorTargetScreen READ mirrorTargetScreen NOTIFY mirrorTargetScreenChanged)
  Q_PROPERTY(bool multiScreenOverlayEnabled READ multiScreenOverlayEnabled
                  WRITE setMultiScreenOverlayEnabled NOTIFY multiScreenOverlayEnabledChanged)
public:
  explicit Settings(QObject* parent = nullptr);
  explicit Settings(const QString& configFile, QObject* parent = nullptr);
  ~Settings() override;

  void setDefaults();

  bool showSpotShade() const { return m_showSpotShade; }
  void setShowSpotShade(bool show);
  int spotSize() const { return m_spotSize; }
  void setSpotSize(int size);
  bool showCenterDot() const { return m_showCenterDot; }
  void setShowCenterDot(bool show);
  int dotSize() const { return m_dotSize; }
  void setDotSize(int size);
  QColor dotColor() const { return m_dotColor; }
  void setDotColor(const QColor& color);
  double dotOpacity() const { return m_dotOpacity; }
  void setDotOpacity(double opacity);
  QString dotMode() const { return m_dotMode; }
  void setDotMode(const QString& mode);
  bool dotTrailEnabled() const { return m_dotTrailEnabled; }
  void setDotTrailEnabled(bool enabled);
  bool dotMotionBlur() const { return m_dotMotionBlur; }
  void setDotMotionBlur(bool enabled);
  QColor shadeColor() const { return m_shadeColor; }
  void setShadeColor(const QColor& color);
  double shadeOpacity() const { return m_shadeOpacity; }
  void setShadeOpacity(double opacity);
  Qt::CursorShape cursor() const { return m_cursor; }
  void setCursor(Qt::CursorShape cursor);
  QString spotShape() const { return m_spotShape; }
  void setSpotShape(const QString& spotShapeQmlComponent);
  double spotRotation() const { return m_spotRotation; }
  void setSpotRotation(double rotation);
  bool spotRotationAllowed() const;
  bool showBorder() const { return m_showBorder; }
  void setShowBorder(bool show);
  void setBorderColor(const QColor& color);
  QColor borderColor() const { return m_borderColor; }
  void setBorderSize(int size);
  int borderSize() const { return m_borderSize; }
  void setBorderOpacity(double opacity);
  double borderOpacity() const { return m_borderOpacity; }
  bool zoomEnabled() const { return m_zoomEnabled; }
  void setZoomEnabled(bool enabled);
  double zoomFactor() const { return m_zoomFactor; }
  void setZoomFactor(double factor);
  QString zoomMode() const { return m_zoomMode; }
  void setZoomMode(const QString& mode);
  bool multiScreenOverlayEnabled() const { return m_multiScreenOverlayEnabled; }
  void setMultiScreenOverlayEnabled(bool enabled);
  bool overlayDisabled() const { return m_overlayDisabled; }
  /// Stored settings are restored on the next start. Not stored: switched automatically.
  void setOverlayDisabled(bool disabled, bool store = true);
  /// The overlay was switched off by hand while the presentation mode wanted it.
  bool overlayDismissed() const;
  void setOverlayDismissed(bool dismissed);
  /// Presentation mode: the spot over the preview area (global coordinates, e.g. the slide in
  /// the presenter view) is shown at the matching position on the target screen.
  QColor highlighterColor() const;
  void setHighlighterColor(const QColor& color);
  int highlighterWidth() const;
  void setHighlighterWidth(int width);
  /// Wider or narrower by steps, within the limits (scroll wheel while the highlighter is on).
  Q_INVOKABLE void changeHighlighterWidth(int steps);
  double highlighterOpacity() const;
  void setHighlighterOpacity(double opacity);
  int highlighterTextSize() const;
  void setHighlighterTextSize(int size);
  QColor highlighterTextColor() const;
  void setHighlighterTextColor(const QColor& color);
  double highlighterTextOpacity() const;
  void setHighlighterTextOpacity(double opacity);
  QColor highlighterTextBackground() const;
  void setHighlighterTextBackground(const QColor& color);
  QColor highlighterTextBorder() const;
  void setHighlighterTextBorder(const QColor& color);
  int highlighterTextBorderWidth() const; ///< 0: follows the text size
  void setHighlighterTextBorderWidth(int width);
  void setHighlighterDefaults();
  bool highlighterIsDefault() const;
  void setTextNoteDefaults();
  bool textNoteIsDefault() const;

  bool mirrorEnabled() const { return m_mirrorEnabled; }
  void setMirrorEnabled(bool enabled);
  QRect mirrorSourceRect() const { return m_mirrorSourceRect; }
  void setMirrorSourceRect(const QRect& rect);
  QString mirrorTargetScreen() const { return m_mirrorTargetScreen; }
  void setMirrorTargetScreen(const QString& screenName);
  /// Switch the presentation mode on automatically while one of these applications (matched
  /// against the window class) is in the foreground.
  bool mirrorAutoEnabled() const { return m_mirrorAutoEnabled; }
  void setMirrorAutoEnabled(bool enabled);
  bool mirrorKeepInside() const { return m_mirrorKeepInside; }
  void setMirrorKeepInside(bool keepInside);
  bool mirrorAutoDetectArea() const { return m_mirrorAutoDetectArea; }
  void setMirrorAutoDetectArea(bool detect);
  /// The short presses set for the slide preview also work while a presentation runs, wherever
  /// the pointer is.
  bool previewKeysWhilePresenting() const { return m_previewKeysWhilePresenting; }
  void setPreviewKeysWhilePresenting(bool enable);
  /// The same for the scroll wheel keys.
  bool wheelWhilePresenting() const { return m_wheelWhilePresenting; }
  void setWheelWhilePresenting(bool enable);
  // Switch the overlay on when presentation mode is switched on
  bool mirrorEnablesOverlay() const { return m_mirrorEnablesOverlay; }
  void setMirrorEnablesOverlay(bool enable);
  // Switch the overlay on while one of the applications below runs a presentation
  bool mirrorAutoOverlay() const { return m_mirrorAutoOverlay; }
  void setMirrorAutoOverlay(bool enable);
  // The two options above as one choice: "off", "mode" (presentation mode) or "running"
  QString mirrorOverlayTrigger() const;
  void setMirrorOverlayTrigger(const QString& trigger);
  /// Entries with a condition each, see auto_app.
  QStringList mirrorAutoApps() const { return m_mirrorAutoApps; }
  void setMirrorAutoApps(const QStringList& apps);
  /// Names that are empty or listed already are ignored.
  void addMirrorAutoApp(const QString& name);
  void removeMirrorAutoApp(const QString& name);
  void setMirrorAutoAppCondition(const QString& name, const QString& condition);
  /// One overlay window per screen is needed (multi-screen overlay or presentation mode).
  bool overlayOnAllScreens() const { return m_multiScreenOverlayEnabled || m_mirrorEnabled; }
  bool overlayToggleNotification() const { return m_overlayToggleNotification; }
  void setOverlayToggleNotification(bool enabled);
  bool deviceNotification() const { return m_deviceNotification; }
  void setDeviceNotification(bool enabled);
  /// Resets all settings of the presentation mode, including the preview area.
  void setMirrorDefaults();
  bool mirrorIsDefault() const;
  /// Resets the button presets, timeout and cursor speed of a device.
  void setDeviceDefaults(const DeviceId& dId);
  bool deviceIsDefault(const DeviceId& dId) const;

  template <typename T> struct SettingRange {
    const T min;
    const T max;
  };

  static const SettingRange<int>& spotSizeRange();
  static const SettingRange<int>& dotSizeRange();
  static const SettingRange<double>& dotOpacityRange();
  static const SettingRange<double>& shadeOpacityRange();
  static const SettingRange<double>& spotRotationRange();
  static const SettingRange<int>& borderSizeRange();
  static const SettingRange<double>& borderOpacityRange();
  static const SettingRange<double>& zoomFactorRange();
  static const SettingRange<int>& movePresetTimeoutRange();
  static const SettingRange<int>& cursorSpeedRange();

  class SpotShapeSetting {
  public:
    SpotShapeSetting(const QString& displayName, const QString& key, const QVariant& defaultValue,
                     const QVariant& minValue, const QVariant& maxValue, int decimals = 0)
      : m_displayName(displayName), m_settingsKey(key), m_minValue(minValue),
        m_maxValue(maxValue), m_defaultValue(defaultValue), m_decimals(decimals) {}
    const QString& displayName() const { return m_displayName; }
    const QString& settingsKey() const { return m_settingsKey; }
    const QVariant& minValue() const { return m_minValue; }
    const QVariant& maxValue() const { return m_maxValue; }
    const QVariant& defaultValue() const { return m_defaultValue; }
    int decimals() const { return m_decimals; }
  private:
    QString m_displayName;
    QString m_settingsSection;
    QString m_settingsKey;
    QVariant m_minValue = 0;
    QVariant m_maxValue = 100;
    QVariant m_defaultValue = m_minValue;
    int m_decimals = 0;
  };

  class SpotShape {
  public:
    QString qmlComponent() const { return m_qmlComponent; }
    QString name() const { return m_name; }
    QString displayName() const  { return m_displayName; }
    bool allowRotation() const { return m_allowRotation; }
    const QList<SpotShapeSetting>& shapeSettings() const { return m_shapeSettings; }
  private:
    SpotShape(const QString& qmlComponent, const QString& name,
              const QString& displayName, bool allowRotation, QList<SpotShapeSetting> shapeSettings= {})
      : m_qmlComponent(qmlComponent), m_name(name), m_displayName(displayName), m_allowRotation(allowRotation),
        m_shapeSettings(std::move(shapeSettings)){}
    QString m_qmlComponent;
    QString m_name;
    QString m_displayName;
    bool m_allowRotation = true;
    QList<SpotShapeSetting> m_shapeSettings;
    friend class Settings;
  };

  static const QList<SpotShape>& spotShapes();
  QQmlPropertyMap* shapeSettings(const QString& shapeName);

  using SpotlightSettings = QVariantMap;
  SpotlightSettings spotlightSettings() const;
  static SpotlightSettings defaultSpotlightSettings();
  void setSpotlightSettings(const SpotlightSettings& values);
  KCoreConfigSkeleton* configSkeleton() const;

  struct StringProperty
  {
    enum Type { Integer, Double, Bool, StringEnum, Color };
    static QString typeToString(Type type);
    // False for a text that is no number, color or switch. Names of an enum are not checked here,
    // the set function ignores unknown ones.
    bool accepts(const QString& value) const;

    Type type;
    QVariantList range;
    std::function<void(const QString&)> setFunction;
  };

  const std::vector<std::pair<QString, StringProperty>>& stringProperties() const;

  void savePreset(const QString& preset);
  void loadPreset(const QString& preset);
  void removePreset(const QString& preset);
  const std::vector<QString>& presets() const;
  PresetModel* presetModel();

  /// Preset assigned to a device button. The preset of the front button is also the device's
  /// default preset (loaded when the device moves, and again when the button is released).
  /// Empty string = no preset.
  void setDeviceButtonPreset(const DeviceId& dId, DeviceButton button, const QString& preset);
  QString deviceButtonPreset(const DeviceId& dId, DeviceButton button) const;
  QString deviceDefaultPreset(const DeviceId& dId) const { return deviceButtonPreset(dId, DeviceButton::Front); }
  /// Time without movement (ms) after which the spot gets inactive while the default preset
  /// of the device is active.
  /// Cursor speed in percent while the overlay is enabled (100 = unchanged).
  void setDeviceCursorSpeed(const DeviceId& dId, int percent);
  int deviceCursorSpeed(const DeviceId& dId) const;
  /// The overlay stays until a button of the device is pressed, instead of ending without
  /// movement after the timeout.
  void setDevicePreviewKey(const DeviceId& dId, DeviceButton button, const QString& key);
  QString devicePreviewKey(const DeviceId& dId, DeviceButton button) const;
  // What the scroll wheel sends in presentation mode (preview_key, default: unchanged)
  void setDeviceWheelKey(const DeviceId& dId, bool up, const QString& key);
  QString deviceWheelKey(const DeviceId& dId, bool up) const;
  void setDeviceKeepOverlay(const DeviceId& dId, bool keep);
  bool deviceKeepOverlay(const DeviceId& dId) const;
  void setDeviceSwallowEndingPress(const DeviceId& dId, bool swallow);
  bool deviceSwallowEndingPress(const DeviceId& dId) const;
  /// A short press of one of the three buttons switches the highlighter off.
  void setDeviceEndHighlighterOnPress(const DeviceId& dId, bool end);
  bool deviceEndHighlighterOnPress(const DeviceId& dId) const;
  void setDeviceMovePresetTimeout(const DeviceId& dId, int timeoutMs);
  int deviceMovePresetTimeout(const DeviceId& dId) const;

  void setPresentationTimerEnabled(bool enabled);
  bool presentationTimerEnabled() const;
  void setPresentationTimerDurationSeconds(int seconds);
  int presentationTimerDurationSeconds() const;

signals:
  void showSpotShadeChanged(bool show);
  void spotSizeChanged(int size);
  void dotSizeChanged(int size);
  void showCenterDotChanged(bool show);
  void dotColorChanged(const QColor& color);
  void dotOpacityChanged(double opacity);
  void dotModeChanged(const QString& mode);
  void dotTrailEnabledChanged(bool enabled);
  void dotMotionBlurChanged(bool enabled);
  void shadeColorChanged(const QColor& color);
  void shadeOpacityChanged(double opcacity);
  void cursorChanged(Qt::CursorShape cursor);
  void spotShapeChanged(const QString& spotShapeQmlComponent);
  void spotRotationChanged(double rotation);
  void spotRotationAllowedChanged(bool allowed);
  void showBorderChanged(bool show);
  void borderColorChanged(const QColor& color);
  void borderSizeChanged(int size);
  void borderOpacityChanged(double opacity);
  void zoomEnabledChanged(bool enabled);
  void zoomFactorChanged(double zoomFactor);
  void zoomModeChanged(const QString& mode);
  void multiScreenOverlayEnabledChanged(bool enabled);
  void overlayDisabledChanged(bool disabled);
  void highlighterChanged();
  /// The line width was changed in steps (scroll wheel): the highlighter shows the new width.
  void highlighterWidthStepped();
  void mirrorEnabledChanged(bool enabled);
  void mirrorSourceRectChanged(const QRect& rect);
  void mirrorTargetScreenChanged(const QString& screenName);
  void mirrorAutoEnabledChanged(bool enabled);
  void mirrorAutoAppsChanged(const QStringList& apps);
  void mirrorKeepInsideChanged(bool keepInside);
  void mirrorAutoDetectAreaChanged(bool detect);
  void mirrorEnablesOverlayChanged(bool enable);
  void previewKeysWhilePresentingChanged(bool enable);
  void wheelWhilePresentingChanged(bool enable);
  void mirrorAutoOverlayChanged(bool enable);
  void overlayToggleNotificationChanged(bool enabled);
  void deviceNotificationChanged(bool enabled);

  void presetLoaded(const QString& preset);

private:
  std::unique_ptr<PresenterConfig> m_config;
  QTimer* m_widthSaveTimer = nullptr; // saves the line width once the wheel rests

  PresetModel* m_presetModel = nullptr;
  std::map<QString, QQmlPropertyMap*> m_shapeSettings;
  QQmlPropertyMap* m_shapeSettingsRoot = nullptr;

  int m_spotSize = 30; ///< Spot size in percentage of available screen height, but at least 50 pixels.
  int m_dotSize = 5; ///< Center Dot Size (3-100 pixels)
  QColor m_dotColor;
  double m_dotOpacity = 0.8;
  QString m_dotMode = QStringLiteral("solid");
  bool m_dotTrailEnabled = false;
  bool m_dotMotionBlur = false;
  QColor m_shadeColor;
  double m_shadeOpacity = 0.3;
  Qt::CursorShape m_cursor = Qt::BlankCursor;
  QString m_spotShape;
  double m_spotRotation = 0.0;
  QColor m_borderColor;
  int m_borderSize = 3;
  double m_borderOpacity = 0.8;
  bool m_zoomEnabled = false;
  double m_zoomFactor = 2.0;
  QString m_zoomMode = QStringLiteral("smooth");
  bool m_showSpotShade = true;
  bool m_showCenterDot = false;
  bool m_spotRotationAllowed = false;
  bool m_showBorder = false;
  bool m_multiScreenOverlayEnabled = false;
  bool m_overlayDisabled = false;
  bool m_mirrorEnabled = false;
  QRect m_mirrorSourceRect;
  QString m_mirrorTargetScreen;
  bool m_mirrorAutoEnabled = false;
  bool m_mirrorKeepInside = true;
  bool m_mirrorAutoDetectArea = true;
  bool m_mirrorEnablesOverlay = false;
  bool m_previewKeysWhilePresenting = false;
  bool m_wheelWhilePresenting = false;
  bool m_mirrorAutoOverlay = false;
  QStringList m_mirrorAutoApps;
  bool m_overlayToggleNotification = true;
  bool m_deviceNotification = true;

  std::vector<std::pair<QString, StringProperty>> m_stringPropertyMap;

private:
  void init();
  QVariant readValue(const QString& path, const QVariant& defaultValue = {}) const;
  void writeValue(const QString& path, const QVariant& value);
  bool contains(const QString& path) const;
  void remove(const QString& path);
  QString configFileName() const;
  void save();
  void sync();
  void load(const QString& preset = QString());
  QObject* shapeSettingsRootObject();
  void shapeSettingsPopulateRoot();
  void shapeSettingsInitialize();
  void shapeSettingsSetDefaults();
  void shapeSettingsLoad(const QString& preset = QString());
  void shapeSettingsSavePreset(const QString& preset);
  void setSpotRotationAllowed(bool allowed);
  void initializeStringProperties();
};

// -------------------------------------------------------------------------------------------------
class PresetModel : public QAbstractListModel
{
  Q_OBJECT

public:
  PresetModel(QObject* parent = nullptr);
  PresetModel(std::vector<QString>&& presets, QObject* parent = nullptr);

  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

  const auto& presets() const { return m_presets; }
  bool hasPreset(const QString& preset) const;

private:
  friend class Settings;

  void addPreset(const QString& preset);
  void removePreset(const QString& preset);
  std::vector<QString> m_presets;
};
