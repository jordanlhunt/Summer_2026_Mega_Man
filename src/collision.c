#include "collision.h"
#include "config.h"
#include "entity.h"
#include "level.h"
#include <math.h>

typedef struct TileRange {
  int startX;
  int startY;
  int endX;
  int endY;
} TileRange;

static TileRange TileRangeForBox(float x, float y, float width, float height) {
  return (TileRange){
      .startX = (int)floorf(x / TILE_SIZE),
      .startY = (int)floorf(y / TILE_SIZE),
      .endX = (int)floorf((x + width - TILE_EDGE_EPSILON) / TILE_SIZE),
      .endY = (int)floorf((y + height - TILE_EDGE_EPSILON) / TILE_SIZE)};
}

// ------------------------------------------------------------
// Basic tile collision
// ------------------------------------------------------------
static bool CollisionIsSolidTile(const Level *level, int tileX, int tileY) {
  unsigned char tile = LevelGetTile(level, tileX, tileY);
  return (tile == TILE_SOLID || tile == TILE_BREAKABLE);
}
// ------------------------------------------------------------
// Wall collision
// ------------------------------------------------------------

static bool CollisionCheckWallSide(const Level *level, int tileX, float y,
                                   float height) {
  int topTileY = (int)floorf((y + WALL_PROBE_INSET) / TILE_SIZE);
  int bottomTileY = (int)(floorf(y + height - WALL_PROBE_INSET) / TILE_SIZE);
  return CollisionCheckTileEdge(level, tileX, topTileY, bottomTileY, true);
}

// ------------------------------------------------------------
// Remove a tile upon collision
// ------------------------------------------------------------
void CollisionRemoveTilesOfType(Level *level, float x, float y, float width,
                                float height, unsigned char tileType) {
  // Scan overlapping tiles for breaking blocks
  TileRange tileRange = TileRangeForBox(x, y, width, height);
  for (int tileY = tileRange.startY; tileY <= tileRange.endY; tileY++) {
    for (int tileX = tileRange.startX; tileX <= tileRange.endX; tileX++) {
      if (tileX < 0 || tileX >= level->width || tileY < 0 ||
          tileY >= level->height) {
        continue;
      }
      size_t index = (size_t)tileY * level->width + (size_t)tileX;
      if (level->tiles[index] == tileType) {
        level->tiles[index] = 0;
      }
    }
  }
}
// ------------------------------------------------------------
// Edge / line check
// ------------------------------------------------------------
bool CollisionCheckTileEdge(const Level *level, int edgeTile, int startTile,
                            int endTile, bool isVerticalLine) {
  for (int i = startTile; i <= endTile; i++) {
    int tileX, tileY;
    if (isVerticalLine) {
      tileX = edgeTile;
      tileY = i;
    } else {
      tileX = i;
      tileY = edgeTile;
    }
    if (CollisionIsSolidTile(level, tileX, tileY)) {
      return true;
    }
  }
  return false;
}
// ------------------------------------------------------------
// AABB overlap test
// ------------------------------------------------------------
bool CollisionCheckAABB(const Level *level, float x, float y, float width,
                        float height) {
  TileRange tileRange = TileRangeForBox(x, y, width, height);
  for (int tileY = tileRange.startY; tileY <= tileRange.endY; tileY++) {
    for (int tileX = tileRange.startX; tileX <= tileRange.endX; tileX++) {
      if (CollisionIsSolidTile(level, tileX, tileY)) {
        return true;
      }
    }
  }
  return false;
}
// ------------------------------------------------------------
// Helper: returns the first overlapping tile
// ------------------------------------------------------------
static bool FindFirstOverlappingTile(const Level *level, float x, float y,
                                     float width, float height, int *outTileX,
                                     int *outTileY) {
  TileRange tileRange = TileRangeForBox(x, y, width, height);
  for (int tileY = tileRange.startY; tileY <= tileRange.endY; tileY++) {
    for (int tileX = tileRange.startX; tileX <= tileRange.endX; tileX++) {
      if (CollisionIsSolidTile(level, tileX, tileY)) {
        if (outTileX) {
          *outTileX = tileX;
        }
        if (outTileY) {
          *outTileY = tileY;
        }
        return true;
      }
    }
  }
  return false;
}
// ------------------------------------------------------------
// Iterative resolution along one axis
// ------------------------------------------------------------
void CollisionResolveTileAxis(Entity *boundingBox, const Level *level,
                              bool isXAxis) {
 assert(boundingBox != NULL);
 assert(level != NULL);

  for (int iteration = 0; iteration < MAX_COLLISION_ITERATIONS; iteration++) {
    int tileX, tileY;
    if (!FindFirstOverlappingTile(level, boundingBox->x, boundingBox->y,
                                  boundingBox->width, boundingBox->height,
                                  &tileX, &tileY)) {
      break;
    }
    float tileXPosition = (float)(tileX * TILE_SIZE);
    float tileYPosition = (float)(tileY * TILE_SIZE);
    // 3. Resolve along the axis, push the box out.
    if (isXAxis) {
      if (boundingBox->velocityX > 0.0f) {
        boundingBox->x = tileXPosition - boundingBox->width - 0.01f;
      } else if (boundingBox->velocityX < 0.0f) {
        boundingBox->x = tileXPosition + TILE_SIZE + 0.01f;
      }
      boundingBox->velocityX = 0.0f;
    } else {
      if (boundingBox->velocityY > 0.0f) {
        boundingBox->y = tileYPosition - boundingBox->height - 0.01f;
        boundingBox->isOnGround = true;
      } else if (boundingBox->velocityY < 0.0f) {
        boundingBox->y = tileYPosition + TILE_SIZE + 0.01f;
      }
      boundingBox->velocityY = 0.0f;
    }
  }
}
// ------------------------------------------------------------
// Wall‑side checks
// ------------------------------------------------------------

bool CollisionCheckWallLeft(const Level *level, float x, float y,
                            float height) {
  int tileX = (int)floorf((x - WALL_PROBE_INSET) / TILE_SIZE);
  return CollisionCheckWallSide(level, tileX, y, height);
}
bool CollisionCheckWallRight(const Level *level, float x, float y, float width,
                             float height) {
  int tileX = (int)floor((x + width + WALL_PROBE_DISTANCE) / TILE_SIZE);
  return CollisionCheckWallSide(level, tileX, y, height);
}

bool CollisionFindTileOfType(const Level *level, float x, float y, float width,
                             float height, unsigned char tileType,
                             int *outTileX, int *outTileY) {
  TileRange tileRange = TileRangeForBox(x, y, width, height);
  for (int tileY = tileRange.startY; tileY <= tileRange.endY; tileY++) {
    for (int tileX = tileRange.startX; tileX <= tileRange.endX; tileX++) {
      if (LevelGetTile(level, tileX, tileY) != tileType) {
        continue;
      }
      if (outTileX != NULL) {
        *outTileX = tileX;
      }
      if (outTileY != NULL) {
        *outTileY = tileY;
      }
      return true;
    }
  }
  return false;
}

bool CollisionCheckAABBForTileType(const Level *level, float x, float y,
                                   float width, float height,
                                   unsigned char tileType) {
  return CollisionFindTileOfType(level, x, y, width, height, tileType, NULL,
                                 NULL);
}
