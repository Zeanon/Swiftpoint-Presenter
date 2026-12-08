// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QQuickPaintedItem>
#include <QPixmap>

class PresenterImage : public QQuickPaintedItem
{
  Q_OBJECT
  Q_PROPERTY(QPixmap pixmap READ pixmap WRITE setPixmap)

public:
  static int qmlRegister();

  explicit PresenterImage(QQuickItem *parent = nullptr);
  virtual ~PresenterImage() override = default;

  virtual void paint(QPainter *painter) override;
  void setPixmap(QPixmap pm);
  QPixmap pixmap() const { return m_pixmap; }

private:
  QPixmap m_pixmap;
};
