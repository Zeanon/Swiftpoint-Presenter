// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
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
  constexpr double maxBorderedDifference = 6.0; // see smallDifference()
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
  enum class Side { Left, Right, Top, Bottom };

  // Looks for the border of the preview from the given position on: the closest line where the
  // pixels inside look like the border of the slide and differ from the ones outside. Returns the
  // first pixel of the preview (left, top), the first one behind it (right, bottom), or -1 if there is no border.
  int findEdge(const QImage& image, const QImage& slide, const QRect& match, Side side)
  {
    const bool vertical = side == Side::Left || side == Side::Right;
    const bool atEnd = side == Side::Right || side == Side::Bottom;
    const int length = vertical ? match.height() : match.width();
    const int start = vertical ? match.y() : match.x();
    const int position = vertical ? match.x() + (atEnd ? match.width() : 0)
                                  : match.y() + (atEnd ? match.height() : 0);
    const int limit = vertical ? image.width() : image.height();
    const auto pixel = [vertical](const QImage& img, int across, int along) {
      return int(vertical ? img.constScanLine(along)[across] : img.constScanLine(across)[along]);
    };

    for (int offset = 0; offset <= 2 * limit; ++offset)
    {
      const int edge = position + (offset % 2 ? (offset + 1) / 2 : -offset / 2); // 0, 1, -1, 2, ...
      if (edge < 1 || edge >= limit) { continue; }
      const int inside = atEnd ? edge - 1 : edge;
      const int outside = atEnd ? edge : edge - 1;
      int hits = 0, total = 0;
      for (int i = length / 10; i < length * 9 / 10; ++i) {
        const int slideAlong = i * (vertical ? slide.height() : slide.width()) / length;
        const int slideAcross = atEnd ? (vertical ? slide.width() : slide.height()) - 3 : 2;
        const int value = pixel(image, inside, start + i);
        hits += std::abs(value - pixel(image, outside, start + i)) > 10
                && std::abs(value - pixel(slide, slideAcross, slideAlong)) <= 8;
        ++total;
      }
      if (total && hits > total * 8 / 10) { return edge; }
    }
    return -1;
  }

  // The visible borders of the preview around the given position, if they give a rectangle of the
  // right shape. Otherwise an empty rectangle.
  QRect snapToEdges(const QImage& image, const QImage& slide, const QRect& match)
  {
    const int left = findEdge(image, slide, match, Side::Left);
    const int right = findEdge(image, slide, match, Side::Right);
    const int top = findEdge(image, slide, match, Side::Top);
    const int bottom = findEdge(image, slide, match, Side::Bottom);
    const double aspect = double(slide.width()) / slide.height();

    // Single borders are not used: moving one side of a match of the wrong size makes it worse.
    const bool hasWidth = left >= 0 && right > left;
    const bool hasHeight = top >= 0 && bottom > top;
    if (!hasWidth && !hasHeight) { return QRect(); }

    const int width = hasWidth ? right - left : int(std::lround((bottom - top) * aspect));
    const int height = hasHeight ? bottom - top : int(std::lround(width / aspect));
    if (std::abs(width / aspect - height) > 0.015 * height) { return QRect(); } // not the preview

    const int x = hasWidth ? left : match.center().x() - width / 2;
    const int y = hasHeight ? top : match.center().y() - height / 2;
    return QRect(x, y, width, height).intersected(image.rect());
  }

  // Difference of the slide and a found rectangle at a small size. This tolerates that the program
  // renders text in its preview slightly differently than on the presentation screen. The places
  // with detail count separately, otherwise any white area would match a slide with little content.
  double smallDifference(const QImage& slide, const QImage& found)
  {
    const int width = 160, height = std::max(2, width * slide.height() / slide.width());
    const auto first = gray(slide, width, height), second = gray(found, width, height);
    long sum = 0, detailSum = 0, details = 0;
    for (int y = 0; y < height; ++y) {
      const auto line = first.constScanLine(y);
      const auto below = first.constScanLine(std::min(y + 1, height - 1));
      for (int x = 0; x < width; ++x) {
        const int d = std::abs(line[x] - second.constScanLine(y)[x]);
        sum += d;
        if (std::abs(line[x] - line[std::min(x + 1, width - 1)]) + std::abs(line[x] - below[x]) > 24) {
          detailSum += d;
          ++details;
        }
      }
    }
    const double mean = double(sum) / (width * height);
    return details ? std::max(mean, double(detailSum) / details / 4.0) : mean;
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
  std::vector<Match> refined;
  for (const auto& c : candidates)
  {
    Match best;
    best.difference = 60.0;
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
    if (best.width) { refined.push_back(best); }
  }
  if (refined.empty()) { return result; }

  // The match can have the wrong size, especially for slides with little content: the text is too
  // small to determine it. So look for the visible borders of the preview around every candidate
  // and compare the slide again with the rectangles found that way.
  const auto fullGray = presenter.convertToFormat(QImage::Format_Grayscale8);
  const double toPresenter = double(presenter.width()) / fw;
  std::vector<std::pair<QRect, double>> bordered;
  double lowest = maxBorderedDifference;
  for (const auto& m : refined)
  {
    const auto match = QRect(int(std::lround(m.x * toPresenter)), int(std::lround(m.y * toPresenter)),
                             int(std::lround(m.width * toPresenter)),
                             int(std::lround(m.height * toPresenter))).intersected(presenter.rect());
    auto area = snapToEdges(fullGray, slide, match);
    if (area.isEmpty()) { continue; }
    area = snapToEdges(fullGray, slide, area); // again, now along the whole length of the borders
    if (area.width() < presenter.width() / 5) { continue; }

    const double d = smallDifference(slide, fullGray.copy(area));
    if (d > maxBorderedDifference) { continue; }
    bordered.emplace_back(area, d);
    lowest = std::min(lowest, d);
  }

  // Of similarly good rectangles take the largest one: the next slide preview can look the same.
  QRect area;
  for (const auto& [rect, d] : bordered) {
    if (d <= lowest + 2 && rect.width() > area.width()) {
      area = rect;
      result.difference = d;
    }
  }

  if (area.isEmpty())
  {
    // No visible borders: use the best match as it is
    const auto best = *std::min_element(refined.begin(), refined.end(),
      [](const Match& a, const Match& b) { return a.difference < b.difference; });
    result.difference = best.difference;
    if (best.difference > maxDifference) { return result; }
    result.area = QRectF(double(best.x) / fw, double(best.y) / fh,
                         double(best.width) / fw, double(best.height) / fh);
    return result;
  }

  result.area = QRectF(double(area.x()) / presenter.width(), double(area.y()) / presenter.height(),
                       double(area.width()) / presenter.width(),
                       double(area.height()) / presenter.height());
  return result;
}
