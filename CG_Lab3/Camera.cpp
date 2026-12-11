#include "Camera.h"

#include <cmath>
#include <stdexcept>

namespace {
float Dot(const Vec3& a, const Vec3& b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 Cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vec3 Normalize(const Vec3& v, const char* error) {
  const float length = std::sqrt(Dot(v, v));
  if (!(length > 0.0f)) {
    throw std::invalid_argument(error);
  }
  return {v.x / length, v.y / length, v.z / length};
}
}  // namespace

Vec3 Mat4::TransformPoint(const Vec3& point) const {
  const Vec4 transformed = *this * Vec4{point.x, point.y, point.z, 1.0f};
  return {transformed.x, transformed.y, transformed.z};
}

Vec4 Mat4::operator*(const Vec4& vector) const {
  const auto multiplyRow = [&vector](const float (&row)[4]) {
    return row[0] * vector.x + row[1] * vector.y + row[2] * vector.z +
           row[3] * vector.w;
  };
  return {multiplyRow(m[0]), multiplyRow(m[1]), multiplyRow(m[2]),
          multiplyRow(m[3])};
}

Camera::Camera(Vec3 position, Vec3 target, Vec3 worldUp)
    : position_(position), target_(target), worldUp_(worldUp) {}

Mat4 Camera::GetViewMatrix() const {
  const Vec3 forward =
      Normalize({target_.x - position_.x, target_.y - position_.y,
                 target_.z - position_.z},
                "Camera position and target must differ.");
  const Vec3 right = Normalize(
      Cross(forward, worldUp_),
      "Camera up must be nonzero and nonparallel to the view direction.");
  const Vec3 up = Cross(right, forward);

  return {{{right.x, right.y, right.z, -Dot(right, position_)},
           {up.x, up.y, up.z, -Dot(up, position_)},
           {forward.x, forward.y, forward.z, -Dot(forward, position_)},
           {0.0f, 0.0f, 0.0f, 1.0f}}};
}

Mat4 Camera::GetProjectionMatrix(float fovYRadians, float aspect, float nearZ,
                                 float farZ) const {
  const float yScale = 1.0f / std::tan(fovYRadians * 0.5f);
  const float xScale = yScale / aspect;
  const float depthScale = farZ / (farZ - nearZ);

  return {{{xScale, 0.0f, 0.0f, 0.0f},
           {0.0f, yScale, 0.0f, 0.0f},
           {0.0f, 0.0f, depthScale, -nearZ * depthScale},
           {0.0f, 0.0f, 1.0f, 0.0f}}};
}
