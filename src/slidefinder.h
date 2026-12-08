// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include <QImage>
#include <QRectF>

namespace slidefinder {
  struct Result {
    QRectF area;          ///< Preview area relative to the presenter image (0..1), empty if not found
    double difference = 255.0; ///< Mean gray value difference of the match (0 = identical)
  };

  /// Find the slide shown on the audience screen as a scaled down copy (the preview of the
  /// presenter view) on the presenter screen.
  Result find(const QImage& audience, const QImage& presenter);
}
