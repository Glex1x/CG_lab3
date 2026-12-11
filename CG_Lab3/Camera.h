#pragma once

struct Vec3 {
  float x;
  float y;
  float z;
};

struct Vec4 {
  float x;
  float y;
  float z;
  float w;
};

struct Mat4 {
  float m[4][4];

  Vec3 TransformPoint(const Vec3 &point) const;
  Vec4 operator*(const Vec4 &vector) const;
};

class Camera {
public:
  Camera(Vec3 position, Vec3 target, Vec3 worldUp);

  Mat4 GetViewMatrix() const;
  Mat4 GetProjectionMatrix(float fovYRadians, float aspect, float nearZ,
                           float farZ) const;

private:
  Vec3 position_;
  Vec3 target_;
  Vec3 worldUp_;
};
