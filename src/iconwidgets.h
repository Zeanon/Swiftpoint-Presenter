// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include "swiftpoint-presenter-icons-def.h"

#include <QToolButton>
#include <QLabel>

// -------------------------------------------------------------------------------------------------
/// Icon button class used throughout the application's widget based dialogs.
class IconButton : public QToolButton
{
  Q_OBJECT

public:
  IconButton(Font::Icon symbol, QWidget* parent = nullptr);
};

// -------------------------------------------------------------------------------------------------
/// Icon label class used throughout the application's widget based dialogs.
class IconLabel : public QLabel
{
  Q_OBJECT

public:
  IconLabel(Font::Icon symbol, QWidget* parent = nullptr);

  void setPixelSize(int pixelSize);
};
