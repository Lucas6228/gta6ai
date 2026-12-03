#include "game/world.h"

#include <algorithm>
#include <cmath>

namespace g6 {

namespace {

const Col COL_ROAD{0.185f, 0.195f, 0.215f};
const Col COL_WATER{0.10f, 0.32f, 0.48f};
const Col COL_SAND{0.82f, 0.74f, 0.52f};
const Col COL_WALK{0.56f, 0.555f, 0.52f};
const Col COL_GRASS{0.20f, 0.36f, 0.18f};
const Col COL_LINE{0.80f, 0.70f, 0.28f};
const Col COL_POLE{0.24f, 0.26f, 0.28f};
const Col COL_LAMP{1.00f, 0.86f, 0.55f};
const Col COL_TRUNK{0.25f, 0.17f, 0.11f};
const Col COL_LEAF{0.14f, 0.32f, 0.13f};

const Col BUILDING_COLORS[] = {
    {0.62f, 0.56f, 0.47f}, {0.71f, 0.65f, 0.56f}, {0.52f, 0.56f, 0.58f},
    {0.60f, 0.49f, 0.42f}, {0.66f, 0.61f, 0.49f}, {0.47f, 0.50f, 0.46f},
    {0.73f, 0.67f, 0.59f}, {0.56f, 0.52f, 0.57f}, {0.68f, 0.58f, 0.50f},
};
constexpr int BUILDING_COLOR_COUNT = (int)(sizeof(BUILDING_COLORS) / sizeof(BUILDING_COLORS[0]));

inline void pushBox(std::vector<VisBox>& out, float x, float y, float z, float w, float h, float d,
                    const Col& c, float yaw = 0.0f, int style = 0) {
  VisBox b;
  b.center = {x, y + h * 0.5f, z};
  b.dims = {w, h, d};
  b.yaw = yaw;
  b.color = c;
  b.style = style;
  out.push_back(b);
}

// One sand plane along an edge of the map, for the strip lo..hi (in z for the east
// and west edges, in x for the north and south). The plane runs from the sea up to
// the flat land at the inner edge of the beach, so each chunk's strips meet end to
// end and the beach is one continuous slope.
inline void pushBeachStrip(std::vector<VisBox>& out, bool eastWest, float sign, float lo, float hi) {
  const float ang = std::atan(BEACH_SLOPE);
  // A tilted box covers less ground across the slope than its length, so it is
  // stretched along the slope until its footprint is exactly the beach width.
  const float across = BEACH_W / std::cos(ang);
  const float mid = MAP_HALF_SIZE - BEACH_W * 0.5f;
  VisBox b;
  b.color = COL_SAND;
  if (eastWest) {
    float cxp = sign * mid, cz = (lo + hi) * 0.5f;
    b.center = {cxp, World::groundHeight(cxp, cz) - 0.25f, cz};
    b.dims = {across, 0.5f, hi - lo};
    b.roll = sign > 0.0f ? -ang : ang;
  } else {
    float cx = (lo + hi) * 0.5f, czp = sign * mid;
    b.center = {cx, World::groundHeight(cx, czp) - 0.25f, czp};
    b.dims = {hi - lo, 0.5f, across};
    b.pitch = sign > 0.0f ? ang : -ang;
  }
  out.push_back(b);
}

// One small sand tile for a corner of the map, where the strips do not reach.
inline void pushBeachTile(std::vector<VisBox>& out, float x, float z, float size) {
  VisBox b;
  b.center = {x, World::groundHeight(x, z) - 0.25f, z};
  b.dims = {size, 0.5f, size};
  b.color = COL_SAND;
  const float ang = std::atan(BEACH_SLOPE);
  const float slopeLen = size / std::cos(ang);
  float ex = MAP_HALF_SIZE - std::abs(x), ez = MAP_HALF_SIZE - std::abs(z);
  if (ex < ez) {
    b.roll = x > 0.0f ? -ang : ang;
    b.dims.x = slopeLen;
  } else {
    b.pitch = z > 0.0f ? ang : -ang;
    b.dims.z = slopeLen;
  }
  out.push_back(b);
}

}  // namespace

World::World() = default;

void World::setSeed(uint32_t seed) {
  if (seed == seed_) return;
  seed_ = seed;
  chunks_.clear();
  lastChunkKey_ = INT64_MIN;
}

bool World::inMap(float x, float z) {
  return x >= -MAP_HALF_SIZE && x < MAP_HALF_SIZE && z >= -MAP_HALF_SIZE && z < MAP_HALF_SIZE;
}

float World::edgeDist(float x, float z) {
  return std::min(MAP_HALF_SIZE - std::abs(x), MAP_HALF_SIZE - std::abs(z));
}

float World::groundHeight(float x, float z) {
  if (!inMap(x, z)) return SEA_Y;
  float d = edgeDist(x, z);
  return d >= BEACH_W ? 0.0f : -(BEACH_W - d) * BEACH_SLOPE;
}

std::unique_ptr<Chunk> World::generateChunk(int cx, int cz) const {
  Rng rng(hashSeed(cx, cz) ^ (seed_ * 0x85EBCA6Bu));
  auto ch = std::make_unique<Chunk>();
  ch->cx = cx;
  ch->cz = cz;
  auto& arr = ch->visuals;
  auto& boxes = ch->boxes;
  arr.reserve(1400);

  float baseX = cx * CHUNK;
  float baseZ = cz * CHUNK;

  if (cx < -MAP_HALF_CHUNKS || cx >= MAP_HALF_CHUNKS || cz < -MAP_HALF_CHUNKS || cz >= MAP_HALF_CHUNKS) {
    // Outside the map is open water: one box per chunk.
    pushBox(arr, baseX + CHUNK / 2, SEA_Y - 0.5f, baseZ + CHUNK / 2, CHUNK, 0.5f, CHUNK, COL_WATER);
    return ch;
  }

  // Chunks near the map edge have a beach. Their road is laid per cell, and the
  // beach tiles replace the city in the beach band.
  const bool partial = edgeDist(baseX + CHUNK / 2, baseZ + CHUNK / 2) < BEACH_W + CHUNK * 0.8f;
  if (!partial) pushBox(arr, baseX + CHUNK / 2, -1.0f, baseZ + CHUNK / 2, CHUNK, 1.0f, CHUNK, COL_ROAD);
  if (partial) {
    const float inner = MAP_HALF_SIZE - BEACH_W;
    // Strips run along each edge and stop short of the corners.
    if (baseX + CHUNK > inner) {
      float lo = std::max(baseZ, -inner), hi = std::min(baseZ + CHUNK, inner);
      if (hi > lo) pushBeachStrip(arr, true, 1.0f, lo, hi);
    }
    if (baseX < -inner) {
      float lo = std::max(baseZ, -inner), hi = std::min(baseZ + CHUNK, inner);
      if (hi > lo) pushBeachStrip(arr, true, -1.0f, lo, hi);
    }
    if (baseZ + CHUNK > inner) {
      float lo = std::max(baseX, -inner), hi = std::min(baseX + CHUNK, inner);
      if (hi > lo) pushBeachStrip(arr, false, 1.0f, lo, hi);
    }
    if (baseZ < -inner) {
      float lo = std::max(baseX, -inner), hi = std::min(baseX + CHUNK, inner);
      if (hi > lo) pushBeachStrip(arr, false, -1.0f, lo, hi);
    }
    // The four corner squares get 16 m tiles.
    const float ct = 16.0f;
    int n = (int)(CHUNK / ct);
    for (int i = 0; i < n; i++) {
      for (int j = 0; j < n; j++) {
        float tx = baseX + (i + 0.5f) * ct;
        float tz = baseZ + (j + 0.5f) * ct;
        if (std::abs(tx) > inner && std::abs(tz) > inner) pushBeachTile(arr, tx, tz, ct);
      }
    }
  }

  for (int i = 0; i < CHUNK_CELLS; i++) {
    for (int j = 0; j < CHUNK_CELLS; j++) {
      int gx = cx * CHUNK_CELLS + i;
      int gz = cz * CHUNK_CELLS + j;
      float cellX = gx * CELL;
      float cellZ = gz * CELL;
      float cellCx = cellX + CELL / 2.0f, cellCz = cellZ + CELL / 2.0f;
      if (edgeDist(cellCx, cellCz) < BEACH_W) continue;  // the beach tiles cover this cell
      if (partial) pushBox(arr, cellCx, -1.0f, cellCz, CELL, 1.0f, CELL, COL_ROAD);

      // Centre lines on the two grid lines this cell owns. Each line stops short
      // of the crossing, so two line tops never sit at the same height (that
      // overlap was the flicker on the road).
      pushBox(arr, cellX, 0.02f, cellZ + CELL / 2, 0.28f, 0.03f, CELL - 0.56f, COL_LINE);
      pushBox(arr, cellX + CELL / 2, 0.02f, cellZ, CELL - 0.56f, 0.03f, 0.28f, COL_LINE);

      float bx = cellX + ROAD / 2;
      float bz = cellZ + ROAD / 2;
      float bs = CELL - ROAD;
      float bcx = bx + bs / 2;
      float bcz = bz + bs / 2;

      // raised sidewalk block
      pushBox(arr, bcx, 0.0f, bcz, bs, 0.16f, bs, COL_WALK);

      float inner = bs - 8;
      float ax = bx + 4;
      float az = bz + 4;

      if (rng.next() < 0.15f) {
        // ---- park ----
        pushBox(arr, bcx, 0.16f, bcz, inner, 0.07f, inner, COL_GRASS);
        int trees = 3 + (int)(rng.next() * 6);
        for (int t = 0; t < trees; t++) {
          float tx = ax + 2.5f + rng.next() * (inner - 5);
          float tz = az + 2.5f + rng.next() * (inner - 5);
          float th = 1.5f + rng.next() * 1.6f;
          pushBox(arr, tx, 0.23f, tz, 0.5f, th, 0.5f, COL_TRUNK);
          float s = 2.3f + rng.next() * 1.5f;
          pushBox(arr, tx, 0.23f + th, tz, s, s * 1.15f, s, COL_LEAF);
          if (rng.next() < 0.5f) {
            pushBox(arr, tx + s * 0.28f, 0.23f + th + s * 0.9f, tz, s * 0.55f, s * 0.55f,
                    s * 0.55f, COL_LEAF);
          }
        }
      } else {
        // ---- buildings ----
        bool splitX = rng.next() < 0.55f;
        bool splitZ = rng.next() < 0.55f;
        struct Lot {
          float x, z, w, d;
        };
        std::vector<Lot> lots;
        if (splitX && splitZ) {
          float hw = inner / 2, hd = inner / 2;
          for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) lots.push_back({ax + a * hw, az + b * hd, hw, hd});
        } else if (splitX) {
          lots.push_back({ax, az, inner / 2, inner});
          lots.push_back({ax + inner / 2, az, inner / 2, inner});
        } else if (splitZ) {
          lots.push_back({ax, az, inner, inner / 2});
          lots.push_back({ax, az + inner / 2, inner, inner / 2});
        } else {
          lots.push_back({ax, az, inner, inner});
        }

        for (auto& lot : lots) {
          float ins = 0.5f + rng.next() * 1.7f;
          float bw = lot.w - ins * 2;
          float bd = lot.d - ins * 2;
          if (bw < 2 || bd < 2) continue;
          float wxp = lot.x + ins;
          float wzp = lot.z + ins;
          bool tall = rng.next() < 0.12f;
          float bh = tall ? (36 + rng.next() * 34) : (5.5f + rng.next() * rng.next() * 32);
          const Col& col = BUILDING_COLORS[(int)(rng.next() * BUILDING_COLOR_COUNT) % BUILDING_COLOR_COUNT];

          pushBox(arr, wxp + bw / 2, 0.16f, wzp + bd / 2, bw, bh, bd, col, 0.0f, 1);
          boxes.push_back({wxp, wzp, wxp + bw, wzp + bd});

          if (bh > 12 && rng.next() < 0.55f) {
            float cw = bw * (0.25f + rng.next() * 0.3f);
            float cd = bd * (0.25f + rng.next() * 0.3f);
            Col darker{col.r * 0.78f, col.g * 0.78f, col.b * 0.78f};
            pushBox(arr, wxp + bw * (0.25f + rng.next() * 0.5f), 0.16f + bh,
                    wzp + bd * (0.25f + rng.next() * 0.5f), cw, 1.4f + rng.next() * 2.2f, cd,
                    darker);
          }
          if (tall) {
            pushBox(arr, wxp + bw / 2, 0.16f + bh, wzp + bd / 2, 0.4f, 6 + rng.next() * 8, 0.4f,
                    COL_POLE);
          }
        }
      }

      // ---- street lights on two corners ----
      float c1x = bx + 2.2f, c1z = bz + 2.2f;
      float c2x = bx + bs - 2.2f, c2z = bz + bs - 2.2f;
      pushBox(arr, c1x, 0.16f, c1z, 0.18f, 5.6f, 0.18f, COL_POLE);
      pushBox(arr, c1x, 5.76f, c1z + 0.9f, 0.24f, 0.16f, 1.9f, COL_LAMP);
      pushBox(arr, c2x, 0.16f, c2z, 0.18f, 5.6f, 0.18f, COL_POLE);
      pushBox(arr, c2x, 5.76f, c2z - 0.9f, 0.24f, 0.16f, 1.9f, COL_LAMP);
    }
  }
  return ch;
}

Chunk* World::getChunk(int cx, int cz) {
  auto it = chunks_.find(chunkKey(cx, cz));
  return it == chunks_.end() ? nullptr : it->second.get();
}

const Chunk* World::getChunk(int cx, int cz) const {
  auto it = chunks_.find(chunkKey(cx, cz));
  return it == chunks_.end() ? nullptr : it->second.get();
}

Chunk* World::ensureChunk(int cx, int cz) {
  int64_t k = chunkKey(cx, cz);
  auto it = chunks_.find(k);
  if (it != chunks_.end()) return it->second.get();
  auto ch = generateChunk(cx, cz);
  Chunk* raw = ch.get();
  chunks_[k] = std::move(ch);
  return raw;
}

void World::updateChunks(float px, float pz) {
  int pcx = (int)std::floor(px / CHUNK);
  int pcz = (int)std::floor(pz / CHUNK);
  int64_t key = chunkKey(pcx, pcz);
  if (key == lastChunkKey_) return;
  lastChunkKey_ = key;

  for (int dx = -LOAD_R; dx <= LOAD_R; dx++)
    for (int dz = -LOAD_R; dz <= LOAD_R; dz++) ensureChunk(pcx + dx, pcz + dz);

  for (auto it = chunks_.begin(); it != chunks_.end();) {
    const Chunk* ch = it->second.get();
    if (std::abs(ch->cx - pcx) > LOAD_R + 1 || std::abs(ch->cz - pcz) > LOAD_R + 1) {
      it = chunks_.erase(it);
    } else {
      ++it;
    }
  }
}

void World::forceChunksNow(float px, float pz) {
  lastChunkKey_ = INT64_MIN;
  updateChunks(px, pz);
}

bool World::hitsBuilding(float x, float z, float r) const {
  int cx = (int)std::floor(x / CHUNK);
  int cz = (int)std::floor(z / CHUNK);
  for (int dx = -1; dx <= 1; dx++) {
    for (int dz = -1; dz <= 1; dz++) {
      const Chunk* ch = getChunk(cx + dx, cz + dz);
      if (!ch) continue;
      for (const auto& b : ch->boxes) {
        float nx = x < b.x0 ? b.x0 : (x > b.x1 ? b.x1 : x);
        float nz = z < b.z0 ? b.z0 : (z > b.z1 ? b.z1 : z);
        float ddx = x - nx, ddz = z - nz;
        if (ddx * ddx + ddz * ddz < r * r) return true;
      }
    }
  }
  return false;
}

}  // namespace g6
