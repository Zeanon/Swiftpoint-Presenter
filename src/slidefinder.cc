// This file is part of Projecteur - https://github.com/jahnf/projecteur
// - See LICENSE.md and README.md
#include "slidefinder.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace {
  constexpr int coarseWidth = 256;  // presenter image width of the first search pass
  constexpr int fineWidth = 1280;   // maximum presenter image width of the refinement
  constexpr double maxDifference = 12.0;
  constexpr int maxCandidates = 12;

  struct Sample { int x, y, value; };
  struct Match { int x = 0, y = 0, width = 0, height = 0; double difference = 255.0; };

  // Scaled gray image, slightly blurred: the preview and our own scaled copy of the slide are
  // resampled differently, which otherwise shows up as a difference at every edge.
  QImage gray(const QImage& image, int width, int height)
  {
    const auto scaled = image.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
      .convertToFormat(QImage::Format_Grayscale8);
    auto result = scaled.copy();
    for (int y = 1; y < height - 1; ++y) {
      const auto above = scaled.constScanLine(y - 1);
      const auto line = scaled.constScanLine(y);
      const auto below = scaled.constScanLine(y + 1);
      auto out = result.scanLine(y);
      for (int x = 1; x < width - 1; ++x) {
        out[x] = static_cast<uchar>((above[x - 1] + 2 * above[x] + above[x + 1]
                                     + 2 * line[x - 1] + 4 * line[x] + 2 * line[x + 1]
                                     + below[x - 1] + 2 * below[x] + below[x + 1]) / 16);
      }
    }
    return result;
  }

  // The slide may be letterboxed on the audience screen: remove symmetric black borders.
  QImage removeLetterbox(const QImage& image)
  {
    const auto img = image.convertToFormat(QImage::Format_Grayscale8);
    const auto blackRow = [&img](int y) {
      const auto line = img.constScanLine(y);
      return std::all_of(line, line + img.width(), [](uchar v) { return v < 8; });
    };
    const auto blackColumn = [&img](int x) {
      for (int y = 0; y < img.height(); ++y) {
        if (img.constScanLine(y)[x] >= 8) { return false; }
      }
      return true;
    };

    int top = 0, bottom = 0, left = 0, right = 0;
    while (top < img.height() / 3 && blackRow(top)) { ++top; }
    while (bottom < img.height() / 3 && blackRow(img.height() - 1 - bottom)) { ++bottom; }
    while (left < img.width() / 3 && blackColumn(left)) { ++left; }
    while (right < img.width() / 3 && blackColumn(img.width() - 1 - right)) { ++right; }

    // A letterbox is only on one axis.
    int x = std::min(left, right), y = std::min(top, bottom);
    if (x > y) { y = 0; } else { x = 0; }
    return img.copy(x, y, img.width() - 2 * x, img.height() - 2 * y);
  }

  // Points of the template to compare: a regular grid plus the points with the most detail,
  // so that slides which are mostly one color can still be located.
  std::vector<Sample> samples(const QImage& t)
  {
    std::vector<Sample> result;
    const int stepX = std::max(1, t.width() / 24), stepY = std::max(1, t.height() / 16);
    for (int y = stepY / 2; y < t.height(); y += stepY) {
      for (int x = stepX / 2; x < t.width(); x += stepX) {
        result.push_back({x, y, t.constScanLine(y)[x]});
      }
    }

    std::vector<std::pair<int, Sample>> detail;
    for (int y = 1; y < t.height() - 1; ++y) {
      const auto line = t.constScanLine(y);
      const auto below = t.constScanLine(y + 1);
      for (int x = 1; x < t.width() - 1; ++x) {
        const int gradient = std::abs(line[x] - line[x + 1]) + std::abs(line[x] - below[x]);
        if (gradient > 16) { detail.push_back({gradient, {x, y, line[x]}}); }
      }
    }
    constexpr size_t maxDetail = 300;
    const size_t step = std::max<size_t>(1, detail.size() / maxDetail);
    for (size_t i = 0; i < detail.size(); i += step) { result.push_back(detail[i].second); }
    return result;
  }

  // Mean absolute difference at position (px, py); aborts early if it exceeds the limit.
  double difference(const QImage& image, const std::vector<Sample>& points, int px, int py, double limit)
  {
    const long maxSum = static_cast<long>(limit * static_cast<double>(points.size()));
    long sum = 0;
    for (const auto& p : points) {
      sum += std::abs(image.constScanLine(py + p.y)[px + p.x] - p.value);
      if (sum > maxSum) { return 255.0; }
    }
    return static_cast<double>(sum) / static_cast<double>(points.size());
  }
} // anonymous namespace

// -------------------------------------------------------------------------------------------------
slidefinder::Result slidefinder::find(const QImage& audience, const QImage& presenter)
{
  Result result;
  if (audience.isNull() || presenter.isNull()) { return result; }

  const auto slide = removeLetterbox(audience);
  const double aspect = static_cast<double>(slide.width()) / slide.height();

  // A slide without any content (e.g. completely black) cannot be located.
  if (samples(gray(slide, 160, std::max(1, int(std::lround(160 / aspect))))).size() < 24 * 16 + 20) {
    return result;
  }

  // Coarse search over all sizes and positions
  const int cw = std::min(coarseWidth, presenter.width());
  const int ch = std::max(1, int(std::lround(double(cw) * presenter.height() / presenter.width())));
  const auto coarse = gray(presenter, cw, ch);
  std::vector<Match> candidates;
  for (int w = cw / 5; w <= cw * 9 / 10; w += 2)
  {
    const int h = int(std::lround(w / aspect));
    if (h < 8 || h > ch) { continue; }
    const auto points = samples(gray(slide, w, h));
    Match best;
    best.difference = 60.0;
    for (int y = 0; y + h <= ch; ++y) {
      for (int x = 0; x + w <= cw; ++x) {
        const double d = difference(coarse, points, x, y, best.difference);
        if (d < best.difference) { best = {x, y, w, h, d}; }
      }
    }
    if (best.width) { candidates.push_back(best); }
  }
  std::sort(candidates.begin(), candidates.end(),
            [](const Match& a, const Match& b) { return a.difference < b.difference; });
  if (candidates.size() > maxCandidates) { candidates.resize(maxCandidates); }

  // Refine the best candidates at a higher resolution
  const int fw = std::min(fineWidth, presenter.width());
  const int fh = std::max(1, int(std::lround(double(fw) * presenter.height() / presenter.width())));
  const auto fine = gray(presenter, fw, fh);
  const double factor = double(fw) / cw;
  const int range = int(std::ceil(factor));
  Match best;
  best.difference = 60.0;
  for (const auto& c : candidates)
  {
    const int cx = int(std::lround(c.x * factor)), cy = int(std::lround(c.y * factor));
    const int width = int(std::lround(c.width * factor));
    for (int w = width - 2 * range; w <= width + 2 * range; ++w)
    {
      const int h = int(std::lround(w / aspect));
      if (w < 16 || h < 8 || w > fw || h > fh) { continue; }
      const auto points = samples(gray(slide, w, h));
      for (int y = std::max(0, cy - range); y <= cy + range && y + h <= fh; ++y) {
        for (int x = std::max(0, cx - range); x <= cx + range && x + w <= fw; ++x) {
          const double d = difference(fine, points, x, y, best.difference);
          if (d < best.difference) { best = {x, y, w, h, d}; }
        }
      }
    }
  }

  if (!best.width) { return result; }
  result.difference = best.difference;
  if (best.difference <= maxDifference) {
    result.area = QRectF(double(best.x) / fw, double(best.y) / fh,
                         double(best.width) / fw, double(best.height) / fh);
  }
  return result;
}
