// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "highlighter.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLineF>

#include <algorithm>

namespace {
// Distance of the point to the line from a to b.
double distance(const QPointF& point, const QPointF& a, const QPointF& b)
{
  const auto line = b - a;
  const auto lengthSquared = QPointF::dotProduct(line, line);
  const auto t = lengthSquared > 0
    ? std::clamp(QPointF::dotProduct(point - a, line) / lengthSquared, 0.0, 1.0) : 0.0;
  return QLineF(point, a + t * line).length();
}
}

// -------------------------------------------------------------------------------------------------
int Highlighter::rowCount(const QModelIndex& parent) const
{
  return parent.isValid() ? 0 : m_strokes.size();
}

// -------------------------------------------------------------------------------------------------
QVariant Highlighter::data(const QModelIndex& index, int role) const
{
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) { return {}; }
  const auto& stroke = m_strokes[index.row()];
  switch (role) {
    case PointsRole: return QVariant::fromValue(stroke.points);
    case ColorRole: return stroke.color;
    case WidthRole: return stroke.width;
    case TextRole: return stroke.text;
    case BackgroundRole: return stroke.background;
    case BorderRole: return stroke.border;
    case BorderWidthRole: return stroke.borderWidth;
    case SizeScaleRole: return stroke.sizeScale;
    default: return {};
  }
}

// -------------------------------------------------------------------------------------------------
QHash<int, QByteArray> Highlighter::roleNames() const
{
  return {{PointsRole, "points"}, {ColorRole, "strokeColor"}, {WidthRole, "strokeWidth"}, {TextRole, "note"},
          {BackgroundRole, "boxColor"}, {BorderRole, "lineColor"}, {BorderWidthRole, "lineWidth"},
          {SizeScaleRole, "sizeScale"}};
}

// -------------------------------------------------------------------------------------------------
void Highlighter::begin(const QPointF& pos, const QColor& color, int width, double sizeScale)
{
  beginInsertRows({}, m_strokes.size(), m_strokes.size());
  // A line needs two points: a click leaves a dot.
  m_strokes.push_back({{pos, pos + QPointF(0.5, 0.0)}, color, width});
  m_strokes.last().sizeScale = sizeScale;
  endInsertRows();
  m_drawing = true;
}

// -------------------------------------------------------------------------------------------------
void Highlighter::extend(const QPointF& pos)
{
  if (!m_drawing || m_strokes.isEmpty()) { return; }
  auto& points = m_strokes.last().points;
  if (QLineF(points.last(), pos).length() < 1.0) { return; }
  points.push_back(pos);
  const auto last = index(m_strokes.size() - 1);
  emit dataChanged(last, last, {PointsRole});
}

// -------------------------------------------------------------------------------------------------
void Highlighter::erase(const QPointF& pos, double radius)
{
  for (int row = m_strokes.size() - 1; row >= 0; --row)
  {
    const auto& stroke = m_strokes[row];
    const double reach = radius + stroke.width * stroke.sizeScale / 2.0;
    bool hit = false;
    if (!stroke.text.isEmpty()) {
      auto font = QGuiApplication::font();
      font.setPixelSize(stroke.width);
      auto size = QFontMetricsF(font).size(0, stroke.text);
      if (stroke.background.alpha() > 0 || stroke.border.alpha() > 0) {
        // As in highlighter.qml.
        const int autoLine = std::max(2, qRound(stroke.width / 14.0));
        const int wider = stroke.border.alpha() == 0 ? 0
                          : std::max(0, stroke.borderWidth - autoLine);
        const double padding = 2 * (qRound(stroke.width * 0.4) + wider);
        size += QSizeF(padding, padding);
      }
      hit = QRectF(stroke.points.first(), size * stroke.sizeScale).adjusted(-radius, -radius, radius, radius).contains(pos);
    }
    for (int i = 1; i < stroke.points.size() && !hit; ++i) {
      hit = distance(pos, stroke.points[i - 1], stroke.points[i]) <= reach;
    }
    if (!hit) { continue; }
    if (row == m_strokes.size() - 1) { m_drawing = false; }
    beginRemoveRows({}, row, row);
    m_strokes.removeAt(row);
    endRemoveRows();
  }
}

// -------------------------------------------------------------------------------------------------
void Highlighter::clear()
{
  m_drawing = false;
  m_setAside.clear();
  if (m_strokes.isEmpty()) { return; }
  beginResetModel();
  m_strokes.clear();
  endResetModel();
}

// -------------------------------------------------------------------------------------------------
void Highlighter::moveScreens(const QList<std::pair<QRect, QPoint>>& moves)
{
  for (int row = 0; row < m_strokes.size(); ++row)
  {
    auto& points = m_strokes[row].points;
    // With duplicated screens several areas contain it: it stays while one of them does.
    QPoint offset;
    bool found = false;
    for (const auto& [area, moved] : moves) {
      if (!QRectF(area).contains(points.first())) { continue; }
      if (!found || moved.isNull()) { offset = moved; }
      found = true;
    }
    if (offset.isNull()) { continue; }
    for (auto& point : points) { point += offset; }
    emit dataChanged(index(row), index(row), {PointsRole});
  }
}

// -------------------------------------------------------------------------------------------------
void Highlighter::setAside(const QString& screenName, const QString& identity, const QRect& area,
                           const QList<QRect>& others, bool twin)
{
  SetAside aside{screenName, identity, twin, {}};
  for (int row = m_strokes.size() - 1; row >= 0; --row)
  {
    const auto pos = m_strokes[row].points.first();
    if (!QRectF(area).contains(pos)
        || std::any_of(others.cbegin(), others.cend(),
                       [&pos](const QRect& other) { return QRectF(other).contains(pos); })) {
      continue;
    }
    if (row == m_strokes.size() - 1) { m_drawing = false; }
    beginRemoveRows({}, row, row);
    auto stroke = m_strokes.takeAt(row);
    endRemoveRows();
    for (auto& point : stroke.points) { point -= area.topLeft(); }
    aside.strokes.prepend(stroke);
  }
  if (!aside.strokes.isEmpty()) { m_setAside.push_back(aside); }
}

// -------------------------------------------------------------------------------------------------
void Highlighter::restore(const QString& screenName, const QString& identity, const QPoint& topLeft)
{
  QList<Stroke> strokes;
  m_setAside.removeIf([&](const SetAside& aside) {
    // The monitor itself, if both are known, else whatever is at the same connector.
    const bool matches = aside.twin
      ? aside.identity == identity && aside.screenName == screenName
      : !identity.isEmpty() && !aside.identity.isEmpty()
        ? aside.identity == identity : aside.screenName == screenName;
    if (!matches) { return false; }
    strokes.append(aside.strokes);
    return true;
  });
  if (strokes.isEmpty()) { return; }
  m_drawing = false;
  for (auto& stroke : strokes) {
    for (auto& point : stroke.points) { point += topLeft; }
  }
  beginInsertRows({}, m_strokes.size(), m_strokes.size() + strokes.size() - 1);
  m_strokes.append(strokes);
  endInsertRows();
}

// -------------------------------------------------------------------------------------------------
void Highlighter::startNote(const QString& draft)
{
  if (m_noting) { return; }
  m_drawing = false;
  m_draft = draft;
  emit draftChanged();
  m_noting = true;
  emit notingChanged(m_noting);
}

// -------------------------------------------------------------------------------------------------
void Highlighter::placeNote(const QPointF& pos, const QColor& color, int fontSize,
                            const QColor& background, const QColor& border, int borderWidth,
                            double sizeScale)
{
  if (!m_noting) { return; }
  if (!m_draft.trimmed().isEmpty()) {
    beginInsertRows({}, m_strokes.size(), m_strokes.size());
    m_strokes.push_back({{pos}, color, fontSize, m_draft, background, border, borderWidth});
    m_strokes.last().sizeScale = sizeScale;
    endInsertRows();
  }
  cancelNote();
}

// -------------------------------------------------------------------------------------------------
void Highlighter::cancelNote()
{
  if (!m_noting) { return; }
  m_noting = false;
  emit notingChanged(m_noting);
  m_draft.clear();
  emit draftChanged();
}
