// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CSurface.h"
#include "CGame.h"
#include "CMap.h"
#include "Rect.h"
#include "SGE/sge_blib.h"
#include "SGE/sge_surface.h"
#include "globals.h"
#include "gameData/EdgeDesc.h"
#include "gameData/TerrainDesc.h"
#include <algorithm>
#include <cassert>
#include <cmath>

// Disable SGE's internal surface locking once at startup; terrain drawing is
// the only remaining consumer of SGE functions and the caller already handles
// locking. Was originally called in CGame::init().
static bool sgeLockOff = (sge_Lock_OFF(), true);

namespace {
/// Returns the position inside the map that shows the same point of the repeated map as `pos`, which may lie up to one
/// map size outside the map.
Position wrapIntoMap(const bobMAP& map, Position pos)
{
    return Position((pos.x + map.width) % map.width, (pos.y + map.height) % map.height);
}
} // namespace

namespace {
SDL_Rect rect2SDL_Rect(const Rect& rect)
{
    Point<Sint16> origin(rect.getOrigin());
    Point<Uint16> size(rect.getSize());
    SDL_Rect result;
    result.x = origin.x;
    result.y = origin.y;
    result.w = size.x;
    result.h = size.y;
    return result;
}

void DrawPreCalcFadedTexturedTrigon(SDL_Surface* dest, const Point16& p1, const Point16& p2, const Point16& p3,
                                    SDL_Surface* source, const SDL_Rect& rect, Uint16 I1, Uint16 I2,
                                    Uint8 PreCalcPalettes[][256])
{
    Sint16 right = rect.x + rect.w - 1;
    Sint16 middle = rect.x + rect.w / Sint16(2);
    Sint16 bottom = rect.y + rect.h - 1;
    Uint32 colorKey;
    const int keycount = (SDL_GetColorKey(source, &colorKey) < 0) ? 0 : 1;
    sge_PreCalcFadedTexturedTrigonColorKeys(dest, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, source, rect.x, rect.y, right,
                                            rect.y, middle, bottom, I1, I2, I2, PreCalcPalettes, &colorKey, keycount);
}

void DrawFadedTexturedTrigon(SDL_Surface* dest, const Point16& p1, const Point16& p2, const Point16& p3,
                             SDL_Surface* source, const SDL_Rect& rect, Sint32 I1, Sint32 I2)
{
    Sint16 right = rect.x + rect.w - 1;
    Sint16 middle = rect.x + rect.w / Sint16(2);
    Sint16 bottom = rect.y + rect.h - 1;
    Uint32 colorKey;
    const int keycount = (SDL_GetColorKey(source, &colorKey) < 0) ? 0 : 1;
    sge_FadedTexturedTrigonColorKeys(dest, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, source, rect.x, rect.y, right, rect.y,
                                     middle, bottom, I1, I2, I2, &colorKey, keycount);
}
} // namespace

bool CSurface::drawTextures = false;

bool CSurface::Draw(SDL_Surface* Surf_Dest, SDL_Surface* Surf_Src, int X, int Y)
{
    if(!Surf_Dest || !Surf_Src)
        return false;

    SDL_Rect DestR;

    DestR.x = X;
    DestR.y = Y;

    SDL_BlitSurface(Surf_Src, nullptr, Surf_Dest, &DestR);

    return true;
}

bool CSurface::Draw(SDL_Surface* Surf_Dest, SdlSurface& Surf_Src, int X, int Y)
{
    return Draw(Surf_Dest, Surf_Src.get(), X, Y);
}

bool CSurface::Draw(SdlSurface& Surf_Dest, SdlSurface& Surf_Src, Position pos)
{
    return Draw(Surf_Dest.get(), Surf_Src.get(), pos.x, pos.y);
}

bool CSurface::Draw(SdlSurface& Surf_Dest, SDL_Surface* Surf_Src, int X, int Y)
{
    return Draw(Surf_Dest.get(), Surf_Src, X, Y);
}

bool CSurface::Draw(SDL_Surface* Surf_Dest, SDL_Surface* Surf_Src, int X, int Y, int angle)
{
    if(!Surf_Dest || !Surf_Src)
        return false;

    if(angle != 90 && angle != 180 && angle != 270)
        return false;

    // Simple software rotation for 90/180/270 degrees
    // 90/270 swap width and height; 180 keeps original dimensions
    int rotW = (angle == 180) ? Surf_Src->w : Surf_Src->h;
    int rotH = (angle == 180) ? Surf_Src->h : Surf_Src->w;
    SDL_Surface* rotated =
      SDL_CreateRGBSurface(0, rotW, rotH, Surf_Src->format->BitsPerPixel, Surf_Src->format->Rmask,
                           Surf_Src->format->Gmask, Surf_Src->format->Bmask, Surf_Src->format->Amask);
    if(!rotated)
        return false;
    // Copy palette for 8-bit surfaces
    if(Surf_Src->format->palette && rotated->format->palette)
        SDL_SetPaletteColors(rotated->format->palette, Surf_Src->format->palette->colors, 0, 256);
    SDL_LockSurface(Surf_Src);
    SDL_LockSurface(rotated);
    int srcW = Surf_Src->w, srcH = Surf_Src->h, bpp = Surf_Src->format->BytesPerPixel;
    for(int sy = 0; sy < srcH; sy++)
    {
        for(int sx = 0; sx < srcW; sx++)
        {
            int dx, dy;
            switch(angle)
            {
                case 90:
                    dx = srcH - 1 - sy;
                    dy = sx;
                    break;
                case 180:
                    dx = srcW - 1 - sx;
                    dy = srcH - 1 - sy;
                    break;
                case 270:
                    dx = sy;
                    dy = srcW - 1 - sx;
                    break;
                default:
                    dx = sx;
                    dy = sy;
                    break;
            }
            memcpy((Uint8*)rotated->pixels + dy * rotated->pitch + dx * bpp,
                   (Uint8*)Surf_Src->pixels + sy * Surf_Src->pitch + sx * bpp, bpp);
        }
    }
    SDL_UnlockSurface(rotated);
    SDL_UnlockSurface(Surf_Src);
    SDL_Rect dst = {(Sint16)X, (Sint16)Y, 0, 0};
    SDL_BlitSurface(rotated, nullptr, Surf_Dest, &dst);
    SDL_FreeSurface(rotated);

    return true;
}

bool CSurface::Draw(SdlSurface& Surf_Dest, SdlSurface& Surf_Src, int X, int Y, int angle)
{
    return Draw(Surf_Dest.get(), Surf_Src.get(), X, Y, angle);
}

bool CSurface::Draw(SDL_Surface* Surf_Dest, SDL_Surface* Surf_Src, Position dest, Position srcOffset, Extent srcSize)
{
    if(!Surf_Dest || !Surf_Src)
        return false;

    SDL_Rect DestR;

    DestR.x = dest.x;
    DestR.y = dest.y;

    SDL_Rect SrcR;

    SrcR.x = srcOffset.x;
    SrcR.y = srcOffset.y;
    SrcR.w = static_cast<int>(srcSize.x);
    SrcR.h = static_cast<int>(srcSize.y);

    SDL_BlitSurface(Surf_Src, &SrcR, Surf_Dest, &DestR);

    return true;
}

bool CSurface::Draw(SDL_Surface* Surf_Dest, SdlSurface& Surf_Src, Position dest, Position srcOffset, Extent srcSize)
{
    return Draw(Surf_Dest, Surf_Src.get(), dest, srcOffset, srcSize);
}

// this is the example function from the SDL-documentation to draw pixels
void CSurface::DrawPixel_Color(SDL_Surface* screen, Position pos, Uint32 color)
{
    int bpp = screen->format->BytesPerPixel;
    /* Here p is the address to the pixel we want to retrieve */
    Uint8* p = (Uint8*)screen->pixels + static_cast<int>(pos.y) * screen->pitch + static_cast<int>(pos.x) * bpp;

    if(SDL_MUSTLOCK(screen))
        SDL_LockSurface(screen);

    switch(bpp)
    {
        case 1: *p = color; break;

        case 2: *(Uint16*)p = color; break;

        case 3:
            if((SDL_BYTEORDER) == SDL_LIL_ENDIAN)
            {
                p[0] = color;
                p[1] = color >> 8;
                p[2] = color >> 16;
            } else
            {
                p[2] = color;
                p[1] = color >> 8;
                p[0] = color >> 16;
            }
            break;

        case 4: *(Uint32*)p = color; break;
    }

    if(SDL_MUSTLOCK(screen))
        SDL_UnlockSurface(screen);
}

// this is the example function from the sdl-documentation to draw pixels
void CSurface::DrawPixel_RGB(SDL_Surface* screen, Position pos, Uint8 R, Uint8 G, Uint8 B)
{
    DrawPixel_Color(screen, pos, SDL_MapRGB(screen->format, R, G, B));
}

void CSurface::DrawPixel_RGBA(SDL_Surface* screen, Position pos, Uint8 R, Uint8 G, Uint8 B, Uint8 A)
{
    DrawPixel_Color(screen, pos, SDL_MapRGBA(screen->format, R, G, B, A));
}

Uint32 CSurface::GetPixel(SDL_Surface* surface, Position pos)
{
    int bpp = surface->format->BytesPerPixel;
    /* Here p is the address to the pixel we want to retrieve */
    Uint8* p = (Uint8*)surface->pixels + static_cast<int>(pos.y) * surface->pitch + static_cast<int>(pos.x) * bpp;
    switch(bpp)
    {
        case 1: return *p;

        case 2: return *(Uint16*)p;

        case 3:
            if((SDL_BYTEORDER) == SDL_BIG_ENDIAN)
                return p[0] << 16 | p[1] << 8 | p[2];
            else
                return p[0] | p[1] << 8 | p[2] << 16;

        case 4: return *(Uint32*)p; //-V206

        default: return 0; /* shouldn't happen, but avoids warnings */
    }
}

namespace {
/// Object images (trees, stones, ...) reach at most this many screen pixels beyond their vertex, at every zoom level:
/// The door image (DATA/MAP00.LST, slot 560) reaches the farthest, 79 pixels above its vertex. Also draw the objects
/// of triangles this far around the view.
constexpr int objectMarginPx = 79;
} // namespace

void CSurface::DrawTriangleField(SDL_Surface* display, const DisplayRectangle& displayRect, const bobMAP& myMap)
{
    Uint16 width = myMap.width;
    Uint16 height = myMap.height;
    auto type = myMap.type;

    // min size to avoid underflows
    if(width < 8 || height < 8)
        return;

    assert(displayRect.left < static_cast<int>(myMap.width_pixel));
    assert(displayRect.right > 0);
    assert(displayRect.top < static_cast<int>(myMap.height_pixel));
    assert(displayRect.bottom > 0);

    Uint8 maxH = 0;
    for(int y = 0; y < height; ++y)
    {
        for(int x = 0; x < width; ++x)
        {
            maxH = std::max(myMap.getVertex(x, y).h, maxH);
        }
    }
    // Vertices are moved up by raised and down by lowered terrain
    const int raisedTolerance = triangleIncrease * std::max(0, maxH - GROUND_VERTEX_HEIGHT);
    const int loweredTolerance = triangleIncrease * GROUND_VERTEX_HEIGHT;

    // Vertices outside the map are the ones of the neighboring map copy
    const auto vertex = [&](int x, int y) {
        MapNode node = myMap.getVertex(positiveModulo(x, width), positiveModulo(y, height));
        node.x += floorDiv(x, width) * myMap.width_pixel;
        node.y += floorDiv(y, height) * myMap.height_pixel;
        return node;
    };
    const int colStart = floorDiv(displayRect.left - objectMarginPx, triangleWidth) - 1;
    const int colEnd = floorDiv(displayRect.right + objectMarginPx, triangleWidth) + 1;
    const int rowStart = floorDiv(displayRect.top - loweredTolerance - objectMarginPx, triangleHeight) - 1;
    const int rowEnd = floorDiv(displayRect.bottom + raisedTolerance + objectMarginPx, triangleHeight) + 1;

    // draw triangle field
    // NOTE: WE DO THIS TWICE, AT FIRST ONLY TRIANGLE-TEXTURES, AT SECOND THE TEXTURE-BORDERS AND OBJECTS
    for(int i = 0; i < 2; i++)
    {
        drawTextures = (i == 0);

        for(int y = rowStart; y <= rowEnd; y++)
        {
            // The two vertices below vertex x are in columns x - 1 and x if this row is even, x and x + 1 if it is odd,
            // because odd rows are shifted half a triangle to the right
            const int shift = positiveModulo(y, 2);
            for(int x = colStart; x <= colEnd; x++)
            {
                // RightSideUp
                DrawTriangle(display, displayRect, myMap, type, vertex(x, y), vertex(x - 1 + shift, y + 1),
                             vertex(x + shift, y + 1));
                // UpSideDown
                DrawTriangle(display, displayRect, myMap, type, vertex(x + shift, y + 1), vertex(x, y),
                             vertex(x + 1, y));
            }
        }
    }
}

namespace {
enum class BorderPreference
{
    None,
    LeftTop,
    RightBottom
};
BorderPreference CalcBorders(const bobMAP& map, Uint8 s2Id1, Uint8 s2Id2, SDL_Rect& borderRect)
{
    // we have to decide which border to blit, "left or right" or "top or bottom"
    const TerrainDesc* top = getTerrainDesc(map, s2Id1);
    const TerrainDesc* bottom = getTerrainDesc(map, s2Id2);
    assert(top && bottom);
    if(top == bottom)
        return BorderPreference::None;
    const TerrainDesc& t1 = *top;
    const TerrainDesc& t2 = *bottom;
    if(t1.edgePriority > t2.edgePriority)
    {
        if(!t1.edgeType)
            return BorderPreference::None;
        borderRect = rect2SDL_Rect(global::worldDesc.get(t1.edgeType).posInTexture);
        return BorderPreference::LeftTop;
    } else if(t1.edgePriority < t2.edgePriority)
    {
        if(!t2.edgeType)
            return BorderPreference::None;
        borderRect = rect2SDL_Rect(global::worldDesc.get(t2.edgeType).posInTexture);
        return BorderPreference::RightBottom;
    }
    return BorderPreference::None;
}

/// Convert the points from map to display coordinates.
/// Return true if the triangle is (partially) visible or at most `margin` away from the view
bool GetAdjustedPoints(const DisplayRectangle& displayRect, int margin, Point32& p1, Point32& p2, Point32& p3)
{
    if(std::max({p1.x, p2.x, p3.x}) < displayRect.left - margin
       || std::min({p1.x, p2.x, p3.x}) > displayRect.right + margin
       || std::max({p1.y, p2.y, p3.y}) < displayRect.top - margin
       || std::min({p1.y, p2.y, p3.y}) > displayRect.bottom + margin)
        return false;
    p1 -= displayRect.getOrigin();
    p2 -= displayRect.getOrigin();
    p3 -= displayRect.getOrigin();
    return true;
}
} // namespace

void CSurface::GetTerrainTextureCoords(MapType mapType, TriangleTerrainType texture, bool isRSU, int texture_move,
                                       Point16& upper, Point16& left, Point16& right, Point16& upper2, Point16& left2,
                                       Point16& right2)
{
    const auto animOffset = Point16(-texture_move, texture_move);
    switch(texture)
    {
            // in case of USD-Triangle "upper.x" and "upper.y" means "lowerX" and "lowerY"
        case TRIANGLE_TEXTURE_STEPPE_MEADOW1:
            upper = Point16(17, 96);
            left = Point16(0, 126);
            right = Point16(35, 126);
            break;
        case TRIANGLE_TEXTURE_MINING1:
            upper = Point16(17, 48);
            left = Point16(0, 78);
            right = Point16(35, 78);
            break;
        case TRIANGLE_TEXTURE_SNOW:
            if(isRSU)
            {
                upper = Point16(17, 0);
                left = Point16(0, 30);
                right = Point16(35, 30);
            } else
            {
                upper = Point16(17, 28);
                left = Point16(0, 0);
                right = Point16(37, 0);
            }
            if(mapType == MAP_WINTERLAND)
            {
                if(isRSU)
                {
                    upper2 = Point16(231, 61) + animOffset;
                    left2 = Point16(207, 62) + animOffset;
                    right2 = Point16(223, 78) + animOffset;
                } else
                {
                    upper2 = Point16(224, 79) + animOffset;
                    left2 = Point16(232, 62) + animOffset;
                    right2 = Point16(245, 76) + animOffset;
                }
            }
            break;
        case TRIANGLE_TEXTURE_SWAMP:
            upper = Point16(113, 0);
            left = Point16(96, 30);
            right = Point16(131, 30);
            if(mapType == MAP_WINTERLAND)
            {
                if(isRSU)
                {
                    upper2 = Point16(231, 61) + animOffset;
                    left2 = Point16(207, 62) + animOffset;
                    right2 = Point16(223, 78) + animOffset;
                } else
                {
                    upper2 = Point16(224, 79) + animOffset;
                    left2 = Point16(232, 62) + animOffset;
                    right2 = Point16(245, 76) + animOffset;
                }
            }
            break;
        case TRIANGLE_TEXTURE_STEPPE:
        case TRIANGLE_TEXTURE_STEPPE_:
        case TRIANGLE_TEXTURE_STEPPE__:
        case TRIANGLE_TEXTURE_STEPPE___:
            upper = Point16(65, 0);
            left = Point16(48, 30);
            right = Point16(83, 30);
            break;
        case TRIANGLE_TEXTURE_WATER:
        case TRIANGLE_TEXTURE_WATER_:
        case TRIANGLE_TEXTURE_WATER__:
            if(isRSU)
            {
                upper = Point16(231, 61) + animOffset;
                left = Point16(207, 62) + animOffset;
                right = Point16(223, 78) + animOffset;
            } else
            {
                upper = Point16(224, 79) + animOffset;
                left = Point16(232, 62) + animOffset;
                right = Point16(245, 76) + animOffset;
            }
            break;
        case TRIANGLE_TEXTURE_MEADOW1:
            upper = Point16(65, 96);
            left = Point16(48, 126);
            right = Point16(83, 126);
            break;
        case TRIANGLE_TEXTURE_MEADOW2:
            upper = Point16(113, 96);
            left = Point16(96, 126);
            right = Point16(131, 126);
            break;
        case TRIANGLE_TEXTURE_MEADOW3:
            upper = Point16(161, 96);
            left = Point16(144, 126);
            right = Point16(179, 126);
            break;
        case TRIANGLE_TEXTURE_MINING2:
            upper = Point16(65, 48);
            left = Point16(48, 78);
            right = Point16(83, 78);
            break;
        case TRIANGLE_TEXTURE_MINING3:
            upper = Point16(113, 48);
            left = Point16(96, 78);
            right = Point16(131, 78);
            break;
        case TRIANGLE_TEXTURE_MINING4:
            upper = Point16(161, 48);
            left = Point16(144, 78);
            right = Point16(179, 78);
            break;
        case TRIANGLE_TEXTURE_STEPPE_MEADOW2:
            upper = Point16(17, 144);
            left = Point16(0, 174);
            right = Point16(35, 174);
            break;
        case TRIANGLE_TEXTURE_FLOWER:
            upper = Point16(161, 0);
            left = Point16(144, 30);
            right = Point16(179, 30);
            break;
        case TRIANGLE_TEXTURE_LAVA:
            if(isRSU)
            {
                upper = Point16(231, 117) + animOffset;
                left = Point16(207, 118) + animOffset;
                right = Point16(223, 134) + animOffset;
            } else
            {
                upper = Point16(224, 135) + animOffset;
                left = Point16(232, 118) + animOffset;
                right = Point16(245, 132) + animOffset;
            }
            break;
        case TRIANGLE_TEXTURE_MINING_MEADOW:
            upper = Point16(65, 144);
            left = Point16(48, 174);
            right = Point16(83, 174);
            break;
        default: // TRIANGLE_TEXTURE_FLOWER
            upper = Point16(161, 0);
            left = Point16(144, 30);
            right = Point16(179, 30);
            break;
    }
}

void CSurface::DrawTriangle(SDL_Surface* display, const DisplayRectangle& displayRect, const bobMAP& myMap,
                            MapType type, const MapNode& P1, const MapNode& P2, const MapNode& P3)
{
    Point32 p1(P1.x, P1.y);
    Point32 p2(P2.x, P2.y);
    Point32 p3(P3.x, P3.y);
    // prevent drawing triangles that are not shown, but draw objects reaching into the view
    if(!GetAdjustedPoints(displayRect, drawTextures ? 0 : objectMarginPx, p1, p2, p3))
        return;

    // for moving water, lava, objects and so on
    // This is very tricky: there are ice floes in the winterland and the water under this floes is moving.
    // I don't know how this works in original settlers 2 but i solved it this way:
    // i texture the triangle with normal water and then draw the floe over it. To Extract the floe
    // from it's surrounded water, i use this color keys below. These are the color values for the water texture.
    // I wrote a special SGE-Function that uses these color keys and ignores them in the Surf_Tileset.
    static std::array<Uint32, 5> colorkeys = {14191, 14195, 13167, 13159, 11119};
    static int texture_move = 0;
    static int roundCount = 0;
    static Uint32 roundTimeObjects = SDL_GetTicks();
    static Uint32 roundTimeTextures = SDL_GetTicks();
    if(SDL_GetTicks() - roundTimeObjects > 30)
    {
        roundTimeObjects = SDL_GetTicks();
        if(roundCount >= 7)
            roundCount = 0;
        else
            roundCount++;
    }
    if(SDL_GetTicks() - roundTimeTextures > 170)
    {
        roundTimeTextures = SDL_GetTicks();
        texture_move++;
        if(texture_move > 14)
            texture_move = 0;
    }

    SDL_Surface* Surf_Tileset;
    switch(type)
    {
        case MAP_GREENLAND:
        default:
            Surf_Tileset = global::bmpArray[global::s2->getMapObj()->getBitsPerPixel() == 8 ? TILESET_GREENLAND_8BPP :
                                                                                              TILESET_GREENLAND_32BPP]
                             .surface.get();
            break;
        case MAP_WASTELAND:
            Surf_Tileset = global::bmpArray[global::s2->getMapObj()->getBitsPerPixel() == 8 ? TILESET_WASTELAND_8BPP :
                                                                                              TILESET_WASTELAND_32BPP]
                             .surface.get();
            break;
        case MAP_WINTERLAND:
            Surf_Tileset = global::bmpArray[global::s2->getMapObj()->getBitsPerPixel() == 8 ? TILESET_WINTERLAND_8BPP :
                                                                                              TILESET_WINTERLAND_32BPP]
                             .surface.get();
            break;
    }

    bool const isRSU = p1.y < p2.y;

    if(drawTextures)
    {
        // upper2, ..... are for special use in winterland.
        Point16 upper, left, right, upper2, left2, right2;
        auto const texture =
          TriangleTerrainType((isRSU ? P1.rsuTexture : P2.usdTexture) & 0x3F); // Mask out the flags, e.g. for harbors
        GetTerrainTextureCoords(type, texture, isRSU, texture_move, upper, left, right, upper2, left2, right2);

        // draw the triangle
        // do not shade water and lava
        if(const auto* terrainDesc = getTerrainDesc(myMap, texture);
           terrainDesc && (terrainDesc->kind == TerrainKind::Water || terrainDesc->kind == TerrainKind::Lava))
            sge_TexturedTrigon(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset, upper.x, upper.y, left.x,
                               left.y, right.x, right.y);
        else
        {
            // draw special winterland textures with moving water (ice floe textures)
            if(type == MAP_WINTERLAND && (texture == TRIANGLE_TEXTURE_SNOW || texture == TRIANGLE_TEXTURE_SWAMP))
            {
                sge_TexturedTrigon(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset, upper2.x, upper2.y,
                                   left2.x, left2.y, right2.x, right2.y);
                if(global::s2->getMapObj()->getBitsPerPixel() == 8)
                    sge_PreCalcFadedTexturedTrigonColorKeys(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset,
                                                            upper.x, upper.y, left.x, left.y, right.x, right.y,
                                                            P1.shading << 8, P2.shading << 8, P3.shading << 8,
                                                            gouData[type], colorkeys.data(), colorkeys.size());
                else
                    sge_FadedTexturedTrigonColorKeys(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset, upper.x,
                                                     upper.y, left.x, left.y, right.x, right.y, P1.i, P2.i, P3.i,
                                                     colorkeys.data(), colorkeys.size());
            } else
            {
                if(global::s2->getMapObj()->getBitsPerPixel() == 8)
                    sge_PreCalcFadedTexturedTrigon(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset, upper.x,
                                                   upper.y, left.x, left.y, right.x, right.y, P1.shading << 8,
                                                   P2.shading << 8, P3.shading << 8, gouData[type]);
                else
                    sge_FadedTexturedTrigon(display, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Surf_Tileset, upper.x, upper.y,
                                            left.x, left.y, right.x, right.y, P1.i, P2.i, P3.i);
            }
        }
        return;
    }

    // blit borders
    /// PRIORITY FROM HIGH TO LOW: SNOW, MINING_MEADOW, STEPPE, STEPPE_MEADOW2, MINING, MEADOW, FLOWER, STEPPE_MEADOW1,
    /// SWAMP, WATER, LAVA
    if(global::s2->getMapObj()->getRenderBorders())
    {
        // RSU-Triangle
        if(isRSU)
        {
            // left upper / right lower edge - therefore get the usd-texture from left to compare
            Uint16 col = (P1.VertexX - 1 < 0 ? myMap.width - 1 : P1.VertexX - 1);
            MapNode tempP = myMap.getVertex(col, P1.VertexY);

            SDL_Rect BorderRect;
            auto borderSide = CalcBorders(myMap, tempP.usdTexture, P1.rsuTexture, BorderRect);
            if(borderSide != BorderPreference::None)
            {
                Point16 tmpP1{p1}, tmpP2{p2};
                Point32 thirdPt;
                if(borderSide == BorderPreference::LeftTop)
                    thirdPt = p3;
                else
                {
                    tmpP1 += Point16(1, 0);
                    tmpP2 += Point16(1, 0);
                    thirdPt = myMap.nearestCopy(Point32(tempP.x, tempP.y) - displayRect.getOrigin(), p1);
                }
                Point16 tipPt{(p1 + p2 + thirdPt) / 3};

                if(global::s2->getMapObj()->getBitsPerPixel() == 8)
                    DrawPreCalcFadedTexturedTrigon(display, tmpP1, tmpP2, tipPt, Surf_Tileset, BorderRect,
                                                   P1.shading << 8, P2.shading << 8, gouData[type]);
                else
                    DrawFadedTexturedTrigon(display, tmpP1, tmpP2, tipPt, Surf_Tileset, BorderRect, P1.i, P2.i);
            }
        }
        // USD-Triangle
        else
        {
            SDL_Rect BorderRect;
            // left lower / right upper
            auto borderSide = CalcBorders(myMap, P2.rsuTexture, P2.usdTexture, BorderRect);

            if(borderSide != BorderPreference::None)
            {
                Uint16 col = (P1.VertexX - 1 < 0 ? myMap.width - 1 : P1.VertexX - 1);
                MapNode tempP = myMap.getVertex(col, P1.VertexY);

                Point16 tmpP1{p1}, tmpP2{p2};
                Point32 thirdPt;
                if(borderSide == BorderPreference::LeftTop)
                {
                    thirdPt = p3;
                    tmpP1 -= Point16(1, 0);
                    tmpP2 -= Point16(1, 0);
                } else
                {
                    thirdPt = myMap.nearestCopy(Point32(tempP.x, tempP.y) - displayRect.getOrigin(), p1);
                }

                Point16 tipPt{(p1 + p2 + thirdPt) / 3};

                if(global::s2->getMapObj()->getBitsPerPixel() == 8)
                    DrawPreCalcFadedTexturedTrigon(display, tmpP1, tmpP2, tipPt, Surf_Tileset, BorderRect,
                                                   P1.shading << 8, P2.shading << 8, gouData[type]);
                else
                    DrawFadedTexturedTrigon(display, tmpP1, tmpP2, tipPt, Surf_Tileset, BorderRect, P1.i, P2.i);
            }

            // top / bottom - therefore get the rsu-texture one line above to compare
            Uint16 row = (P2.VertexY - 1 < 0 ? myMap.height - 1 : P2.VertexY - 1);
            Uint16 col = (P2.VertexY % 2 == 0 ? P2.VertexX : (P2.VertexX + 1 > myMap.width - 1 ? 0 : P2.VertexX + 1));
            MapNode tempP = myMap.getVertex(col, row);

            borderSide = CalcBorders(myMap, tempP.rsuTexture, P2.usdTexture, BorderRect);
            if(borderSide != BorderPreference::None)
            {
                Point32 thirdPt;
                if(borderSide == BorderPreference::LeftTop)
                    thirdPt = p1;
                else
                {
                    thirdPt = myMap.nearestCopy(Point32(tempP.x, tempP.y) - displayRect.getOrigin(), p2);
                }
                Point16 tipPt{(p2 + p3 + thirdPt) / 3};

                if(global::s2->getMapObj()->getBitsPerPixel() == 8)
                    DrawPreCalcFadedTexturedTrigon(display, Point16(p2), Point16(p3), tipPt, Surf_Tileset, BorderRect,
                                                   P2.shading << 8, P3.shading << 8, gouData[type]);
                else
                    DrawFadedTexturedTrigon(display, Point16(p2), Point16(p3), tipPt, Surf_Tileset, BorderRect, P2.i,
                                            P3.i);
            }
        }
    }

    // blit picture to vertex (trees, animals, buildings and so on) --> BUT ONLY AT node1 ON RIGHTSIDEUP-TRIANGLES

    // blit objects
    if(!isRSU)
    {
        int objIdx = 0;
        int shadowIdx = -1;
        switch(P2.objectInfo)
        {
            // tree
            case 0xC4:
                if(P2.objectType >= 0x30 && P2.objectType <= 0x37)
                {
                    const int frame =
                      (P2.objectType - 0x30) + ((P2.objectType + roundCount > 0x37) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_PINE + frame;
                    shadowIdx = MAPPIC_TREE_PINE_SHADOW + frame;
                } else if(P2.objectType >= 0x70 && P2.objectType <= 0x77)
                {
                    const int frame =
                      (P2.objectType - 0x70) + ((P2.objectType + roundCount > 0x77) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_BIRCH + frame;
                    shadowIdx = MAPPIC_TREE_BIRCH_SHADOW + frame;
                } else if(P2.objectType >= 0xB0 && P2.objectType <= 0xB7)
                {
                    const int frame =
                      (P2.objectType - 0xB0) + ((P2.objectType + roundCount > 0xB7) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_OAK + frame;
                    shadowIdx = MAPPIC_TREE_OAK_SHADOW + frame;
                } else if(P2.objectType >= 0xF0 && P2.objectType <= 0xF7)
                {
                    const int frame =
                      (P2.objectType - 0xF0) + ((P2.objectType + roundCount > 0xF7) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_PALM1 + frame;
                    shadowIdx = MAPPIC_TREE_PALM1_SHADOW + frame;
                }
                break;
            // tree
            case 0xC5:
                if(P2.objectType >= 0x30 && P2.objectType <= 0x37)
                {
                    const int frame =
                      (P2.objectType - 0x30) + ((P2.objectType + roundCount > 0x37) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_PALM2 + frame;
                    shadowIdx = MAPPIC_TREE_PALM2_SHADOW + frame;
                } else if(P2.objectType >= 0x70 && P2.objectType <= 0x77)
                {
                    const int frame =
                      (P2.objectType - 0x70) + ((P2.objectType + roundCount > 0x77) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_PINEAPPLE + frame;
                    shadowIdx = MAPPIC_TREE_PINEAPPLE_SHADOW + frame;
                } else if(P2.objectType >= 0xB0 && P2.objectType <= 0xB7)
                {
                    const int frame =
                      (P2.objectType - 0xB0) + ((P2.objectType + roundCount > 0xB7) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_CYPRESS + frame;
                    shadowIdx = MAPPIC_TREE_CYPRESS_SHADOW + frame;
                } else if(P2.objectType >= 0xF0 && P2.objectType <= 0xF7)
                {
                    const int frame =
                      (P2.objectType - 0xF0) + ((P2.objectType + roundCount > 0xF7) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_CHERRY + frame;
                    shadowIdx = MAPPIC_TREE_CHERRY_SHADOW + frame;
                }
                break;
            // tree
            case 0xC6:
                if(P2.objectType >= 0x30 && P2.objectType <= 0x37)
                {
                    const int frame =
                      (P2.objectType - 0x30) + ((P2.objectType + roundCount > 0x37) ? (roundCount - 7) : roundCount);
                    objIdx = MAPPIC_TREE_FIR + frame;
                    shadowIdx = MAPPIC_TREE_FIR_SHADOW + frame;
                }
                break;
            // landscape
            case 0xC8:
                switch(P2.objectType)
                {
                    case 0x00:
                        objIdx = MAPPIC_MUSHROOM1;
                        shadowIdx = MAPPIC_MUSHROOM1_SHADOW;
                        break;
                    case 0x01:
                        objIdx = MAPPIC_MUSHROOM2;
                        shadowIdx = MAPPIC_MUSHROOM2_SHADOW;
                        break;
                    case 0x02:
                        objIdx = MAPPIC_STONE1;
                        shadowIdx = MAPPIC_STONE1_SHADOW;
                        break;
                    case 0x03:
                        objIdx = MAPPIC_STONE2;
                        shadowIdx = MAPPIC_STONE2_SHADOW;
                        break;
                    case 0x04:
                        objIdx = MAPPIC_STONE3;
                        shadowIdx = MAPPIC_STONE3_SHADOW;
                        break;
                    case 0x05:
                        objIdx = MAPPIC_TREE_TRUNK_DEAD;
                        shadowIdx = MAPPIC_TREE_TRUNK_DEAD_SHADOW;
                        break;
                    case 0x06:
                        objIdx = MAPPIC_TREE_DEAD;
                        shadowIdx = MAPPIC_TREE_DEAD_SHADOW;
                        break;
                    case 0x07:
                        objIdx = MAPPIC_BONE1;
                        shadowIdx = MAPPIC_BONE1_SHADOW;
                        break;
                    case 0x08:
                        objIdx = MAPPIC_BONE2;
                        shadowIdx = MAPPIC_BONE2_SHADOW;
                        break;
                    case 0x09:
                        objIdx = MAPPIC_FLOWERS;
                        shadowIdx = MAPPIC_FLOWERS_SHADOW;
                        break;
                    case 0x10:
                        objIdx = MAPPIC_BUSH2;
                        shadowIdx = MAPPIC_BUSH2_SHADOW;
                        break;
                    case 0x11:
                        objIdx = MAPPIC_BUSH3;
                        shadowIdx = MAPPIC_BUSH3_SHADOW;
                        break;
                    case 0x12:
                        objIdx = MAPPIC_BUSH4;
                        shadowIdx = MAPPIC_BUSH4_SHADOW;
                        break;

                    case 0x0A:
                        objIdx = MAPPIC_BUSH1;
                        shadowIdx = MAPPIC_BUSH1_SHADOW;
                        break;

                    case 0x0C:
                        objIdx = MAPPIC_CACTUS1;
                        shadowIdx = MAPPIC_CACTUS1_SHADOW;
                        break;
                    case 0x0D:
                        objIdx = MAPPIC_CACTUS2;
                        shadowIdx = MAPPIC_CACTUS2_SHADOW;
                        break;
                    case 0x0E:
                        objIdx = MAPPIC_SHRUB1;
                        shadowIdx = MAPPIC_SHRUB1_SHADOW;
                        break;
                    case 0x0F:
                        objIdx = MAPPIC_SHRUB2;
                        shadowIdx = MAPPIC_SHRUB2_SHADOW;
                        break;

                    case 0x13:
                        objIdx = MAPPIC_SHRUB3;
                        shadowIdx = MAPPIC_SHRUB3_SHADOW;
                        break;
                    case 0x14:
                        objIdx = MAPPIC_SHRUB4;
                        shadowIdx = MAPPIC_SHRUB4_SHADOW;
                        break;

                    case 0x16:
                        objIdx = MAPPIC_DOOR;
                        shadowIdx = MAPPIC_DOOR_SHADOW;
                        break;

                    case 0x18:
                        objIdx = MIS1BOBS_STONE1;
                        shadowIdx = MIS1BOBS_STONE1_SHADOW;
                        break;
                    case 0x19:
                        objIdx = MIS1BOBS_STONE2;
                        shadowIdx = MIS1BOBS_STONE2_SHADOW;
                        break;
                    case 0x1A:
                        objIdx = MIS1BOBS_STONE3;
                        shadowIdx = MIS1BOBS_STONE3_SHADOW;
                        break;
                    case 0x1B:
                        objIdx = MIS1BOBS_STONE4;
                        shadowIdx = MIS1BOBS_STONE4_SHADOW;
                        break;
                    case 0x1C:
                        objIdx = MIS1BOBS_STONE5;
                        shadowIdx = MIS1BOBS_STONE5_SHADOW;
                        break;
                    case 0x1D:
                        objIdx = MIS1BOBS_STONE6;
                        shadowIdx = MIS1BOBS_STONE6_SHADOW;
                        break;
                    case 0x1E:
                        objIdx = MIS1BOBS_STONE7;
                        shadowIdx = MIS1BOBS_STONE7_SHADOW;
                        break;

                    case 0x22:
                        objIdx = MAPPIC_MUSHROOM3;
                        shadowIdx = MAPPIC_MUSHROOM3_SHADOW;
                        break;

                    case 0x25:
                        objIdx = MAPPIC_PEBBLE1;
                        shadowIdx = MAPPIC_PEBBLE1_SHADOW;
                        break;
                    case 0x26:
                        objIdx = MAPPIC_PEBBLE2;
                        shadowIdx = MAPPIC_PEBBLE2_SHADOW;
                        break;
                    case 0x27:
                        objIdx = MAPPIC_PEBBLE3;
                        shadowIdx = MAPPIC_PEBBLE3_SHADOW;
                        break;
                    default: break;
                }
                break;
            // stone
            case 0xCC:
                objIdx = MAPPIC_GRANITE_1_1 + (P2.objectType - 0x01);
                shadowIdx = MAPPIC_GRANITE_1_1_SHADOW + (P2.objectType - 0x01);
                break;
            // stone
            case 0xCD:
                objIdx = MAPPIC_GRANITE_2_1 + (P2.objectType - 0x01);
                shadowIdx = MAPPIC_GRANITE_2_1_SHADOW + (P2.objectType - 0x01);
                break;
            // headquarter
            case 0x80: // node2.objectType is the number of the player beginning with 0x00
                       //%7 cause in the original game there are only 7 players and 7 different flags
                objIdx = FLAG_BLUE_DARK + P2.objectType % 7;
                break;

            default: break;
        }
        // Alpha-blended shadows only work on the 32bpp map surface (not the experimental 8bpp paletted mode)
        if(shadowIdx >= 0 && display->format->BitsPerPixel == 32)
            Draw(display, global::shadowArray[shadowIdx].surface, (int)(p2.x - global::shadowArray[shadowIdx].nx),
                 (int)(p2.y - global::shadowArray[shadowIdx].ny));
        if(objIdx != 0)
            Draw(display, global::bmpArray[objIdx].surface, (int)(p2.x - global::bmpArray[objIdx].nx),
                 (int)(p2.y - global::bmpArray[objIdx].ny));
    }

    // blit resources
    if(!isRSU)
    {
        if(P2.resource >= 0x41 && P2.resource <= 0x47)
        {
            for(char i = 0x41; i <= P2.resource; i++)
                Draw(display, global::bmpArray[PICTURE_RESOURCE_COAL].surface,
                     (int)(p2.x - global::bmpArray[PICTURE_RESOURCE_COAL].nx),
                     (int)(p2.y - global::bmpArray[PICTURE_RESOURCE_COAL].ny - (4 * (i - 0x40))));
        } else if(P2.resource >= 0x49 && P2.resource <= 0x4F)
        {
            for(char i = 0x49; i <= P2.resource; i++)
                Draw(display, global::bmpArray[PICTURE_RESOURCE_ORE].surface,
                     (int)(p2.x - global::bmpArray[PICTURE_RESOURCE_ORE].nx),
                     (int)(p2.y - global::bmpArray[PICTURE_RESOURCE_ORE].ny - (4 * (i - 0x48))));
        }
        if(P2.resource >= 0x51 && P2.resource <= 0x57)
        {
            for(char i = 0x51; i <= P2.resource; i++)
                Draw(display, global::bmpArray[PICTURE_RESOURCE_GOLD].surface,
                     (int)(p2.x - global::bmpArray[PICTURE_RESOURCE_GOLD].nx),
                     (int)(p2.y - global::bmpArray[PICTURE_RESOURCE_GOLD].ny - (4 * (i - 0x50))));
        }
        if(P2.resource >= 0x59 && P2.resource <= 0x5F)
        {
            for(char i = 0x59; i <= P2.resource; i++)
                Draw(display, global::bmpArray[PICTURE_RESOURCE_GRANITE].surface,
                     (int)(p2.x - global::bmpArray[PICTURE_RESOURCE_GRANITE].nx),
                     (int)(p2.y - global::bmpArray[PICTURE_RESOURCE_GRANITE].ny - (4 * (i - 0x58))));
        }
        // blit animals
        if(P2.animal > 0x00 && P2.animal <= 0x06)
        {
            Draw(display, global::bmpArray[PICTURE_SMALL_BEAR + P2.animal].surface,
                 (int)(p2.x - global::bmpArray[PICTURE_SMALL_BEAR + P2.animal].nx),
                 (int)(p2.y - global::bmpArray[PICTURE_SMALL_BEAR + P2.animal].ny));
        }
    }

    // blit buildings
    if(global::s2->getMapObj()->getRenderBuildHelp())
    {
        if(!isRSU)
        {
            switch(P2.build % 8)
            {
                case 0x01:
                    Draw(display, global::bmpArray[MAPPIC_FLAG].surface, (int)(p2.x - global::bmpArray[MAPPIC_FLAG].nx),
                         (int)(p2.y - global::bmpArray[MAPPIC_FLAG].ny));
                    break;
                case 0x02:
                    Draw(display, global::bmpArray[MAPPIC_HOUSE_SMALL].surface,
                         (int)(p2.x - global::bmpArray[MAPPIC_HOUSE_SMALL].nx),
                         (int)(p2.y - global::bmpArray[MAPPIC_HOUSE_SMALL].ny));
                    break;
                case 0x03:
                    Draw(display, global::bmpArray[MAPPIC_HOUSE_MIDDLE].surface,
                         (int)(p2.x - global::bmpArray[MAPPIC_HOUSE_MIDDLE].nx),
                         (int)(p2.y - global::bmpArray[MAPPIC_HOUSE_MIDDLE].ny));
                    break;
                case 0x04:
                    if(P2.rsuTexture & 0x40)
                        Draw(display, global::bmpArray[MAPPIC_HOUSE_HARBOUR].surface,
                             (int)(p2.x - global::bmpArray[MAPPIC_HOUSE_HARBOUR].nx),
                             (int)(p2.y - global::bmpArray[MAPPIC_HOUSE_HARBOUR].ny));
                    else
                        Draw(display, global::bmpArray[MAPPIC_HOUSE_BIG].surface,
                             (int)(p2.x - global::bmpArray[MAPPIC_HOUSE_BIG].nx),
                             (int)(p2.y - global::bmpArray[MAPPIC_HOUSE_BIG].ny));
                    break;
                case 0x05:
                    Draw(display, global::bmpArray[MAPPIC_MINE].surface, (int)(p2.x - global::bmpArray[MAPPIC_MINE].nx),
                         (int)(p2.y - global::bmpArray[MAPPIC_MINE].ny));
                    break;
                default: break;
            }
        }
    }
}

void CSurface::get_nodeVectors(bobMAP& myMap)
{
    // prepare triangle field
    int height = myMap.height;
    int width = myMap.width;
    IntVector tempP2, tempP3;

    // get flat vectors
    for(int j = 0; j < height - 1; j++)
    {
        if(j % 2 == 0)
        {
            // vector of first triangle, whose lower left vertex is the last vertex of the next row in the map copy
            // to the left
            tempP2.x = myMap.getVertex(width - 1, j + 1).x - myMap.width_pixel;
            tempP2.y = myMap.getVertex(width - 1, j + 1).y;
            tempP2.z = myMap.getVertex(width - 1, j + 1).z;
            myMap.getVertex(0, j).flatVector = get_flatVector(myMap.getVertex(0, j), tempP2, myMap.getVertex(0, j + 1));

            for(int i = 1; i < width; i++)
                myMap.getVertex(i, j).flatVector =
                  get_flatVector(myMap.getVertex(i, j), myMap.getVertex(i - 1, j + 1), myMap.getVertex(i, j + 1));
        } else
        {
            for(int i = 0; i < width - 1; i++)
                myMap.getVertex(i, j).flatVector =
                  get_flatVector(myMap.getVertex(i, j), myMap.getVertex(i, j + 1), myMap.getVertex(i + 1, j + 1));

            // vector of last triangle
            tempP3.x = myMap.getVertex(width - 1, j + 1).x + triangleWidth;
            tempP3.y = myMap.getVertex(0, j + 1).y;
            tempP3.z = myMap.getVertex(0, j + 1).z;
            myMap.getVertex(width - 1, j).flatVector =
              get_flatVector(myMap.getVertex(width - 1, j), myMap.getVertex(width - 1, j + 1), tempP3);
        }
    }
    // flat vectors of last line
    for(int i = 0; i < width - 1; i++)
    {
        tempP2 = myMap.getVertex(i, 0);
        tempP2.y += height * triangleHeight;
        tempP3 = myMap.getVertex(i + 1, 0);
        tempP3.y += height * triangleHeight;
        myMap.getVertex(i, height - 1).flatVector = get_flatVector(myMap.getVertex(i, height - 1), tempP2, tempP3);
    }
    // vector of last Triangle
    tempP2 = myMap.getVertex(width - 1, 0);
    tempP2.y += height * triangleHeight;
    tempP3.x = myMap.getVertex(width - 1, 0).x + triangleWidth;
    tempP3.y = height * triangleHeight + myMap.getVertex(0, 0).y;
    tempP3.z = myMap.getVertex(0, 0).z;
    myMap.getVertex(width - 1, height - 1).flatVector =
      get_flatVector(myMap.getVertex(width - 1, height - 1), tempP2, tempP3);

    // now get the vector at each node and save it to myMap.getVertex(j*width+i, 0).normVector
    for(int j = 0; j < height; j++)
    {
        if(j % 2 == 0)
        {
            for(int i = 0; i < width; i++)
            {
                MapNode& curVertex = myMap.getVertex(i, j);
                int iM1 = (i == 0 ? width - 1 : i - 1);
                if(j == 0) // first line
                    curVertex.normVector =
                      get_nodeVector(myMap.getVertex(iM1, height - 1).flatVector,
                                     myMap.getVertex(i, height - 1).flatVector, curVertex.flatVector);
                else
                    curVertex.normVector = get_nodeVector(myMap.getVertex(iM1, j - 1).flatVector,
                                                          myMap.getVertex(i, j - 1).flatVector, curVertex.flatVector);
                curVertex.i = get_LightIntensity(curVertex.normVector);
            }
        } else
        {
            for(int i = 0; i < width; i++)
            {
                MapNode& curVertex = myMap.getVertex(i, j);
                int iP1 = (i + 1 == width ? 0 : i + 1);

                curVertex.normVector = get_nodeVector(myMap.getVertex(i, j - 1).flatVector,
                                                      myMap.getVertex(iP1, j - 1).flatVector, curVertex.flatVector);
                curVertex.i = get_LightIntensity(curVertex.normVector);
            }
        }
    }
}

Sint32 CSurface::get_LightIntensity(const vector& node)
{
    // we calculate the light intensity right now
    float I, Ip = 1.1f, kd = 1, light_const = 1.0f;
    vector L = {-10, 5, 0.5f};
    L = get_normVector(L);
    I = Ip * kd * (node.x * L.x + node.y * L.y + node.z * L.z) + light_const;
    return (Sint32)(I * pow(2, 16));
}

vector CSurface::get_nodeVector(const vector& v1, const vector& v2, const vector& v3)
{
    vector node;
    // dividing through 3 is not necessary cause normal vector would be the same
    node.x = v1.x + v2.x + v3.x;
    node.y = v1.y + v2.y + v3.y;
    node.z = v1.z + v2.z + v3.z;
    node = get_normVector(node);
    return node;
}

vector CSurface::get_normVector(const vector& v)
{
    vector normal;
    auto length = static_cast<float>(sqrt(pow(v.x, 2) + pow(v.y, 2) + pow(v.z, 2)));
    // in case vector length equals 0 (should not happen)
    if(std::abs(length) < 1e-20f)
    {
        normal.x = 0;
        normal.y = 0;
        normal.z = 1;
    } else
    {
        normal = v;
        normal.x /= length;
        normal.y /= length;
        normal.z /= length;
    }

    return normal;
}

vector CSurface::get_flatVector(const IntVector& P1, const IntVector& P2, const IntVector& P3)
{
    // vector components
    float vax, vay, vaz, vbx, vby, vbz;
    // cross product
    vector cross;

    vax = static_cast<float>(P1.x - P2.x);
    vay = static_cast<float>(P1.y - P2.y);
    vaz = static_cast<float>(P1.z - P2.z);
    vbx = static_cast<float>(P3.x - P2.x);
    vby = static_cast<float>(P3.y - P2.y);
    vbz = static_cast<float>(P3.z - P2.z);

    cross.x = (vay * vbz - vaz * vby);
    cross.y = (vaz * vbx - vax * vbz);
    cross.z = (vax * vby - vay * vbx);
    // normalize
    cross = get_normVector(cross);

    return cross;
}

void CSurface::update_shading(bobMAP& myMap, Position pos)
{
    update_flatVectors(myMap, pos);
    update_nodeVector(myMap, pos);

    // Rows above and below are shifted by half a triangle, so the x of the diagonal neighbors depends on the row
    const bool even = (pos.y % 2 == 0);
    const int diagLeftX = pos.x - (even ? 1 : 0);
    const int diagRightX = pos.x + (even ? 0 : 1);

    // The normals of the six surrounding vertices change as well
    // clang-format off
    for(const Position neighbor : {
              Position(diagLeftX, pos.y - 1), Position(diagRightX, pos.y - 1),
              Position(pos.x - 1, pos.y),     Position(pos.x + 1, pos.y),
              Position(diagLeftX, pos.y + 1), Position(diagRightX, pos.y + 1)
          })
    {
        update_nodeVector(myMap, wrapIntoMap(myMap, neighbor));
    }
    // clang-format on
}

void CSurface::update_flatVectors(bobMAP& myMap, Position pos)
{
    MapNode& middle = myMap.getVertex(pos.x, pos.y);

    // Position of a vertex in the map copy closest to the middle vertex, so that triangles crossing the map edge keep
    // their shape
    const auto nearMiddle = [&](const MapNode& node) {
        const Point32 nearestPos = myMap.nearestCopy(Point32(node.x, node.y), Point32(middle.x, middle.y));
        return IntVector{nearestPos.x, nearestPos.y, node.z};
    };
    // Each vertex stores the normal of the triangle below it, which has this vertex as its top corner
    const auto updateTriangle = [&](MapNode& top, const MapNode& lowerLeft, const MapNode& lowerRight) {
        top.flatVector = get_flatVector(nearMiddle(top), nearMiddle(lowerLeft), nearMiddle(lowerRight));
    };
    const auto vertexAt = [&](int x, int y) -> MapNode& { return myMap.getVertex(wrapIntoMap(myMap, Position(x, y))); };

    // Rows above and below are shifted by half a triangle, so the x of the diagonal neighbors depends on the row
    const bool even = (pos.y % 2 == 0);
    const int diagLeftX = pos.x - (even ? 1 : 0);
    const int diagRightX = pos.x + (even ? 0 : 1);

    // Triangle to the upper left
    updateTriangle(vertexAt(diagLeftX, pos.y - 1), vertexAt(pos.x - 1, pos.y), middle);
    // Triangle to the upper right
    updateTriangle(vertexAt(diagRightX, pos.y - 1), middle, vertexAt(pos.x + 1, pos.y));
    // Triangle below
    updateTriangle(middle, vertexAt(diagLeftX, pos.y + 1), vertexAt(diagRightX, pos.y + 1));
}

void CSurface::update_nodeVector(bobMAP& myMap, Position pos)
{
    int j = pos.y;
    int i = pos.x;
    int width = myMap.width;
    int height = myMap.height;

    if(j % 2 == 0)
    {
        MapNode& curVertex = myMap.getVertex(i, j);
        int iM1 = (i == 0 ? width - 1 : i - 1);
        if(j == 0) // first line
            curVertex.normVector = get_nodeVector(myMap.getVertex(iM1, height - 1).flatVector,
                                                  myMap.getVertex(i, height - 1).flatVector, curVertex.flatVector);
        else
            curVertex.normVector = get_nodeVector(myMap.getVertex(iM1, j - 1).flatVector,
                                                  myMap.getVertex(i, j - 1).flatVector, curVertex.flatVector);
        curVertex.i = get_LightIntensity(curVertex.normVector);
    } else
    {
        MapNode& curVertex = myMap.getVertex(i, j);
        int iP1 = (i + 1 == width ? 0 : i + 1);

        curVertex.normVector = get_nodeVector(myMap.getVertex(i, j - 1).flatVector,
                                              myMap.getVertex(iP1, j - 1).flatVector, curVertex.flatVector);
        curVertex.i = get_LightIntensity(curVertex.normVector);
    }
}

float CSurface::absf(float a)
{
    if(a >= 0)
        return a;
    else
        return a * (-1);
}
