// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter - See LICENSE.md and README.md
#pragma once

#include <algorithm>

/// Limits a relative movement along one axis so that the pointer does not leave [first, last].
/// A pointer which is already outside can only move towards the range.
inline int limitMovement(int position, int delta, int first, int last)
{
  return std::clamp(delta, std::min(0, first - position), std::max(0, last - position));
}
