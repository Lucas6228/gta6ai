#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include <raylib.h>

#include "game/game.h"

namespace g6 {

class Renderer {
 public:
  Renderer();
  ~Renderer();

  void init();
  void shutdown();
  void draw(Game& game);

 private:
  struct ChunkMesh {
    Mesh mesh{};
    bool ready = false;
  };

  void syncChunks(const World& world);
  void unloadChunkMeshes();
  Mesh buildMesh(const std::vector<VisBox>& boxes) const;
  void applyFog(Game& game, Color sky);

  Shader shader_{};
  bool useShader_ = false;
  int uFogColor_ = -1;
  int uFogRange_ = -1;
  int uEye_ = -1;

  Material material_{};
  std::unordered_map<int64_t, ChunkMesh> chunkMeshes_;
  std::vector<VisBox> dynBoxes_;
  Mesh dynMesh_{};
  bool dynReady_ = false;
  bool initialized_ = false;
};

}  // namespace g6
