// clang-format off
// GDI+ needs the Windows types declared by windows.h.
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
// clang-format on

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Camera.h"
#include "consta.h"

#define TINYOBJLOADER_DISABLE_FAST_FLOAT
#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

#pragma comment(lib, "gdiplus.lib")

namespace {
struct Vertex {
  Vec3 position;
  Vec3 normal;
};

struct Mesh {
  std::vector<Vertex> vertices;
  std::vector<std::size_t> indices;

  static std::optional<Mesh> LoadObj(const std::string& path);
};

Vec3 ReadVec3(const std::vector<tinyobj::real_t>& values, int index) {
  const auto offset = static_cast<std::size_t>(index) * 3;
  return {values[offset], values[offset + 1], values[offset + 2]};
}

std::optional<Mesh> Mesh::LoadObj(const std::string& path) {
  tinyobj::ObjReaderConfig config;
  config.triangulate = true;

  tinyobj::ObjReader reader;
  if (!reader.ParseFromFile(path, config)) {
    std::cerr << "Failed to load " << path << '\n'
              << reader.Warning() << reader.Error() << '\n';
    return std::nullopt;
  }

  const auto& attributes = reader.GetAttrib();
  Mesh mesh;
  std::map<std::pair<int, int>, std::size_t> vertexIndices;

  for (const auto& shape : reader.GetShapes()) {
    for (const auto& corner : shape.mesh.indices) {
      const auto key = std::make_pair(corner.vertex_index, corner.normal_index);
      const auto [entry, inserted] =
          vertexIndices.try_emplace(key, mesh.vertices.size());

      if (inserted) {
        const Vec3 position =
            ReadVec3(attributes.vertices, corner.vertex_index);
        const Vec3 normal =
            corner.normal_index >= 0
                ? ReadVec3(attributes.normals, corner.normal_index)
                : Vec3{};
        mesh.vertices.push_back({position, normal});
      }

      mesh.indices.push_back(entry->second);
    }
  }

  if (mesh.indices.empty()) {
    std::cerr << "No triangles in " << path << '\n';
    return std::nullopt;
  }
  return mesh;
}

struct PhongLighting {
  Vec3 lightPosition;
  Vec3 cameraPosition;
};

float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 Normalize(Vec3 vector) {
  const float length = std::sqrt(Dot(vector, vector));
  if (!(length > 0.0f)) {
    return {};
  }
  return {vector.x / length, vector.y / length, vector.z / length};
}

Rgb ShadePhong(Vec3 position, Vec3 normal, Rgb color,
               const PhongLighting& lighting) {
  const Vec3 n = Normalize(normal);
  const Vec3 toLight = Normalize({lighting.lightPosition.x - position.x,
                                  lighting.lightPosition.y - position.y,
                                  lighting.lightPosition.z - position.z});
  const Vec3 toCamera = Normalize({lighting.cameraPosition.x - position.x,
                                   lighting.cameraPosition.y - position.y,
                                   lighting.cameraPosition.z - position.z});

  const float diffuse = std::max(Dot(n, toLight), 0.0f);
  float specular = 0.0f;
  if (diffuse > 0.0f) {
    const Vec3 reflected{2.0f * diffuse * n.x - toLight.x,
                         2.0f * diffuse * n.y - toLight.y,
                         2.0f * diffuse * n.z - toLight.z};
    specular = std::pow(std::clamp(Dot(reflected, toCamera), 0.0f, 1.0f),
                        config::shininess);
  }

  const float surfaceLight =
      config::ambientStrength + config::diffuseStrength * diffuse;
  const float highlight = 255.0f * config::specularStrength * specular;
  const auto shadeChannel = [surfaceLight, highlight](unsigned char channel) {
    return static_cast<unsigned char>(
        std::clamp(channel * surfaceLight + highlight, 0.0f, 255.0f));
  };
  return {shadeChannel(color.r), shadeChannel(color.g), shadeChannel(color.b)};
}

struct Vec2 {
  float x;
  float y;
};

struct ScreenVertex {
  Vec2 position;
  float depth;  // NDC z
  float inverseW;
  Vec3 worldPosition;
  Vec3 worldNormal;
};

float Edge(Vec2 a, Vec2 b, Vec2 point) {
  const Vec2 ab{b.x - a.x, b.y - a.y};
  const Vec2 ap{point.x - a.x, point.y - a.y};
  return ab.x * ap.y - ab.y * ap.x;
}

struct BarycentricWeights {
  float a;
  float b;
  float c;

  bool IsInside() const { return a >= 0.0f && b >= 0.0f && c >= 0.0f; }
};

BarycentricWeights GetWeights(Vec2 a, Vec2 b, Vec2 c, Vec2 point, float area) {
  return {Edge(b, c, point) / area, Edge(c, a, point) / area,
          Edge(a, b, point) / area};
}

Vec3 Interpolate(Vec3 a, Vec3 b, Vec3 c, BarycentricWeights weights) {
  return {weights.a * a.x + weights.b * b.x + weights.c * c.x,
          weights.a * a.y + weights.b * b.y + weights.c * c.y,
          weights.a * a.z + weights.b * b.z + weights.c * c.z};
}

Vec2 NdcToScreen(const Vec3& ndc) {
  const float x = (ndc.x + 1.0f) * 0.5f * config::imageWidth;
  const float y = (1.0f - ndc.y) * 0.5f * config::imageHeight;
  return {x, y};
}

struct Fragment {
  float depth = std::numeric_limits<float>::infinity();
  Vec3 position{};
  Vec3 normal{};
};

void RasterizeTriangle(ScreenVertex vertexA, ScreenVertex vertexB,
                       ScreenVertex vertexC, std::span<Fragment> fragments) {
  const Vec2 a = vertexA.position;
  const Vec2 b = vertexB.position;
  const Vec2 c = vertexC.position;
  const float area = Edge(a, b, c);
  if (area == 0.0f || !std::isfinite(area)) {
    return;
  }

  const int xBegin =
      static_cast<int>(std::clamp(std::floor(std::min({a.x, b.x, c.x})), 0.0f,
                                  static_cast<float>(config::imageWidth)));
  const int xEnd =
      static_cast<int>(std::clamp(std::ceil(std::max({a.x, b.x, c.x})), 0.0f,
                                  static_cast<float>(config::imageWidth)));
  const int yBegin =
      static_cast<int>(std::clamp(std::floor(std::min({a.y, b.y, c.y})), 0.0f,
                                  static_cast<float>(config::imageHeight)));
  const int yEnd =
      static_cast<int>(std::clamp(std::ceil(std::max({a.y, b.y, c.y})), 0.0f,
                                  static_cast<float>(config::imageHeight)));

  for (int y = yBegin; y < yEnd; ++y) {
    for (int x = xBegin; x < xEnd; ++x) {
      const Vec2 center{x + 0.5f, y + 0.5f};
      const auto weights = GetWeights(a, b, c, center, area);
      if (!weights.IsInside()) {
        continue;
      }

      const float depth = weights.a * vertexA.depth +
                          weights.b * vertexB.depth + weights.c * vertexC.depth;
      const std::size_t index =
          static_cast<std::size_t>(y) * config::imageWidth + x;
      if (depth >= 0.0f && depth <= 1.0f && depth < fragments[index].depth) {
        // World-space attributes need perspective-correct weights.
        const float aOverW = weights.a * vertexA.inverseW;
        const float bOverW = weights.b * vertexB.inverseW;
        const float cOverW = weights.c * vertexC.inverseW;
        const float sum = aOverW + bOverW + cOverW;
        const BarycentricWeights corrected{aOverW / sum, bOverW / sum,
                                           cOverW / sum};
        const Vec3 position =
            Interpolate(vertexA.worldPosition, vertexB.worldPosition,
                        vertexC.worldPosition, corrected);
        const Vec3 normal =
            Interpolate(vertexA.worldNormal, vertexB.worldNormal,
                        vertexC.worldNormal, corrected);

        fragments[index] = {depth, position, normal};
      }
    }
  }
}

std::optional<ScreenVertex> ProjectVertex(const Vertex& vertex,
                                          const Mat4& view,
                                          const Mat4& projection) {
  const Vec3 point = view.TransformPoint(vertex.position);
  const Vec4 clip = projection * Vec4{point.x, point.y, point.z, 1.0f};
  if (clip.w <= 0.0f) {
    return std::nullopt;
  }

  const Vec3 ndc{clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
  const Vec2 screen = NdcToScreen(ndc);
  if (!std::isfinite(screen.x) || !std::isfinite(screen.y)) {
    return std::nullopt;
  }
  return ScreenVertex{screen, ndc.z, 1.0f / clip.w, vertex.position,
                      vertex.normal};
}

std::vector<std::optional<ScreenVertex>> ProjectVertices(
    std::span<const Vertex> vertices, const Mat4& view,
    const Mat4& projection) {
  std::vector<std::optional<ScreenVertex>> projected;
  projected.reserve(vertices.size());
  for (const Vertex& vertex : vertices) {
    projected.push_back(ProjectVertex(vertex, view, projection));
  }

  return projected;
}

std::vector<Fragment> RasterizeTriangles(
    std::span<const std::size_t> indices,
    std::span<const std::optional<ScreenVertex>> projected) {
  std::vector<Fragment> fragments(config::imageWidth * config::imageHeight);
  for (std::size_t first = 0; first + 2 < indices.size(); first += 3) {
    const auto& a = projected[indices[first]];
    const auto& b = projected[indices[first + 1]];
    const auto& c = projected[indices[first + 2]];
    if (a && b && c) {
      RasterizeTriangle(*a, *b, *c, fragments);
    }
  }
  return fragments;
}

std::vector<Rgb> ShadeFragments(std::span<const Fragment> fragments,
                                const PhongLighting& lighting) {
  std::vector<Rgb> pixels(fragments.size(), config::backgroundColor);
  for (std::size_t index = 0; index < fragments.size(); ++index) {
    const auto& fragment = fragments[index];
    if (std::isfinite(fragment.depth)) {
      pixels[index] = ShadePhong(fragment.position, fragment.normal,
                                 config::modelColor, lighting);
    }
  }
  return pixels;
}
bool SaveRenderedImage(const std::filesystem::path& modelPath,
                       std::span<const Rgb> pixels) {
  const std::filesystem::path outputDir(config::outputDirectory);
  std::error_code directoryError;
  std::filesystem::create_directories(outputDir, directoryError);
  if (directoryError) {
    std::cerr << "Failed to create " << outputDir << ": "
              << directoryError.message() << '\n';
    return false;
  }

  auto outputPath = outputDir / modelPath.filename();
  outputPath.replace_extension(L".png");
  std::vector<std::uint32_t> argb;
  argb.reserve(pixels.size());
  for (const Rgb& pixel : pixels) {
    argb.push_back(0xFF000000u | (std::uint32_t{pixel.r} << 16) |
                   (std::uint32_t{pixel.g} << 8) | std::uint32_t{pixel.b});
  }

  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR token{};
  if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
    std::wcerr << L"Failed to write " << outputPath << L'\n';
    return false;
  }

  constexpr CLSID pngEncoder{0x557cf406,
                             0x1a04,
                             0x11d3,
                             {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
  Gdiplus::Status status;
  {
    Gdiplus::Bitmap image(config::imageWidth, config::imageHeight,
                          config::imageWidth * sizeof(std::uint32_t),
                          PixelFormat32bppARGB,
                          reinterpret_cast<BYTE*>(argb.data()));
    status = image.Save(outputPath.c_str(), &pngEncoder, nullptr);
  }
  Gdiplus::GdiplusShutdown(token);
  if (status != Gdiplus::Ok) {
    std::wcerr << L"Failed to write " << outputPath << L'\n';
    return false;
  }
  std::wcout << L"Saved " << outputPath << L'\n';

  return true;
}

}  // namespace

int main(int argc, char* argv[]) {
  const std::string path =
      argc > 1 ? argv[1]
               : (std::filesystem::path(config::assetsDirectory) /
                  config::defaultModel)
                     .string();
  const auto mesh = Mesh::LoadObj(path);
  if (!mesh) {
    return 1;
  }

  const Camera camera(config::cameraPosition, config::cameraTarget,
                      config::worldUp);
  const Mat4 view = camera.GetViewMatrix();
  const float aspect =
      static_cast<float>(config::imageWidth) / config::imageHeight;
  const Mat4 projection = camera.GetProjectionMatrix(
      config::verticalFovRadians, aspect, config::nearPlane, config::farPlane);

  const auto projected = ProjectVertices(mesh->vertices, view, projection);
  const auto fragments = RasterizeTriangles(mesh->indices, projected);

  const PhongLighting lighting{config::lightPosition, config::cameraPosition};
  const auto pixels = ShadeFragments(fragments, lighting);

  return SaveRenderedImage(path, pixels) ? 0 : 1;
}
