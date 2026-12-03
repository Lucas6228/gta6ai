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

// The map is a square of MAP_HALF_CHUNKS chunks in each direction from the
// origin: 20 x 256 m, about 5.1 km across. Outside it is open ocean.
constexpr int MAP_HALF_CHUNKS = 10;
constexpr float MAP_HALF_SIZE = MAP_HALF_CHUNKS * CHUNK;

struct RectXZ {
  float x0 = 0, z0 = 0, x1 = 0, z1 = 0;
};

// A drawable axis-aligned box, rotated around Y. The renderer turns these into
// batched triangles. `style` 1 means "building wall with windows".
struct VisBox {
  Vec3 center;
  Vec3 dims;
  float yaw = 0.0f;
  float pitch = 0.0f;  // tilt forward and back, around the box X axis
  float roll = 0.0f;   // tilt side to side, around the box Z axis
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
  // The seed decides every street, building, and park. Changing it rebuilds the city.
  void setSeed(uint32_t seed);
  uint32_t seed() const { return seed_; }
  static bool inMap(float x, float z);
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
  uint32_t seed_ = 0x6A7A0001u;
};

}  // namespace g6
