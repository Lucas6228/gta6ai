#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "game/math.h"

namespace g6 {

constexpr float CELL = 64.0f;
constexpr float ROAD = 20.0f;
constexpr int CHUNK_CELLS = 4;
constexpr float CHUNK = CELL * CHUNK_CELLS;
constexpr int LOAD_R = 2;
constexpr float LANE = 4.4f;

struct RectXZ {
  float x0 = 0, z0 = 0, x1 = 0, z1 = 0;
};

// A drawable axis-aligned box, rotated around Y. The renderer turns these into
// batched triangles. `style` 1 means "building wall with windows".
struct VisBox {
  Vec3 center;
  Vec3 dims;
  float yaw = 0.0f;
  Col color;
  int style = 0;
};

struct Chunk {
  int cx = 0, cz = 0;
  std::vector<VisBox> visuals;
  std::vector<RectXZ> boxes;
};

class World {
 public:
  World();

  void updateChunks(float px, float pz);
  void forceChunksNow(float px, float pz);
  bool hitsBuilding(float x, float z, float r) const;
  Chunk* getChunk(int cx, int cz);
  const Chunk* getChunk(int cx, int cz) const;
  Chunk* ensureChunk(int cx, int cz);

  const std::unordered_map<int64_t, std::unique_ptr<Chunk>>& chunks() const { return chunks_; }
  int64_t lastChunkKey() const { return lastChunkKey_; }

  static int64_t chunkKey(int cx, int cz) {
    return ((int64_t)cx << 32) ^ (uint32_t)cz;
  }

 private:
  std::unique_ptr<Chunk> generateChunk(int cx, int cz) const;
  std::unordered_map<int64_t, std::unique_ptr<Chunk>> chunks_;
  int64_t lastChunkKey_ = INT64_MIN;
};

}  // namespace g6
