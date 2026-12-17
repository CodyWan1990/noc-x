#pragma once

#include <array>
#include <cmath>
#include <cstddef>

struct Vec2 {
  float x = 0.0F;
  float y = 0.0F;
};

struct Mat3 {
  // Column-major for direct upload to GLSL mat3.
  std::array<float, 9> m = {1.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 1.0F};

  static Mat3 identity() { return {}; }

  static Mat3 translation(float tx, float ty) {
    Mat3 out;
    out.m = {1.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, tx, ty, 1.0F};
    return out;
  }

  static Mat3 rotation(float radians) {
    const float cs = std::cos(radians);
    const float sn = std::sin(radians);
    Mat3 out;
    out.m = {cs, sn, 0.0F, -sn, cs, 0.0F, 0.0F, 0.0F, 1.0F};
    return out;
  }

  static Mat3 scale(float sx, float sy) {
    Mat3 out;
    out.m = {sx, 0.0F, 0.0F, 0.0F, sy, 0.0F, 0.0F, 0.0F, 1.0F};
    return out;
  }

  bool isTranslationOnly() const noexcept {
    return m[0] == 1.0F && m[1] == 0.0F && m[2] == 0.0F && m[3] == 0.0F && m[4] == 1.0F && m[5] == 0.0F
        && m[8] == 1.0F;
  }

  Mat3 translated(float tx, float ty) const noexcept {
    Mat3 out = *this;
    if (tx == 0.0F && ty == 0.0F) {
      return out;
    }
    if (isTranslationOnly()) {
      out.m[6] += tx;
      out.m[7] += ty;
      return out;
    }
    out.m[6] = m[0] * tx + m[3] * ty + m[6];
    out.m[7] = m[1] * tx + m[4] * ty + m[7];
    out.m[8] = m[2] * tx + m[5] * ty + m[8];
    return out;
  }

  Vec2 transformPoint(float x, float y) const {
    return {
        .x = m[0] * x + m[3] * y + m[6],
        .y = m[1] * x + m[4] * y + m[7],
    };
  }

  Vec2 inverseTransformPoint(float x, float y) const {
    if (isTranslationOnly()) {
      return {.x = x - m[6], .y = y - m[7]};
    }
    return inverse().transformPoint(x, y);
  }

  Mat3 operator*(const Mat3& other) const {
    Mat3 out;
    for (std::size_t col = 0; col < 3; ++col) {
      for (std::size_t row = 0; row < 3; ++row) {
        out.m[col * 3 + row] = m[0 * 3 + row] * other.m[col * 3 + 0]
            + m[1 * 3 + row] * other.m[col * 3 + 1]
            + m[2 * 3 + row] * other.m[col * 3 + 2];
      }
    }
    return out;
  }

  float determinant() const {
    return m[0] * (m[4] * m[8] - m[7] * m[5]) - m[3] * (m[1] * m[8] - m[7] * m[2]) + m[6] * (m[1] * m[5] - m[4] * m[2]);
  }

  Mat3 inverse() const {
    const float det = determinant();
    if (std::abs(det) <= 0.000001F) {
      return identity();
    }

    const float invDet = 1.0F / det;
    Mat3 out;
    out.m = {
        (m[4] * m[8] - m[7] * m[5]) * invDet, (m[7] * m[2] - m[1] * m[8]) * invDet,
        (m[1] * m[5] - m[4] * m[2]) * invDet, (m[6] * m[5] - m[3] * m[8]) * invDet,
        (m[0] * m[8] - m[6] * m[2]) * invDet, (m[3] * m[2] - m[0] * m[5]) * invDet,
        (m[3] * m[7] - m[6] * m[4]) * invDet, (m[6] * m[1] - m[0] * m[7]) * invDet,
        (m[0] * m[4] - m[3] * m[1]) * invDet,
    };
    return out;
  }
};
