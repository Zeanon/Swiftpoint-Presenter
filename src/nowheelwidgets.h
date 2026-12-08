// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QComboBox>
#include <QSpinBox>
#include <QWheelEvent>

// Widgets that do not change their value with the mouse wheel: scrolling a page or a list
// would change settings by accident. The wheel is not handled, so the surrounding view gets it.

class NoWheelComboBox : public QComboBox
{
public:
  using QComboBox::QComboBox;

protected:
  void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

class NoWheelSpinBox : public QSpinBox
{
public:
  using QSpinBox::QSpinBox;

protected:
  void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};
