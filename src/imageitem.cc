// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

#include "imageitem.h"

#include <QPainter>

namespace {
  const bool registered = [](){
    PresenterImage::qmlRegister();
    return true;
  }();
}

PresenterImage::PresenterImage(QQuickItem *parent)
  : QQuickPaintedItem(parent)
{
  setRenderTarget(QQuickPaintedItem::FramebufferObject);
}

int PresenterImage::qmlRegister()
{
  return qmlRegisterType<PresenterImage>("SwiftpointPresenter.Utils", 1, 0, "Image");
}

void PresenterImage::setPixmap(QPixmap pm)
{
  m_pixmap = pm;
  update();
}

void PresenterImage::paint(QPainter *painter)
{
  painter->drawPixmap(QRectF(0, 0, width(), height()), m_pixmap, m_pixmap.rect());
}
