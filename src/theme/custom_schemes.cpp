// Custom (non-M3) schemes: vibrant, faithful, soft, dysfunctional, muted.
//
// These do NOT use TonalPalette. Pipeline:
//   downsample → k-means in Lab space (deterministic init by sort-by-L) →
//   scheme-specific scoring to pick primary/secondary/tertiary seeds →
//   generate the built-in token map in HSL space using shiftHue/adjustSurface/
//   ensureContrast helpers from theme/color.h + theme/contrast.h.

#include "cpp/cam/hct.h"
#include "theme/color.h"
#include "theme/contrast.h"
#include "theme/fixed_palette.h"
#include "theme/palette.h"
#include "theme/palette_generator.h"
#include "theme/scheme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace mcu = material_color_utilities;

namespace noctalia::theme {

  namespace {

    // ────────────────────────────────────────────────────────────────────────────
    // Lab (D65) colour-space conversion.
    // ────────────────────────────────────────────────────────────────────────────

    constexpr double kWhiteX = 95.047;
    constexpr double kWhiteY = 100.0;
    constexpr double kWhiteZ = 108.883;

    struct Lab {
      double L, a, b;
    };

    double linearize(int c) {
      const double n = c / 255.0;
      if (n <= 0.04045) {
        return n / 12.92;
      }
      return std::pow((n + 0.055) / 1.055, 2.4);
    }

    int delinearize(double v) {
      double n;
      if (v <= 0.0031308) {
        n = v * 12.92;
      } else {
        n = 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
      }
      long r = std::lround(n * 255.0);
      r = std::max<long>(r, 0);
      r = std::min<long>(r, 255);
      return static_cast<int>(r);
    }

    double labF(double t) {
      if (t > 0.008856) {
        return std::cbrt(t);
      }
      return (903.3 * t + 16.0) / 116.0;
    }

    double labFInv(double t) {
      if (t > 0.206893) {
        return t * t * t;
      }
      return (116.0 * t - 16.0) / 903.3;
    }

    Lab rgbToLab(const Color& c) {
      const double lr = linearize(c.r);
      const double lg = linearize(c.g);
      const double lb = linearize(c.b);
      double x = (0.4124564 * lr + 0.3575761 * lg + 0.1804375 * lb) * 100.0;
      double y = (0.2126729 * lr + 0.7151522 * lg + 0.0721750 * lb) * 100.0;
      double z = (0.0193339 * lr + 0.1191920 * lg + 0.9503041 * lb) * 100.0;
      const double fx = labF(x / kWhiteX);
      const double fy = labF(y / kWhiteY);
      const double fz = labF(z / kWhiteZ);
      return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
    }

    Color labToRgb(const Lab& lab) {
      const double fy = (lab.L + 16.0) / 116.0;
      const double fx = lab.a / 500.0 + fy;
      const double fz = fy - lab.b / 200.0;
      double x = kWhiteX * labFInv(fx) / 100.0;
      double y = kWhiteY * labFInv(fy) / 100.0;
      double z = kWhiteZ * labFInv(fz) / 100.0;
      double lr = 3.2404542 * x - 1.5371385 * y - 0.4985314 * z;
      double lg = -0.9692660 * x + 1.8760108 * y + 0.0415560 * z;
      double lb = 0.0556434 * x - 0.2040259 * y + 1.0572252 * z;
      lr = std::clamp(lr, 0.0, 1.0);
      lg = std::clamp(lg, 0.0, 1.0);
      lb = std::clamp(lb, 0.0, 1.0);
      return Color(delinearize(lr), delinearize(lg), delinearize(lb));
    }

    double labDistance(const Lab& a, const Lab& b) {
      const double dL = a.L - b.L;
      const double da = a.a - b.a;
      const double db = a.b - b.b;
      return std::sqrt(dL * dL + da * da + db * db);
    }

    // ────────────────────────────────────────────────────────────────────────────
    // HCT lookup via MCU
    // ────────────────────────────────────────────────────────────────────────────

    struct Hct {
      double hue, chroma, tone;
    };

    Hct colorToHct(const Color& c) {
      mcu::Hct h(static_cast<mcu::Argb>(c.toArgb()));
      return {h.get_hue(), h.get_chroma(), h.get_tone()};
    }

    // ────────────────────────────────────────────────────────────────────────────
    // Downsample + k-means in Lab space
    // ────────────────────────────────────────────────────────────────────────────

    std::vector<Color> downsamplePixels(const std::vector<uint8_t>& rgb, int factor = 4) {
      std::vector<Color> out;
      const int step = factor * factor;
      const size_t npix = rgb.size() / 3;
      out.reserve(npix / static_cast<size_t>(step) + 1);
      for (size_t i = 0; i < npix; i += static_cast<size_t>(step)) {
        out.emplace_back(rgb[i * 3 + 0], rgb[i * 3 + 1], rgb[i * 3 + 2]);
      }
      return out;
    }

    struct Cluster {
      Color centroid;       // averaged (Lab → RGB)
      Color representative; // actual input pixel closest to centroid
      int count;
    };

    // Lab-space k-means with deterministic init (indices sorted by L, even
    // stride). 10 iterations by default. Returns clusters sorted by size desc,
    // each with its averaged centroid, the closest input pixel (representative),
    // and the cluster count.
    std::vector<Cluster> kmeansCluster(const std::vector<Color>& colors, int k, int iterations = 10) {
      const int n = static_cast<int>(colors.size());
      if (n < k) {
        std::vector<Cluster> out;
        std::unordered_map<uint32_t, int> counts;
        for (const auto& c : colors) {
          counts[c.toArgb()]++;
        }
        for (const auto& kv : counts) {
          const Color c = Color::fromArgb(kv.first);
          out.push_back({c, c, kv.second});
          if (static_cast<int>(out.size()) >= k) {
            break;
          }
        }
        return out;
      }

      std::vector<Lab> labs(static_cast<size_t>(n));
      for (int i = 0; i < n; ++i) {
        labs[static_cast<size_t>(i)] = rgbToLab(colors[static_cast<size_t>(i)]);
      }

      // Deterministic init: sort indices by L, pick evenly spaced.
      std::vector<int> sortedIdx(static_cast<size_t>(n));
      for (int i = 0; i < n; ++i) {
        sortedIdx[static_cast<size_t>(i)] = i;
      }
      // Stable sort so tied L values preserve their original order.
      std::ranges::stable_sort(sortedIdx, [&](int a, int b) {
        return labs[static_cast<size_t>(a)].L < labs[static_cast<size_t>(b)].L;
      });

      std::vector<Lab> centroids(static_cast<size_t>(k));
      const int step = n / k;
      for (int i = 0; i < k; ++i) {
        centroids[static_cast<size_t>(i)] = labs[static_cast<size_t>(sortedIdx[static_cast<size_t>(i * step)])];
      }

      std::vector<int> assignments(static_cast<size_t>(n), 0);
      for (int iter = 0; iter < iterations; ++iter) {
        // Assign each color to the nearest centroid.
        for (int idx = 0; idx < n; ++idx) {
          double minDist = std::numeric_limits<double>::infinity();
          int minCluster = 0;
          for (int ci = 0; ci < k; ++ci) {
            const double d = labDistance(labs[static_cast<size_t>(idx)], centroids[static_cast<size_t>(ci)]);
            if (d < minDist) {
              minDist = d;
              minCluster = ci;
            }
          }
          assignments[static_cast<size_t>(idx)] = minCluster;
        }

        // Recompute centroids as mean of assigned Lab points.
        std::vector<Lab> acc(static_cast<size_t>(k), {0.0, 0.0, 0.0});
        std::vector<int> cnt(static_cast<size_t>(k), 0);
        for (int idx = 0; idx < n; ++idx) {
          const int ci = assignments[static_cast<size_t>(idx)];
          acc[static_cast<size_t>(ci)].L += labs[static_cast<size_t>(idx)].L;
          acc[static_cast<size_t>(ci)].a += labs[static_cast<size_t>(idx)].a;
          acc[static_cast<size_t>(ci)].b += labs[static_cast<size_t>(idx)].b;
          cnt[static_cast<size_t>(ci)]++;
        }
        for (int ci = 0; ci < k; ++ci) {
          if (cnt[static_cast<size_t>(ci)] > 0) {
            const auto nd = static_cast<double>(cnt[static_cast<size_t>(ci)]);
            centroids[static_cast<size_t>(ci)] = {
                acc[static_cast<size_t>(ci)].L / nd, acc[static_cast<size_t>(ci)].a / nd,
                acc[static_cast<size_t>(ci)].b / nd
            };
          }
        }
      }

      // Final pass: count + find representative pixel (closest to centroid).
      std::vector<int> clusterCounts(static_cast<size_t>(k), 0);
      std::vector<std::pair<Color, double>> reps(
          static_cast<size_t>(k), {Color(0, 0, 0), std::numeric_limits<double>::infinity()}
      );
      for (int idx = 0; idx < n; ++idx) {
        const int ci = assignments[static_cast<size_t>(idx)];
        clusterCounts[static_cast<size_t>(ci)]++;
        const double d = labDistance(labs[static_cast<size_t>(idx)], centroids[static_cast<size_t>(ci)]);
        if (d < reps[static_cast<size_t>(ci)].second) {
          reps[static_cast<size_t>(ci)] = {colors[static_cast<size_t>(idx)], d};
        }
      }

      std::vector<Cluster> results;
      for (int ci = 0; ci < k; ++ci) {
        if (clusterCounts[static_cast<size_t>(ci)] > 0) {
          results.push_back(
              {labToRgb(centroids[static_cast<size_t>(ci)]), reps[static_cast<size_t>(ci)].first,
               clusterCounts[static_cast<size_t>(ci)]}
          );
        }
      }
      std::ranges::stable_sort(results, std::ranges::greater{}, &Cluster::count);
      return results;
    }

    // ────────────────────────────────────────────────────────────────────────────
    // Hue families: 6 non-uniform buckets used by the scoring functions.
    // ────────────────────────────────────────────────────────────────────────────

    int hueToFamily(double hue) {
      if (hue >= 330.0 || hue < 30.0) {
        return 0; // RED
      }
      if (hue < 60.0) {
        return 1; // ORANGE
      }
      if (hue < 105.0) {
        return 2; // YELLOW
      }
      if (hue < 190.0) {
        return 3; // GREEN
      }
      if (hue < 270.0) {
        return 4; // BLUE
      }
      return 5; // PURPLE
    }

    double familyCenterHue(int family) {
      static const double centers[6] = {0.0, 45.0, 82.5, 147.5, 230.0, 300.0};
      return centers[family];
    }

    double circularHueDiff(double h1, double h2) {
      const double diff = std::fabs(h1 - h2);
      return std::min(diff, 360.0 - diff);
    }

    // ────────────────────────────────────────────────────────────────────────────
    // Scheme-specific scoring over quantized clusters.
    // ────────────────────────────────────────────────────────────────────────────

    struct Scored {
      Color color;
      double score;
    };

    // Vibrant: count^0.3 weighting, chroma-prioritized with tone/hue penalties.
    std::vector<Scored> scoreChroma(const std::vector<std::pair<Color, int>>& in) {
      std::vector<Scored> out;
      out.reserve(in.size());
      for (const auto& [color, count] : in) {
        const auto hct = colorToHct(color);
        const double chromaScore = hct.chroma;
        double tonePenalty = 0.0;
        if (hct.tone < 20.0) {
          tonePenalty = (20.0 - hct.tone) * 2.0;
        } else if (hct.tone > 80.0) {
          tonePenalty = (hct.tone - 80.0) * 1.5;
        } else if (hct.tone < 40.0) {
          tonePenalty = (40.0 - hct.tone) * 0.5;
        } else if (hct.tone > 60.0) {
          tonePenalty = (hct.tone - 60.0) * 0.3;
        }
        double huePenalty = 0.0;
        if (hct.hue > 80.0 && hct.hue < 110.0) {
          huePenalty = 5.0;
        }
        const double score = (chromaScore - tonePenalty - huePenalty) * std::pow(static_cast<double>(count), 0.3);
        out.push_back({color, score});
      }
      std::ranges::stable_sort(out, std::ranges::greater{}, &Scored::score);
      return out;
    }

    // Faithful: count-by-hue-family scoring.
    std::vector<Scored> scoreCount(const std::vector<std::pair<Color, int>>& in) {
      constexpr double MIN_CHROMA = 10.0;
      struct Entry {
        Color color;
        double hue;
        double chroma;
        int count;
      };
      std::unordered_map<int, std::vector<Entry>> families;

      for (const auto& [color, count] : in) {
        const auto hct = colorToHct(color);
        if (hct.chroma >= MIN_CHROMA) {
          families[hueToFamily(hct.hue)].push_back({color, hct.hue, hct.chroma, count});
        }
      }

      if (families.empty()) {
        std::vector<Scored> result;
        result.reserve(in.size());
        for (const auto& [color, count] : in) {
          result.push_back({color, static_cast<double>(count)});
        }
        std::ranges::stable_sort(result, std::ranges::greater{}, &Scored::score);
        return result;
      }

      std::vector<std::pair<int, int>> familyTotals;
      for (auto& [fam, entries] : families) {
        int tot = 0;
        for (const auto& e : entries) {
          tot += e.count;
        }
        familyTotals.emplace_back(fam, tot);
      }
      std::ranges::stable_sort(familyTotals, std::ranges::greater{}, [](const auto& entry) { return entry.second; });

      std::vector<Scored> result;
      for (size_t rank = 0; rank < familyTotals.size(); ++rank) {
        const int fam = familyTotals[rank].first;
        auto& entries = families[fam];
        std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) {
          if (a.count != b.count) {
            return a.count > b.count;
          }
          return a.chroma > b.chroma;
        });
        for (const auto& e : entries) {
          const double score = static_cast<double>(familyTotals.size() - rank) * 1'000'000.0
              + static_cast<double>(e.count) * 1000.0
              + e.chroma;
          result.push_back({e.color, score});
        }
      }
      std::ranges::stable_sort(result, std::ranges::greater{}, &Scored::score);
      return result;
    }

    // Dysfunctional: prefer the 2nd most dominant hue family.
    std::vector<Scored> scoreDysfunctional(const std::vector<std::pair<Color, int>>& in) {
      constexpr double MIN_CHROMA = 10.0;
      constexpr double MIN_HUE_DISTANCE = 45.0;
      constexpr double MIN_COUNT_RATIO = 0.02;

      struct Entry {
        Color color;
        double hue;
        double chroma;
        int count;
      };
      std::unordered_map<int, std::vector<Entry>> families;

      for (const auto& [color, count] : in) {
        const auto hct = colorToHct(color);
        if (hct.chroma >= MIN_CHROMA) {
          families[hueToFamily(hct.hue)].push_back({color, hct.hue, hct.chroma, count});
        }
      }

      if (families.empty()) {
        std::vector<Scored> result;
        result.reserve(in.size());
        for (const auto& [color, count] : in) {
          result.push_back({color, static_cast<double>(count)});
        }
        std::ranges::stable_sort(result, std::ranges::greater{}, &Scored::score);
        return result;
      }

      std::vector<std::pair<int, int>> familyTotals;
      for (auto& [fam, entries] : families) {
        int tot = 0;
        for (const auto& e : entries) {
          tot += e.count;
        }
        familyTotals.emplace_back(fam, tot);
      }
      std::ranges::stable_sort(familyTotals, std::ranges::greater{}, [](const auto& entry) { return entry.second; });

      const int dominantFamily = familyTotals[0].first;
      const double dominantCenter = familyCenterHue(dominantFamily);
      int totalColorful = 0;
      for (const auto& [f, c] : familyTotals) {
        totalColorful += c;
      }
      const double minCount = static_cast<double>(totalColorful) * MIN_COUNT_RATIO;

      struct Distant {
        int family;
        int count;
        double hueDiff;
        double maxChroma;
      };
      std::vector<Distant> distant;
      std::vector<int> close = {dominantFamily};
      for (size_t i = 1; i < familyTotals.size(); ++i) {
        const int fam = familyTotals[i].first;
        const int cnt = familyTotals[i].second;
        const double famCenter = familyCenterHue(fam);
        const double hueDiff = circularHueDiff(dominantCenter, famCenter);
        if (hueDiff >= MIN_HUE_DISTANCE && static_cast<double>(cnt) >= minCount) {
          double maxChroma = 0.0;
          for (const auto& e : families[fam]) {
            maxChroma = std::max(maxChroma, e.chroma);
          }
          distant.push_back({fam, cnt, hueDiff, maxChroma});
        } else {
          close.push_back(fam);
        }
      }

      std::ranges::stable_sort(distant, [](const Distant& a, const Distant& b) {
        return a.hueDiff * a.maxChroma > b.hueDiff * b.maxChroma;
      });

      std::vector<Scored> result;
      for (size_t rank = 0; rank < distant.size(); ++rank) {
        const int fam = distant[rank].family;
        auto& entries = families[fam];
        std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) {
          if (a.chroma != b.chroma) {
            return a.chroma > b.chroma;
          }
          return a.count > b.count;
        });
        for (const auto& e : entries) {
          const double score = static_cast<double>(distant.size() - rank) * 1'000'000.0
              + e.chroma * 1000.0
              + static_cast<double>(e.count);
          result.push_back({e.color, score});
        }
      }
      for (int fam : close) {
        auto& entries = families[fam];
        std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) {
          if (a.count != b.count) {
            return a.count > b.count;
          }
          return a.chroma > b.chroma;
        });
        for (const auto& e : entries) {
          const double score = static_cast<double>(e.count) * 1000.0 + e.chroma;
          result.push_back({e.color, score});
        }
      }
      std::ranges::stable_sort(result, std::ranges::greater{}, &Scored::score);
      return result;
    }

    // Muted: pure count, no chroma filter.
    std::vector<Scored> scoreMuted(const std::vector<std::pair<Color, int>>& in) {
      std::vector<Scored> out;
      out.reserve(in.size());
      for (const auto& [color, count] : in) {
        out.push_back({color, static_cast<double>(count)});
      }
      std::ranges::stable_sort(out, std::ranges::greater{}, &Scored::score);
      return out;
    }

    // ────────────────────────────────────────────────────────────────────────────
    // Palette extraction: downsample → cluster → score → pick top k seeds.
    // ────────────────────────────────────────────────────────────────────────────

    std::vector<Color> extractPalette(const std::vector<uint8_t>& rgb112, Scheme scheme, int k = 5) {
      auto sampled = downsamplePixels(rgb112, 4);

      int clusterCount = 20;
      std::vector<Color> filtered = sampled;

      if (scheme == Scheme::Vibrant) {
        clusterCount = 20;
        // Pre-filter to chroma >= 5.0 in Cam16; fall back to sampled if too sparse.
        std::vector<Color> kept;
        for (const auto& c : sampled) {
          const auto hct = colorToHct(c);
          if (hct.chroma >= 5.0) {
            kept.push_back(c);
          }
        }
        filtered = (static_cast<int>(kept.size()) >= clusterCount * 2) ? kept : sampled;
      } else if (scheme == Scheme::Faithful || scheme == Scheme::Soft || scheme == Scheme::Dysfunctional) {
        clusterCount = 48;
      } else if (scheme == Scheme::Muted) {
        clusterCount = 24;
      }

      auto clusters = kmeansCluster(filtered, clusterCount);

      // Vibrant is scored from averaged centroids for smoother output; the
      // other schemes score from representative pixels (actual image colours).
      std::vector<std::pair<Color, int>> scoringInput;
      scoringInput.reserve(clusters.size());
      if (scheme == Scheme::Vibrant) {
        for (const auto& c : clusters) {
          scoringInput.emplace_back(c.centroid, c.count);
        }
      } else {
        for (const auto& c : clusters) {
          scoringInput.emplace_back(c.representative, c.count);
        }
      }

      std::vector<Scored> scored;
      switch (scheme) {
      case Scheme::Vibrant:
        scored = scoreChroma(scoringInput);
        break;
      case Scheme::Faithful:
      case Scheme::Soft:
        scored = scoreCount(scoringInput);
        break;
      case Scheme::Dysfunctional:
        scored = scoreDysfunctional(scoringInput);
        break;
      case Scheme::Muted:
      default:
        scored = scoreMuted(scoringInput);
        break;
      }

      std::vector<Color> finalColors;
      finalColors.reserve(scored.size());
      for (const auto& s : scored) {
        finalColors.push_back(s.color);
      }

      // If scoring returned fewer than k colours, synthesise the rest by
      // rotating the primary in 60° steps.
      while (static_cast<int>(finalColors.size()) < k) {
        if (finalColors.empty()) {
          finalColors.push_back(Color::fromHex("#6750A4"));
          continue;
        }
        const Color base = finalColors.front();
        const double offset = static_cast<double>(finalColors.size()) * 60.0;
        finalColors.push_back(shiftHue(base, offset));
      }

      finalColors.resize(static_cast<size_t>(k));
      return finalColors;
    }

    // ────────────────────────────────────────────────────────────────────────────
    // find_error_color
    // ────────────────────────────────────────────────────────────────────────────

    Color findErrorColor(const std::vector<Color>& palette) {
      for (const auto& c : palette) {
        auto [h, s, l] = c.toHsl();
        if ((h <= 30.0 || h >= 330.0) && s > 0.4 && l > 0.3 && l < 0.7) {
          return c;
        }
      }
      return Color::fromHex("#FD4663");
    }

    // ────────────────────────────────────────────────────────────────────────────
    // HSL-space token map generators (vibrant / faithful / soft / dysfunctional).
    // ────────────────────────────────────────────────────────────────────────────

    Color fromHsl(double h, double s, double l) { return Color::fromHsl(h, s, l); }

    struct SchemeColors {
      Color primary_adjusted, on_primary, primary_container, on_primary_container;
      Color primary_fixed, primary_fixed_dim, on_primary_fixed, on_primary_fixed_variant;
      Color secondary_adjusted, on_secondary, secondary_container, on_secondary_container;
      Color secondary_fixed, secondary_fixed_dim, on_secondary_fixed, on_secondary_fixed_variant;
      Color tertiary_adjusted, on_tertiary, tertiary_container, on_tertiary_container;
      Color tertiary_fixed, tertiary_fixed_dim, on_tertiary_fixed, on_tertiary_fixed_variant;
      Color error, on_error, error_container, on_error_container;
      Color surface, on_surface, surface_variant, on_surface_variant;
      Color surface_dim, surface_bright;
      Color surface_container_lowest, surface_container_low, surface_container;
      Color surface_container_high, surface_container_highest;
      Color outline, outline_variant, shadow;
      Color inverse_surface, inverse_on_surface, inverse_primary;

      TokenMap tokens() const {
        TokenMap m;
        m["primary"] = primary_adjusted.toArgb();
        m["on_primary"] = on_primary.toArgb();
        m["primary_container"] = primary_container.toArgb();
        m["on_primary_container"] = on_primary_container.toArgb();
        m["primary_fixed"] = primary_fixed.toArgb();
        m["primary_fixed_dim"] = primary_fixed_dim.toArgb();
        m["on_primary_fixed"] = on_primary_fixed.toArgb();
        m["on_primary_fixed_variant"] = on_primary_fixed_variant.toArgb();
        m["surface_tint"] = primary_adjusted.toArgb();
        m["secondary"] = secondary_adjusted.toArgb();
        m["on_secondary"] = on_secondary.toArgb();
        m["secondary_container"] = secondary_container.toArgb();
        m["on_secondary_container"] = on_secondary_container.toArgb();
        m["secondary_fixed"] = secondary_fixed.toArgb();
        m["secondary_fixed_dim"] = secondary_fixed_dim.toArgb();
        m["on_secondary_fixed"] = on_secondary_fixed.toArgb();
        m["on_secondary_fixed_variant"] = on_secondary_fixed_variant.toArgb();
        m["tertiary"] = tertiary_adjusted.toArgb();
        m["on_tertiary"] = on_tertiary.toArgb();
        m["tertiary_container"] = tertiary_container.toArgb();
        m["on_tertiary_container"] = on_tertiary_container.toArgb();
        m["tertiary_fixed"] = tertiary_fixed.toArgb();
        m["tertiary_fixed_dim"] = tertiary_fixed_dim.toArgb();
        m["on_tertiary_fixed"] = on_tertiary_fixed.toArgb();
        m["on_tertiary_fixed_variant"] = on_tertiary_fixed_variant.toArgb();
        m["error"] = error.toArgb();
        m["on_error"] = on_error.toArgb();
        m["error_container"] = error_container.toArgb();
        m["on_error_container"] = on_error_container.toArgb();
        m["surface"] = surface.toArgb();
        m["on_surface"] = on_surface.toArgb();
        m["surface_variant"] = surface_variant.toArgb();
        m["on_surface_variant"] = on_surface_variant.toArgb();
        m["surface_dim"] = surface_dim.toArgb();
        m["surface_bright"] = surface_bright.toArgb();
        m["surface_container_lowest"] = surface_container_lowest.toArgb();
        m["surface_container_low"] = surface_container_low.toArgb();
        m["surface_container"] = surface_container.toArgb();
        m["surface_container_high"] = surface_container_high.toArgb();
        m["surface_container_highest"] = surface_container_highest.toArgb();
        m["outline"] = outline.toArgb();
        m["outline_variant"] = outline_variant.toArgb();
        m["shadow"] = shadow.toArgb();
        m["scrim"] = Color(0, 0, 0).toArgb();
        m["inverse_surface"] = inverse_surface.toArgb();
        m["inverse_on_surface"] = inverse_on_surface.toArgb();
        m["inverse_primary"] = inverse_primary.toArgb();
        m["background"] = surface.toArgb();
        m["on_background"] = on_surface.toArgb();
        return m;
      }
    };

    enum class HslStyle : std::uint8_t { Normal, Soft, Muted };

    TokenMap generateHslScheme(const std::vector<Color>& palette, HslStyle style, bool dark) {
      SchemeColors colors;
      const Color fallbackPrimary = style == HslStyle::Muted ? Color(128, 128, 128)
                                                             : (dark ? Color(255, 245, 155) : Color(93, 101, 245));
      const Color primary = palette.empty() ? fallbackPrimary : palette[0];
      const auto [primary_h, primary_s, primary_l] = primary.toHsl();
      (void)primary_l;

      Color secondary = shiftHue(primary, style == HslStyle::Muted ? 15.0 : 30.0);
      Color tertiary = shiftHue(primary, style == HslStyle::Muted ? 30.0 : 60.0);
      if (style != HslStyle::Muted) {
        constexpr double kMinHueDist = 30.0;
        if (palette.size() > 1 && hueDistance(primary_h, std::get<0>(palette[1].toHsl())) > kMinHueDist) {
          secondary = palette[1];
        }
        if (palette.size() > 2) {
          const double th = std::get<0>(palette[2].toHsl());
          const double sh = std::get<0>(secondary.toHsl());
          if (hueDistance(primary_h, th) > kMinHueDist && hueDistance(sh, th) > kMinHueDist) {
            tertiary = palette[2];
          }
        }
      }
      colors.error = findErrorColor(palette);

      const auto [sec_h, sec_s, sec_l] = secondary.toHsl();
      const auto [ter_h, ter_s, ter_l] = tertiary.toHsl();
      const auto [err_h, err_s, err_l] = colors.error.toHsl();
      (void)err_l;

      auto adjustAccent = [&](double h, double s, double l, double normSatMin, double softLo, double softHi,
                              double mutedMax, double darkLMin, double lightLLo, double lightLHi) {
        const double adjS = style == HslStyle::Normal ? std::max(s, normSatMin)
            : style == HslStyle::Soft                 ? std::clamp(s, softLo, softHi)
                                                      : std::min(s, mutedMax);
        const double adjL = dark ? std::max(l, darkLMin)
            : style == HslStyle::Muted ? std::min(l, lightLHi)
                                       : std::clamp(l, lightLLo, lightLHi);
        return fromHsl(h, adjS, adjL);
      };
      colors.primary_adjusted = adjustAccent(primary_h, primary_s, primary_l, 0.7, 0.30, 0.55, 0.15, 0.65, 0.25, 0.45);
      colors.secondary_adjusted = adjustAccent(sec_h, sec_s, sec_l, 0.6, 0.24, 0.45, 0.12, 0.60, 0.22, 0.40);
      colors.tertiary_adjusted = adjustAccent(ter_h, ter_s, ter_l, 0.5, 0.20, 0.40, 0.10, 0.60, 0.20, 0.35);

      auto makeContainer = [&](const Color& base) {
        const auto [h, s, l] = base.toHsl();
        if (dark) {
          const double cs = style == HslStyle::Normal ? (s + 0.15 * (1.0 - s))
              : style == HslStyle::Soft               ? std::min(s + 0.08, 0.60)
                                                      : std::min(s + 0.05, 0.15);
          return fromHsl(h, cs, std::max(l - 0.35, 0.15));
        }
        const double cs = style == HslStyle::Normal ? std::max(s - 0.20, 0.30)
            : style == HslStyle::Soft               ? std::max(s - 0.10, 0.18)
                                                    : std::max(s - 0.05, 0.05);
        return fromHsl(h, cs, std::min(l + 0.35, 0.85));
      };
      colors.primary_container = makeContainer(colors.primary_adjusted);
      colors.secondary_container = makeContainer(colors.secondary_adjusted);
      colors.tertiary_container = makeContainer(colors.tertiary_adjusted);
      colors.error_container = makeContainer(colors.error);

      // Surface base & ladder.
      Color baseSurface = primary;
      double surfaceSat[9]{}; // surface, variant, lowest, low, container, high, highest, dim, bright
      if (style == HslStyle::Normal) {
        if (dark) {
          const auto [shTmp, ssurf, _ig] = palette[0].toHsl();
          (void)_ig;
          double surfaceHue = shTmp;
          if (surfaceHue >= 160.0 && surfaceHue <= 200.0) {
            surfaceHue = std::fmod(surfaceHue + 10.0, 360.0);
          }
          const double cap = (surfaceHue < 60.0 || surfaceHue > 300.0) ? 0.35 : (surfaceHue < 120.0 ? 0.50 : 0.90);
          baseSurface = fromHsl(surfaceHue, std::min(ssurf, cap), 0.5);
          double s[9] = {cap, std::min(0.80, cap), 0.85, 0.85, 0.70, 0.75, 0.70, 0.85, 0.75};
          std::copy_n(s, 9, surfaceSat);
        } else {
          baseSurface = palette[0];
          double s[9] = {0.90, 0.80, 0.85, 0.85, 0.80, 0.75, 0.70, 0.85, 0.90};
          std::copy_n(s, 9, surfaceSat);
        }
      } else if (style == HslStyle::Soft) {
        baseSurface = fromHsl(primary_h, std::min(primary_s, 0.22), 0.5);
        double s[9] = {0.16, 0.18, 0.12, 0.14, 0.16, 0.18, 0.20, 0.14, 0.20};
        std::copy_n(s, 9, surfaceSat);
      } else {
        baseSurface = dark ? fromHsl(primary_h, 0.08, 0.5) : primary;
        std::fill_n(surfaceSat, 9, 0.08);
      }

      const std::array<double, 9> surfaceL = dark
          ? std::array<double, 9>{0.12, 0.16, 0.06, 0.14, 0.16, 0.20, 0.24, 0.08, 0.24}
          : std::array<double, 9>{0.90, 0.78, 0.96, 0.88, 0.86, 0.84, 0.80, 0.82, 0.95};
      colors.surface = adjustSurface(baseSurface, surfaceSat[0], surfaceL[0]);
      colors.surface_variant = adjustSurface(baseSurface, surfaceSat[1], surfaceL[1]);
      colors.surface_container_lowest = adjustSurface(baseSurface, surfaceSat[2], surfaceL[2]);
      colors.surface_container_low = adjustSurface(baseSurface, surfaceSat[3], surfaceL[3]);
      colors.surface_container = adjustSurface(baseSurface, surfaceSat[4], surfaceL[4]);
      colors.surface_container_high = adjustSurface(baseSurface, surfaceSat[5], surfaceL[5]);
      colors.surface_container_highest = adjustSurface(baseSurface, surfaceSat[6], surfaceL[6]);
      colors.surface_dim = adjustSurface(baseSurface, surfaceSat[7], surfaceL[7]);
      colors.surface_bright = adjustSurface(baseSurface, surfaceSat[8], surfaceL[8]);

      const auto [text_h, surface_s, _tl] = (style == HslStyle::Normal ? palette[0] : primary).toHsl();
      (void)_tl;
      const double onSurfS = style == HslStyle::Normal ? 0.05 : (style == HslStyle::Soft ? 0.04 : 0.03);
      const double onSurfVarS = style == HslStyle::Muted ? 0.03 : 0.05;
      colors.on_surface = ensureContrast(fromHsl(text_h, onSurfS, dark ? 0.95 : 0.10), colors.surface, 4.5);
      colors.on_surface_variant =
          ensureContrast(fromHsl(text_h, onSurfVarS, dark ? 0.70 : 0.35), colors.surface_variant, 4.5);

      const double fgS = dark ? (style == HslStyle::Normal ? 0.20 : (style == HslStyle::Soft ? 0.12 : 0.10))
                              : (style == HslStyle::Normal ? 0.10 : (style == HslStyle::Soft ? 0.08 : 0.05));
      const Color accentFg = fromHsl(text_h, fgS, dark ? 0.12 : 0.98);
      colors.on_primary = ensureContrast(accentFg, colors.primary_adjusted, 4.5);
      colors.on_secondary = ensureContrast(accentFg, colors.secondary_adjusted, 4.5);
      colors.on_tertiary = ensureContrast(accentFg, colors.tertiary_adjusted, 4.5);
      colors.on_error = ensureContrast(accentFg, colors.error, 4.5);

      const double onContL = dark ? 0.90 : 0.15;
      const int onContDir = dark ? 1 : -1;
      auto onContSat = [&](double s, double softCap, bool isPrimary) {
        if (style == HslStyle::Normal) {
          return s;
        }
        if (style == HslStyle::Soft) {
          return isPrimary ? 0.20 : std::min(s, softCap);
        }
        return 0.05;
      };
      colors.on_primary_container = ensureContrast(
          fromHsl(primary_h, onContSat(primary_s, 0.20, true), onContL), colors.primary_container, 4.5, onContDir
      );
      colors.on_secondary_container = ensureContrast(
          fromHsl(sec_h, onContSat(sec_s, 0.20, false), onContL), colors.secondary_container, 4.5, onContDir
      );
      colors.on_tertiary_container = ensureContrast(
          fromHsl(ter_h, onContSat(ter_s, 0.20, false), onContL), colors.tertiary_container, 4.5, onContDir
      );
      colors.on_error_container = ensureContrast(
          fromHsl(err_h, onContSat(err_s, 0.25, false), onContL), colors.error_container, 4.5, onContDir
      );

      auto makeFixed = [&](const Color& base) {
        const auto [h, s, l] = base.toHsl();
        (void)l;
        const double s1 = style == HslStyle::Normal ? std::max(s, 0.70)
            : style == HslStyle::Soft               ? std::clamp(s, 0.30, 0.55)
                                                    : std::min(s, 0.15);
        const double s2 = style == HslStyle::Normal ? std::max(s, 0.65)
            : style == HslStyle::Soft               ? std::clamp(s, 0.26, 0.48)
                                                    : std::min(s, 0.15);
        return std::pair<Color, Color>{fromHsl(h, s1, dark ? 0.85 : 0.40), fromHsl(h, s2, dark ? 0.75 : 0.30)};
      };
      std::tie(colors.primary_fixed, colors.primary_fixed_dim) = makeFixed(colors.primary_adjusted);
      std::tie(colors.secondary_fixed, colors.secondary_fixed_dim) = makeFixed(colors.secondary_adjusted);
      std::tie(colors.tertiary_fixed, colors.tertiary_fixed_dim) = makeFixed(colors.tertiary_adjusted);

      const double onFixedS = style == HslStyle::Normal ? 0.15 : (style == HslStyle::Soft ? 0.10 : 0.05);
      const double onFixedL = dark ? 0.15 : 0.90;
      const double onFixedVarL = dark ? 0.20 : 0.85;
      colors.on_primary_fixed = ensureContrast(fromHsl(primary_h, onFixedS, onFixedL), colors.primary_fixed, 4.5);
      colors.on_primary_fixed_variant =
          ensureContrast(fromHsl(primary_h, onFixedS, onFixedVarL), colors.primary_fixed_dim, 4.5);
      colors.on_secondary_fixed = ensureContrast(fromHsl(sec_h, onFixedS, onFixedL), colors.secondary_fixed, 4.5);
      colors.on_secondary_fixed_variant =
          ensureContrast(fromHsl(sec_h, onFixedS, onFixedVarL), colors.secondary_fixed_dim, 4.5);
      colors.on_tertiary_fixed = ensureContrast(fromHsl(ter_h, onFixedS, onFixedL), colors.tertiary_fixed, 4.5);
      colors.on_tertiary_fixed_variant =
          ensureContrast(fromHsl(ter_h, onFixedS, onFixedVarL), colors.tertiary_fixed_dim, 4.5);

      if (dark) {
        if (style == HslStyle::Normal) {
          colors.outline = ensureContrast(adjustSurface(palette[0], 0.10, 0.30), colors.surface, 3.0);
          colors.outline_variant = ensureContrast(adjustSurface(palette[0], 0.10, 0.40), colors.surface, 3.0);
        } else {
          const double oS = style == HslStyle::Soft ? 0.10 : 0.05;
          const double ovS = style == HslStyle::Soft ? 0.12 : 0.05;
          colors.outline = ensureContrast(fromHsl(primary_h, oS, 0.30), colors.surface, 3.0);
          colors.outline_variant = ensureContrast(fromHsl(primary_h, ovS, 0.40), colors.surface, 3.0);
        }
        colors.shadow = colors.surface;
      } else {
        if (style == HslStyle::Normal) {
          colors.outline = ensureContrast(fromHsl(text_h, std::max(surface_s * 0.4, 0.25), 0.65), colors.surface, 3.0);
          colors.outline_variant =
              ensureContrast(fromHsl(text_h, std::max(surface_s * 0.3, 0.20), 0.75), colors.surface, 3.0);
          colors.shadow = fromHsl(text_h, std::max(surface_s * 0.3, 0.15), 0.80);
        } else {
          const double oS = style == HslStyle::Soft ? 0.12 : 0.05;
          const double ovS = style == HslStyle::Soft ? 0.10 : 0.05;
          colors.outline = ensureContrast(fromHsl(primary_h, oS, 0.65), colors.surface, 3.0);
          colors.outline_variant = ensureContrast(fromHsl(primary_h, ovS, 0.75), colors.surface, 3.0);
          colors.shadow = fromHsl(primary_h, ovS, 0.80);
        }
      }

      const double invSurfS = style == HslStyle::Normal ? 0.08 : 0.05;
      const double invOnSurfS = style == HslStyle::Normal ? 0.05 : (style == HslStyle::Soft ? 0.04 : 0.03);
      const double invPrimS = style == HslStyle::Normal ? std::max(primary_s * 0.8, 0.5)
          : style == HslStyle::Soft                     ? std::clamp(primary_s * 0.65, 0.25, 0.45)
                                                        : std::min(primary_s * 0.5, 0.15);
      colors.inverse_surface = fromHsl(text_h, invSurfS, dark ? 0.90 : 0.15);
      colors.inverse_on_surface = fromHsl(text_h, invOnSurfS, dark ? 0.15 : 0.90);
      colors.inverse_primary = fromHsl(primary_h, invPrimS, dark ? 0.40 : 0.70);

      return colors.tokens();
    }

  } // namespace

  GeneratedPalette generateCustom(const std::vector<uint8_t>& rgb112, Scheme scheme) {
    const auto palette = extractPalette(rgb112, scheme, 5);
    const HslStyle style = scheme == Scheme::Soft ? HslStyle::Soft
        : scheme == Scheme::Muted                 ? HslStyle::Muted
                                                  : HslStyle::Normal;
    GeneratedPalette out;
    out.dark = generateHslScheme(palette, style, true);
    out.light = generateHslScheme(palette, style, false);
    if (!palette.empty()) {
      out.dark["source_color"] = palette[0].toArgb();
      out.light["source_color"] = palette[0].toArgb();
    }
    setGeneratedHoverTokens(out);
    synthesizeTerminalPaletteTokens(out);
    return out;
  }

} // namespace noctalia::theme
