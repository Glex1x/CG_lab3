#pragma once

#include <numbers>

#include "Camera.h"
struct Rgb {
  unsigned char r;
  unsigned char g;
  unsigned char b;
};

#define CG_LAB3_DEFAULT_MODEL "SusannaSmooth.obj"

namespace config {
inline constexpr char defaultModel[] = CG_LAB3_DEFAULT_MODEL;
inline constexpr char assetsDirectory[] = "assets";
inline constexpr wchar_t outputDirectory[] = L"outputs";

inline constexpr int imageWidth = 512;
inline constexpr int imageHeight = 512;
inline constexpr Rgb backgroundColor{25, 30, 42};
inline constexpr Rgb modelColor{63, 209, 157};

inline constexpr Vec3 cameraPosition{0, 0, 5};
inline constexpr Vec3 cameraTarget{0, 0, 0};
inline constexpr Vec3 worldUp{0, 1, 0};
inline constexpr float verticalFovRadians = std::numbers::pi_v<float> / 3.0f;
inline constexpr float nearPlane = 0.1f;
inline constexpr float farPlane = 100.0f;

inline constexpr Vec3 lightPosition{-3, 4, 5};
inline constexpr float ambientStrength = 0.20f;
inline constexpr float diffuseStrength = 0.75f;
inline constexpr float specularStrength = 0.45f;
inline constexpr float shininess = 32.0f;
} // namespace config
