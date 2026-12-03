#include "render/renderer.h"

#include <algorithm>
#include <cmath>

#include <rlgl.h>

namespace g6 {

namespace {

constexpr float LIGHT_X = 0.43f;
constexpr float LIGHT_Y = 0.80f;
constexpr float LIGHT_Z = 0.42f;

// The desktop renderer uses GLSL 330. Android and any OpenGL ES target get
// the ES 2.0 equivalent (GLSL ES 100) so the same fog/window shader compiles.
#if defined(PLATFORM_ANDROID) || defined(GRAPHICS_API_OPENGL_ES2)
const char* VERTEX_SHADER =
    "#version 100\n"
    "attribute vec3 vertexPosition;\n"
    "attribute vec2 vertexTexCoord;\n"
    "attribute vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "varying mediump vec4 fragColor;\n"
    "varying mediump vec2 fragUV;\n"
    "varying mediump vec3 fragWorld;\n"
    "void main() {\n"
    "  fragWorld = vertexPosition;\n"
    "  fragUV = vertexTexCoord;\n"
    "  fragColor = vertexColor;\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

const char* FRAGMENT_SHADER =
    "#version 100\n"
    "precision mediump float;\n"
    "varying mediump vec4 fragColor;\n"
    "varying mediump vec2 fragUV;\n"
    "varying mediump vec3 fragWorld;\n"
    "uniform vec3 fogColor;\n"
    "uniform vec2 fogRange;\n"
    "uniform vec3 eyePos;\n"
    "void main() {\n"
    "  vec3 c = fragColor.rgb;\n"
    "  if (fragUV.x > 0.5) {\n"
    "    float h = fragWorld.y;\n"
    "    float band = fract(h * 0.33);\n"
    "    float col = fract((fragWorld.x * 0.78 + fragWorld.z * 0.62) * 0.62);\n"
    "    float win = step(0.18, band) * step(band, 0.62) * step(0.22, col) * step(col, 0.78);\n"
    "    vec3 lit = vec3(0.30, 0.38, 0.47) * (0.65 + 0.35 * sin(h * 0.35));\n"
    "    c = mix(c, lit, win * 0.55);\n"
    "  }\n"
    "  float d = length(fragWorld - eyePos);\n"
    "  float f = clamp((d - fogRange.x) / (fogRange.y - fogRange.x), 0.0, 1.0);\n"
    "  gl_FragColor = vec4(mix(c, fogColor, f), 1.0);\n"
    "}\n";
#else
const char* VERTEX_SHADER =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "out vec4 fragColor;\n"
    "out vec2 fragUV;\n"
    "out vec3 fragWorld;\n"
    "void main() {\n"
    // Mesh vertices are already in world space; avoid an unset model uniform.
    "  fragWorld = vertexPosition;\n"
    "  fragUV = vertexTexCoord;\n"
    "  fragColor = vertexColor;\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

const char* FRAGMENT_SHADER =
    "#version 330\n"
    "in vec4 fragColor;\n"
    "in vec2 fragUV;\n"
    "in vec3 fragWorld;\n"
    "uniform vec3 fogColor;\n"
    "uniform vec2 fogRange;\n"
    "uniform vec3 eyePos;\n"
    "out vec4 finalColor;\n"
    "void main() {\n"
    "  vec3 c = fragColor.rgb;\n"
    "  if (fragUV.x > 0.5) {\n"
    "    float h = fragWorld.y;\n"
    "    float band = fract(h * 0.33);\n"
    "    float col = fract((fragWorld.x * 0.78 + fragWorld.z * 0.62) * 0.62);\n"
    "    float win = step(0.18, band) * step(band, 0.62) * step(0.22, col) * step(col, 0.78);\n"
    "    vec3 lit = vec3(0.30, 0.38, 0.47) * (0.65 + 0.35 * sin(h * 0.35));\n"
    "    c = mix(c, lit, win * 0.55);\n"
    "  }\n"
    "  float d = length(fragWorld - eyePos);\n"
    "  float f = clamp((d - fogRange.x) / (fogRange.y - fogRange.x), 0.0, 1.0);\n"
    "  finalColor = vec4(mix(c, fogColor, f), 1.0);\n"
    "}\n";
#endif

struct VtxFace {
  float a[3];
  float b[3];
  float c[3];
  float d[3];
  float n[3];
};

const VtxFace FACES[6] = {
    {{1, -1, -1}, {1, -1, 1}, {1, 1, 1}, {1, 1, -1}, {1, 0, 0}},
    {{-1, -1, 1}, {-1, -1, -1}, {-1, 1, -1}, {-1, 1, 1}, {-1, 0, 0}},
    {{-1, 1, -1}, {1, 1, -1}, {1, 1, 1}, {-1, 1, 1}, {0, 1, 0}},
    {{-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {-1, -1, -1}, {0, -1, 0}},
    {{1, -1, 1}, {-1, -1, 1}, {-1, 1, 1}, {1, 1, 1}, {0, 0, 1}},
    {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {0, 0, -1}},
};

}  // namespace

Renderer::Renderer() = default;

Renderer::~Renderer() { shutdown(); }

void Renderer::init() {
  if (initialized_) return;
  initialized_ = true;

  shader_ = LoadShaderFromMemory(VERTEX_SHADER, FRAGMENT_SHADER);
  useShader_ = (shader_.id != 0);
  if (useShader_) {
    uFogColor_ = GetShaderLocation(shader_, "fogColor");
    uFogRange_ = GetShaderLocation(shader_, "fogRange");
    uEye_ = GetShaderLocation(shader_, "eyePos");
  }

  material_ = LoadMaterialDefault();
  if (useShader_) material_.shader = shader_;
}

void Renderer::shutdown() {
  unloadChunkMeshes();
  if (dynReady_) {
    UnloadMesh(dynMesh_);
    dynMesh_ = Mesh{};
    dynReady_ = false;
  }
  if (useShader_) {
    UnloadShader(shader_);
    shader_ = Shader{};
    useShader_ = false;
  }
  dynBoxes_.clear();
  initialized_ = false;
}

void Renderer::unloadChunkMeshes() {
  for (auto& kv : chunkMeshes_) {
    if (kv.second.ready) UnloadMesh(kv.second.mesh);
  }
  chunkMeshes_.clear();
}

Mesh Renderer::buildMesh(const std::vector<VisBox>& boxes) const {
  Mesh mesh{};
  if (boxes.empty()) return mesh;

  // A wheel is a disc of many triangles, so the buffer is sized per shape.
  constexpr int WHEEL_SEGS = 14;
  int vcount = 0;
  for (const VisBox& b : boxes) vcount += (b.style == WHEEL_STYLE) ? WHEEL_SEGS * 12 : 36;
  mesh.vertexCount = vcount;
  mesh.triangleCount = (int)boxes.size() * 12;
  mesh.vertices = (float*)MemAlloc((size_t)vcount * 3 * sizeof(float));
  mesh.texcoords = (float*)MemAlloc((size_t)vcount * 2 * sizeof(float));
  mesh.colors = (unsigned char*)MemAlloc((size_t)vcount * 4 * sizeof(unsigned char));
  if (!mesh.vertices || !mesh.texcoords || !mesh.colors) {
    if (mesh.vertices) MemFree(mesh.vertices);
    if (mesh.texcoords) MemFree(mesh.texcoords);
    if (mesh.colors) MemFree(mesh.colors);
    mesh = Mesh{};
    return mesh;
  }

  int vi = 0;
  auto put = [&](float x, float y, float z, float u, float v, Color c) {
    mesh.vertices[vi * 3 + 0] = x;
    mesh.vertices[vi * 3 + 1] = y;
    mesh.vertices[vi * 3 + 2] = z;
    mesh.texcoords[vi * 2 + 0] = u;
    mesh.texcoords[vi * 2 + 1] = v;
    mesh.colors[vi * 4 + 0] = c.r;
    mesh.colors[vi * 4 + 1] = c.g;
    mesh.colors[vi * 4 + 2] = c.b;
    mesh.colors[vi * 4 + 3] = 255;
    vi++;
  };

  float ll = std::sqrt(LIGHT_X * LIGHT_X + LIGHT_Y * LIGHT_Y + LIGHT_Z * LIGHT_Z);
  float lx = LIGHT_X / ll, ly = LIGHT_Y / ll, lz = LIGHT_Z / ll;

  for (const VisBox& b : boxes) {
    if (!std::isfinite(b.center.x) || !std::isfinite(b.center.y) || !std::isfinite(b.center.z)) continue;
    if (!std::isfinite(b.dims.x) || !std::isfinite(b.dims.y) || !std::isfinite(b.dims.z)) continue;
    if (b.dims.x <= 0.0f || b.dims.y <= 0.0f || b.dims.z <= 0.0f) continue;

    float hw = b.dims.x * 0.5f, hh = b.dims.y * 0.5f, hd = b.dims.z * 0.5f;
    auto world = [&](const float p[3], float& ox, float& oy, float& oz) {
      float x = p[0] * hw, y = p[1] * hh, z = p[2] * hd;
      float rx, ry, rz;
      rotateBoxVector(x, y, z, b.yaw, b.pitch, b.roll, rx, ry, rz);
      ox = b.center.x + rx;
      oy = b.center.y + ry;
      oz = b.center.z + rz;
    };

    if (b.style == WHEEL_STYLE) {
      // A round wheel: a cylinder along the box X axis, radius half the box height.
      auto toWorldPt = [&](const float* p, float* o) {
        float rx2, ry2, rz2;
        rotateBoxVector(p[0], p[1], p[2], b.yaw, b.pitch, b.roll, rx2, ry2, rz2);
        o[0] = b.center.x + rx2;
        o[1] = b.center.y + ry2;
        o[2] = b.center.z + rz2;
      };
      auto wheelColor = [&](const float* n) {
        float wn[3];
        rotateBoxVector(n[0], n[1], n[2], b.yaw, b.pitch, b.roll, wn[0], wn[1], wn[2]);
        float ndl = std::max(0.0f, wn[0] * lx + wn[1] * ly + wn[2] * lz);
        float shade = 0.60f + 0.40f * ndl;
        Color c;
        c.r = (unsigned char)clampi((int)std::round(clampf(b.color.r * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
        c.g = (unsigned char)clampi((int)std::round(clampf(b.color.g * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
        c.b = (unsigned char)clampi((int)std::round(clampf(b.color.b * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
        c.a = 255;
        return c;
      };
      // One triangle, wound so its front faces outward whichever order it was written in.
      auto tri = [&](const float* A, const float* B, const float* C, const float* N) {
        if (vi + 3 > vcount) return;
        float a[3], bb[3], cc[3], nw[3];
        toWorldPt(A, a);
        toWorldPt(B, bb);
        toWorldPt(C, cc);
        rotateBoxVector(N[0], N[1], N[2], b.yaw, b.pitch, b.roll, nw[0], nw[1], nw[2]);
        float ux = bb[0] - a[0], uy = bb[1] - a[1], uz = bb[2] - a[2];
        float vx = cc[0] - a[0], vy = cc[1] - a[1], vz = cc[2] - a[2];
        float cx3 = uy * vz - uz * vy, cy3 = uz * vx - ux * vz, cz3 = ux * vy - uy * vx;
        const float* P2 = bb;
        const float* P3 = cc;
        if (cx3 * nw[0] + cy3 * nw[1] + cz3 * nw[2] < 0.0f) {
          P2 = cc;
          P3 = bb;
        }
        Color col = wheelColor(N);
        put(a[0], a[1], a[2], 0.0f, 0.0f, col);
        put(P2[0], P2[1], P2[2], 0.0f, 0.0f, col);
        put(P3[0], P3[1], P3[2], 0.0f, 0.0f, col);
      };
      for (int k = 0; k < WHEEL_SEGS; k++) {
        float a0 = 6.2831853f * k / WHEEL_SEGS, a1 = 6.2831853f * (k + 1) / WHEEL_SEGS;
        float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        float am = (a0 + a1) * 0.5f;
        float nSide[3] = {0.0f, std::cos(am), std::sin(am)};
        float pa[3] = {-hw, c0 * hh, s0 * hd}, pb[3] = {hw, c0 * hh, s0 * hd};
        float pc[3] = {hw, c1 * hh, s1 * hd}, pd[3] = {-hw, c1 * hh, s1 * hd};
        tri(pa, pb, pc, nSide);
        tri(pa, pc, pd, nSide);
        float nPos[3] = {1.0f, 0.0f, 0.0f}, nNeg[3] = {-1.0f, 0.0f, 0.0f};
        float centrePos[3] = {hw, 0.0f, 0.0f}, centreNeg[3] = {-hw, 0.0f, 0.0f};
        float rimPosA[3] = {hw, c0 * hh, s0 * hd}, rimPosB[3] = {hw, c1 * hh, s1 * hd};
        float rimNegA[3] = {-hw, c0 * hh, s0 * hd}, rimNegB[3] = {-hw, c1 * hh, s1 * hd};
        tri(centrePos, rimPosA, rimPosB, nPos);
        tri(centreNeg, rimNegA, rimNegB, nNeg);
      }
      continue;
    }

    for (const VtxFace& f : FACES) {
      // Only mark vertical building faces for the procedural window facade.
      float facadeStyle = (b.style > 0 && f.n[1] == 0.0f) ? 1.0f : 0.0f;
      float nx, ny, nz;
      rotateBoxVector(f.n[0], f.n[1], f.n[2], b.yaw, b.pitch, b.roll, nx, ny, nz);
      float ndl = std::max(0.0f, nx * lx + ny * ly + nz * lz);
      float shade = 0.60f + 0.40f * ndl;
      Color c;
      c.r = (unsigned char)clampi((int)std::round(clampf(b.color.r * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
      c.g = (unsigned char)clampi((int)std::round(clampf(b.color.g * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
      c.b = (unsigned char)clampi((int)std::round(clampf(b.color.b * shade, 0.0f, 1.0f) * 255.0f), 0, 255);
      c.a = 255;
      if (vi + 6 > vcount) break;

      float ax, ay, az, bx, by, bz, cx2, cy2, cz2, dx, dy, dz;
      world(f.a, ax, ay, az);
      world(f.b, bx, by, bz);
      world(f.c, cx2, cy2, cz2);
      world(f.d, dx, dy, dz);
      // The face table is inward-wound. Reverse each triangle so back-face
      // culling removes hidden box interiors and coplanar bottoms.
      put(ax, ay, az, facadeStyle, 0.0f, c);
      put(cx2, cy2, cz2, facadeStyle, 0.0f, c);
      put(bx, by, bz, facadeStyle, 0.0f, c);
      put(ax, ay, az, facadeStyle, 0.0f, c);
      put(dx, dy, dz, facadeStyle, 0.0f, c);
      put(cx2, cy2, cz2, facadeStyle, 0.0f, c);
    }
  }

  mesh.vertexCount = vi;
  mesh.triangleCount = vi / 3;
  return mesh;
}

void Renderer::applyFog(Game& game, Color sky) {
  if (!useShader_) return;
  float fog[3] = {sky.r / 255.0f, sky.g / 255.0f, sky.b / 255.0f};
  float range[2] = {150.0f, 430.0f};
  float eye[3] = {game.cam.eye.x, game.cam.eye.y, game.cam.eye.z};
  SetShaderValue(shader_, uFogColor_, fog, SHADER_UNIFORM_VEC3);
  SetShaderValue(shader_, uFogRange_, range, SHADER_UNIFORM_VEC2);
  SetShaderValue(shader_, uEye_, eye, SHADER_UNIFORM_VEC3);
}

void Renderer::syncChunks(const World& world) {
  for (const auto& kv : world.chunks()) {
    int64_t key = kv.first;
    auto it = chunkMeshes_.find(key);
    if (it == chunkMeshes_.end()) {
      ChunkMesh cm;
      cm.mesh = buildMesh(kv.second->visuals);
      if (cm.mesh.vertexCount > 0) {
        UploadMesh(&cm.mesh, false);
        cm.ready = true;
      }
      chunkMeshes_[key] = cm;
    }
  }
  for (auto it = chunkMeshes_.begin(); it != chunkMeshes_.end();) {
    if (world.chunks().find(it->first) == world.chunks().end()) {
      if (it->second.ready) UnloadMesh(it->second.mesh);
      it = chunkMeshes_.erase(it);
    } else {
      ++it;
    }
  }
}

void Renderer::draw(Game& game) {
  if (!initialized_) init();

  Color sky{163, 190, 214, 255};
  ClearBackground(sky);

  Camera3D camera{};
  camera.position = {game.cam.eye.x, game.cam.eye.y, game.cam.eye.z};
  camera.target = {game.cam.eye.x + game.cam.fwd.x * 20.0f,
                   game.cam.eye.y + game.cam.fwd.y * 20.0f,
                   game.cam.eye.z + game.cam.fwd.z * 20.0f};
  camera.up = {0.0f, 1.0f, 0.0f};
  camera.fovy = 55.0f;
  camera.projection = CAMERA_PERSPECTIVE;

  syncChunks(game.world);

  dynBoxes_.clear();
  dynBoxes_.reserve(1200);
  game.buildBoxes(dynBoxes_);

  if (dynReady_) {
    UnloadMesh(dynMesh_);
    dynMesh_ = Mesh{};
    dynReady_ = false;
  }
  dynMesh_ = buildMesh(dynBoxes_);
  if (dynMesh_.vertexCount > 0) {
    UploadMesh(&dynMesh_, false);
    dynReady_ = true;
  }

  BeginMode3D(camera);
  rlEnableBackfaceCulling();

  if (useShader_) {
    BeginShaderMode(shader_);
    applyFog(game, sky);
  }

  Matrix identity{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                  0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  for (auto& kv : chunkMeshes_) {
    if (kv.second.ready) DrawMesh(kv.second.mesh, material_, identity);
  }
  if (dynReady_) DrawMesh(dynMesh_, material_, identity);

  if (useShader_) EndShaderMode();
  rlEnableBackfaceCulling();
  EndMode3D();
}

}  // namespace g6
