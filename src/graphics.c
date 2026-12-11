#include "graphics.h"
#include "config.h"
#include "level.h"
#include "player.h"
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>
#include <wchar.h>
/**
 * Helper functions
 */
static void RenderPlayerDashTrail(SDL_Renderer *renderer, const Player *player,
                                  SDL_FRect destinationFRect,
                                  SDL_FRect sourceFRect, SDL_FlipMode sdlFlip)
{
    const int numberOfGhostTrails = 3;
    const float ghostSpacing = 1.5f;
    const Uint8 alphas[] = {200, 150, 90, 50};
    for (int i = 0; i < numberOfGhostTrails; i++) {
        float offset = DASH_TRAIL_OFFSET * (i + 1) * ghostSpacing;
        SDL_FRect trailRect = destinationFRect;
        if (player->isFacingRight) {
            trailRect.x -= offset;
        } else {
            trailRect.x += offset;
        }
        SDL_SetTextureAlphaMod(player->spriteSheetTexture, alphas[i]);
        SDL_RenderTextureRotated(renderer, player->spriteSheetTexture,
                                 &sourceFRect,
                                 &trailRect, 0.0f, NULL, sdlFlip);
    }
    SDL_SetTextureAlphaMod(player->spriteSheetTexture, 255);
}
static void RenderPlayerFallback(SDL_Renderer *renderer, const Player *player,
                                 SDL_FRect destinationRect)
{
    switch (player->currentPlayerState) {
    case STATE_IDLE:
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        break;
    case STATE_RUNNING:
        SDL_SetRenderDrawColor(renderer, 0, 255, 0, 255);
        break;
    case STATE_JUMPING:
        SDL_SetRenderDrawColor(renderer, 0, 0, 255, 255);
        break;
    case STATE_FALLING:
        SDL_SetRenderDrawColor(renderer, 0, 0, 255, 255);
        break;
    case STATE_WALL_SLIDING:
        SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
        break;
    case STATE_DASHING:
        SDL_SetRenderDrawColor(renderer, 255, 255, 0, 255);
        break;
    case STATE_SLIDING:
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        break;
    }
    SDL_RenderFillRect(renderer, &destinationRect);
}
static SDL_FRect PlayerGetSourceRect(const Player *player)
{
    int frameColumn = 0;
    int frameRow = player->styleRow;
    float animationSpeed = DEFAULT_ANIMATION_SPEED;
    switch (player->currentPlayerState) {
    case STATE_IDLE:
        frameColumn = ANIMATION_IDLE_1;
        break;
    case STATE_RUNNING:
        animationSpeed = RUN_ANIMATION_SPEED;
        frameColumn =
            ((int)(player->animationTimer * animationSpeed) %
             RUN_ANIMATION_FRAMES);
        frameRow = player->styleRow + 1;
        break;
    case STATE_JUMPING:
        frameColumn = ANIMATION_JUMP;
        break;
    case STATE_FALLING:
        frameColumn = ANIMATION_JUMP;
        break;
    case STATE_WALL_SLIDING:
        frameColumn = ANIMATION_TURN;
        break;
    case STATE_DASHING:
    case STATE_SLIDING:
        frameColumn = 6;
        frameRow = player->styleRow + 1;
        break;
    }
    if (player->shootAnimationTimer > 0.0f) {
        frameRow = player->styleRow;
        float elapsedShootTime =
            SHOOT_ANIMATION_DURATION - player->shootAnimationTimer;
        if (elapsedShootTime < SHOOT_FLASH_DURATION) {
            frameColumn = ANIMATION_SHOOT_FLASH;
        } else {
            frameColumn = ANIMATION_SHOOT_END;
        }
    }
    return (SDL_FRect) {
        frameColumn *SPRITE_WIDTH, frameRow *SPRITE_HEIGHT,
                    SPRITE_WIDTH, SPRITE_HEIGHT
    };
}
static void GraphicsGetVisibleTileRange(const Level *level,
                                        const Camera *camera, int *outStartX,
                                        int *outStartY, int *outEndX,
                                        int *outEndY)
{
    int startX = (int)floorf(camera->x / TILE_SIZE) - 1;
    int startY = (int)floorf(camera->y / TILE_SIZE) - 1;
    int endX = startX + (SCREEN_WIDTH / TILE_SIZE) + 3;
    int endY = startY + (SCREEN_HEIGHT / TILE_SIZE) + 3;
    if (startX < 0) {
        startX = 0;
    }
    if (startY < 0) {
        startY = 0;
    }
    if (endX > level->width) {
        endX = level->width;
    }
    if (endY > level->height) {
        endY = level->height;
    }
    *outStartX = startX;
    *outStartY = startY;
    *outEndX = endX;
    *outEndY = endY;
}
static void GraphicsDrawOneWayPlatformTile(SDL_Renderer *renderer,
        SDL_FRect tile)
{
    // Main body:
    SDL_SetRenderDrawColor(renderer, 4, 239, 191, 255);
    SDL_RenderFillRect(renderer, &tile);
    SDL_SetRenderDrawColor(renderer, 239, 191, 4, 255);
    SDL_FRect topEdge = {tile.x, tile.y, tile.w, 4.0f};
    SDL_RenderFillRect(renderer, &topEdge);
    // Small bottom shadow to give depth
    SDL_SetRenderDrawColor(renderer, 100, 60, 30, 200);
    SDL_FRect bottomShadow = {tile.x, tile.y + tile.h - 2.0f, tile.w, 2.0f};
    SDL_RenderFillRect(renderer, &bottomShadow);
}

static void GraphicsDrawSpikeTile(SDL_Renderer *renderer, SDL_FRect tile)
{

    SDL_SetRenderDrawColor(renderer, 40, 40, 50, 255);
    SDL_RenderFillRect(renderer, &tile);
    const int spikeCount = 4;
    float spikeWidth = tile.w / (float)spikeCount;
    for (int i = 0; i < spikeCount; i++) {
        float left = tile.x + i * spikeWidth;
        float right = left + spikeWidth;
        float tipX = left + spikeWidth * 0.5f;
        SDL_SetRenderDrawColor(renderer, 220, 220, 230, 255);
        SDL_RenderLine(renderer, left, tile.y + tile.h, tipX, tile.y);
        SDL_RenderLine(renderer, tipX, tile.y, right, tile.y + tile.h);
    }
    SDL_SetRenderDrawColor(renderer, 255, 80, 80, 255);
    SDL_RenderLine(renderer, tile.x, tile.y + tile.h - 1.0f, tile.x + tile.w,
                   tile.y + tile.h - 1.0f);
}

static void GraphicsDrawSolidTile(SDL_Renderer *renderer, SDL_FRect tile,
                                  const Level *level, int x, int y)
{
    bool isFloor = (y >= level->height - 3);
    bool isWall = (x == 0 || x == level->width - 1);
    bool hasOpenBelow =
        (y + 1 < level->height && LevelGetTile(level, x, y + 1) ==
         TILE_EMPTY);
    if (hasOpenBelow && !isFloor) {
        SDL_SetRenderDrawColor(renderer, 255, 70, 60, 255); // ledge edge
    } else if (isWall) {
        SDL_SetRenderDrawColor(renderer, 100, 10, 10, 255); // wall
    } else {
        SDL_SetRenderDrawColor(renderer, 200, 100, 0, 255); // floor
    }
    SDL_RenderFillRect(renderer, &tile);
}
static void GraphicsDrawBreakableTile(SDL_Renderer *renderer, SDL_FRect tile)
{
    // Base colour: light grey stone
    SDL_SetRenderDrawColor(renderer, 180, 180, 180, 255);
    SDL_RenderFillRect(renderer, &tile);
    // Darker border / cracks
    SDL_SetRenderDrawColor(renderer, 80, 80, 80, 255);
    // Two diagonal cracks
    SDL_RenderLine(renderer, tile.x, tile.y, tile.x + tile.w, tile.y + tile.h);
    SDL_RenderLine(renderer, tile.x + tile.w, tile.y, tile.x, tile.y + tile.h);
    // Optional: a small highlight to suggest depth
    SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
    SDL_RenderLine(renderer, tile.x + 2, tile.y + 2, tile.x + tile.w - 2,
                   tile.y + 2);
}

static void InvincibleFrameFlicker(const Player *player)
{
    int phase = ((int)(player->invincibleFramesTimer * 20.0f)) % 2;
    if (phase == 0) {
        SDL_SetTextureAlphaMod(player->spriteSheetTexture, 100);
    } else {
        SDL_SetTextureAlphaMod(player->spriteSheetTexture, 255);
    }
}

/**
 * End Helper functions
 */
void CameraUpdate(Camera *camera, float targetX, float targetY,
                  const Level *level, float deltaTime)
{
    float maxCameraX = LevelGetWidthPixels(level) * TILE_SIZE - SCREEN_WIDTH;
    float maxCameraY = LevelGetHeightPixels(level) - SCREEN_HEIGHT;
    float clampMaxX = maxCameraX;
    if (clampMaxX < 0) {
        clampMaxX = 0;
    }
    float clampMaxY = maxCameraY;
    if (clampMaxY < 0) {
        clampMaxY = 0;
    }
    targetX = SDL_clamp(targetX, 0, clampMaxX);
    targetY = SDL_clamp(targetY, 0, clampMaxY);
    camera->x += (targetX - camera->x) * CAMERA_SMOOTHING * deltaTime;
    camera->y += (targetY - camera->y) * CAMERA_SMOOTHING * deltaTime;
}
SDL_Texture *GraphicsLoadSpriteSheet(SDL_Renderer *renderer, const char *path)
{
    SDL_Surface *spriteSheetSurface = IMG_Load(path);
    if (spriteSheetSurface == NULL) {
        SDL_Log("Unable to load sprite sheet: %s", SDL_GetError());
        return NULL;
    }
    SDL_Texture *texture =
        SDL_CreateTextureFromSurface(renderer, spriteSheetSurface);
    SDL_DestroySurface(spriteSheetSurface);
    if (texture == NULL) {
        SDL_Log("Unable to create texture from surface: %s", SDL_GetError());
        return NULL;
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART);
    SDL_Log("Sprite sheet loaded successfully from: %s", path);
    return texture;
}
void GraphicsClear(SDL_Renderer *renderer)
{
    // Cornflower Blue
    SDL_SetRenderDrawColor(renderer, 147, 204, 234, 255);
    SDL_RenderClear(renderer);
}

void GraphicsRenderLevel(const Level *level, SDL_Renderer *renderer,
                         const Camera *camera)
{
    int startX;
    int startY;
    int endX;
    int endY;
    GraphicsGetVisibleTileRange(level, camera, &startX, &startY, &endX, &endY);
    for (int y = startY; y < endY; y++) {
        for (int x = startX; x < endX; x++) {
            unsigned char tileCharacter = level->tiles[y * level->width + x];
            if (tileCharacter == 0) {
                continue;
            }
            SDL_FRect tile = {.x = x * TILE_SIZE - camera->x,
                              .y = y * TILE_SIZE - camera->y,
                              .w = TILE_SIZE,
                              .h = TILE_SIZE
                             };
            if (tileCharacter == TILE_ONE_WAY) {
                GraphicsDrawOneWayPlatformTile(renderer, tile);
            } else if (tileCharacter == TILE_BREAKABLE) {
                GraphicsDrawBreakableTile(renderer, tile);
            } else if (tileCharacter == TILE_SPIKE) {
                GraphicsDrawSpikeTile(renderer, tile);
            } else {
                GraphicsDrawSolidTile(renderer, tile, level, x, y);
            }
        }
    }
}
void GraphicsRenderPlayer(const Player *player, SDL_Renderer *renderer,
                          const Camera *camera)
{
    float drawX = floorf(player->entity.x - camera->x -
                         (SPRITE_WIDTH * SPRITE_SCALE - player->entity.width) /
                         SPRITE_SCALE); // center horizontally
    float drawY = floorf(player->entity.y - camera->y -
                         (SPRITE_HEIGHT * SPRITE_SCALE -
                          player->entity.height)); // align feet to hitbox
    bottom
    SDL_FRect destinationFRect = {drawX, drawY, SPRITE_WIDTH * SPRITE_SCALE,
                                  SPRITE_HEIGHT *SPRITE_SCALE
                                 };
    if (player->spriteSheetTexture == NULL) {
        RenderPlayerFallback(renderer, player, destinationFRect);
    }
    if (player->spriteSheetTexture) {
        SDL_FRect sourceFRect = PlayerGetSourceRect(player);
        SDL_FlipMode flip;
        if (player->isFacingRight) {
            flip = SDL_FLIP_NONE;
        } else {
            flip = SDL_FLIP_HORIZONTAL;
        }
        if (player->isDashing) {
            RenderPlayerDashTrail(renderer, player, destinationFRect,
                                  sourceFRect,
                                  flip);
        }
        SDL_RenderTextureRotated(renderer, player->spriteSheetTexture,
                                 &sourceFRect,
                                 &destinationFRect, 0.0f, NULL, flip);
    }
    // If invincibleFramesTimer is up flicker
    if (player->invincibleFramesTimer > 0.0f) {
        InvincibleFrameFlicker(player);
    } else {
        SDL_SetTextureAlphaMod(player->spriteSheetTexture, 255);
    }
}
void GraphicsPresent(SDL_Renderer *renderer)
{
    SDL_RenderPresent(renderer);
}
