// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QRect>

#include <utility>

/// The strokes and text notes of the highlighter, in global (desktop) coordinates.
class Highlighter : public QAbstractListModel
{
  Q_OBJECT
  /// A text note is being typed.
  Q_PROPERTY(bool noting READ noting NOTIFY notingChanged)
  Q_PROPERTY(QString draft MEMBER m_draft NOTIFY draftChanged)
  /// Last known pointer position: the note being typed follows it.
  Q_PROPERTY(QPointF pointer MEMBER m_pointer NOTIFY pointerChanged)

public:
  /// A text note has the role Text, its position as only point and its font size as width.
  enum Roles { PointsRole = Qt::UserRole + 1, ColorRole, WidthRole, TextRole, BackgroundRole, BorderRole, BorderWidthRole, SizeScaleRole };

  using QAbstractListModel::QAbstractListModel;

  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  /// Starts a stroke at the position. It is shown with its width times the scale.
  Q_INVOKABLE void begin(const QPointF& pos, const QColor& color, int width, double sizeScale = 1.0);
  /// Continues the stroke that was started.
  Q_INVOKABLE void extend(const QPointF& pos);
  Q_INVOKABLE void end() { m_drawing = false; }
  /// Removes all strokes that come closer to the position than the radius.
  Q_INVOKABLE void erase(const QPointF& pos, double radius);
  Q_INVOKABLE void clear();
  /// Screens were moved: shifts what is on one of the old areas along with it.
  void moveScreens(const QList<std::pair<QRect, QPoint>>& moves);
  /// A screen was removed: keeps what is on its area, and not on one of the others, until it is back.
  /// The identity names the monitor itself (empty if it cannot be told apart).
  /// A twin shares its identity with another monitor and only returns to the same connector.
  void setAside(const QString& screenName, const QString& identity, const QRect& area,
                const QList<QRect>& others, bool twin = false);
  /// Brings back what was set aside for the screen, at its new position. The same monitor is also
  /// found under another connector name.
  void restore(const QString& screenName, const QString& identity, const QPoint& topLeft);
  bool hasSetAside() const { return !m_setAside.isEmpty(); }

  bool noting() const { return m_noting; }
  void startNote(const QString& draft = {});
  /// Places the typed text with its top left corner at the position. Without text nothing is added.
  /// With a background or border color that is not transparent the text gets a box.
  Q_INVOKABLE void placeNote(const QPointF& pos, const QColor& color, int fontSize,
                             const QColor& background, const QColor& border, int borderWidth,
                             double sizeScale = 1.0);
  Q_INVOKABLE void cancelNote();

signals:
  void notingChanged(bool noting);
  void draftChanged();
  void pointerChanged();

private:
  struct Stroke { QList<QPointF> points; QColor color; int width; QString text = {}; QColor background = {}; QColor border = {}; int borderWidth = 0; double sizeScale = 1.0; };
  QList<Stroke> m_strokes;
  struct SetAside { QString screenName; QString identity; bool twin; QList<Stroke> strokes; };
  QList<SetAside> m_setAside; // of removed screens, relative to their top left
  bool m_drawing = false;
  bool m_noting = false;
  QString m_draft;
  QPointF m_pointer;
};
