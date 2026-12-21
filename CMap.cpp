// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CMap.h"
#include "CGame.h"
#include "CIO/CFile.h"
#include "CIO/CFont.h"
#include "CSurface.h"
#include "CollisionDetection.h"
#include "callbacks.h"
#include "globals.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <string>

void bobMAP::setName(const std::string& newName)
{
    name = newName;
    if(name.size() > 20)
        name.resize(20u);
}
void bobMAP::setAuthor(const std::string& newAuthor)
{
    author = newAuthor;
    if(author.size() > 20)
        author.resize(20);
}

void bobMAP::initVertexCoords()
{
    for(unsigned j = 0; j < height; j++)
    {
        for(unsigned i = 0; i < width; i++)
        {
            MapNode& curVertex = getVertex(i, j);
            curVertex.VertexX = i;
            curVertex.VertexY = j;
        }
    }
    updateVertexCoords();
}

void bobMAP::updateVertexCoords()
{
    width_pixel = width * triangleWidth;
    height_pixel = height * triangleHeight;

    Sint32 b = 0;
    for(unsigned j = 0; j < height; j++)
    {
        // Odd rows are shifted half a triangle to the right
        Sint32 a = 0;
        if(j % 2u == 1u)
            a += triangleWidth / 2u;

        for(unsigned i = 0; i < width; i++)
        {
            MapNode& curVertex = getVertex(i, j);
            curVertex.x = a;
            curVertex.y = b - triangleIncrease * (curVertex.h - GROUND_VERTEX_HEIGHT);
            curVertex.z = triangleIncrease * (curVertex.h - GROUND_VERTEX_HEIGHT);
            a += triangleWidth;
        }
        b += triangleHeight;
    }
}

Point32 bobMAP::nearestCopy(Point32 pos, Point32 ref) const
{
    const Point32 size(width_pixel, height_pixel);
    const Point32 offset = ref - pos + size / 2;
    return pos + Point32(floorDiv(offset.x, size.x), floorDiv(offset.y, size.y)) * size;
}

CMap::CMap(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath)
{
    constructMap(std::move(newMap), filepath);
}

CMap::~CMap()
{
    // Make sure the cursor is unstuck
    stopScrolling();
    destructMap();
}

/// Assign the terrain of the landscape to the terrain IDs used in the map files
static void initTerrainIds(bobMAP& map)
{
    DescIdx<LandscapeDesc> lt(0);
    for(DescIdx<LandscapeDesc> i(0); i.value < global::worldDesc.landscapes.size(); i.value++)
    {
        if(global::worldDesc.get(i).s2Id == map.type)
        {
            lt = i;
            break;
        }
    }
    for(DescIdx<TerrainDesc> i(0); i.value < global::worldDesc.terrain.size(); i.value++)
    {
        const TerrainDesc& t = global::worldDesc.get(i);
        if(t.landscape == lt)
        {
            if(map.s2IdToTerrain.size() <= t.s2Id)
                map.s2IdToTerrain.resize(t.s2Id + 1);
            map.s2IdToTerrain[t.s2Id] = i;
        }
    }
}

void CMap::constructMap(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath)
{
    map = std::move(newMap);
    filepath_ = filepath;
    Surf_Map.reset();
    Surf_RightMenubar.reset();
    displayRect.left = 0;
    displayRect.top = 0;
    displayRect.setSize(global::s2->GameResolution);

    // load the right MAP0x.LST for all pictures
    loadMapPics();

    CSurface::get_nodeVectors(*map);

    // If the resource tool stayed active, it would change the resources of the whole map
    mode = EDITOR_MODE_HEIGHT_RAISE;
    // for safety recalculate build and shadow data and test if fishes and water is correct
    for(int i = 0; i < map->height; i++)
    {
        for(int j = 0; j < map->width; j++)
        {
            modifyBuild(Position(j, i));
            modifyShading(Position(j, i));
            modifyResource(Position(j, i));
        }
    }

    Surf_Map.reset();
    active = true;
    Vertex_ = {10, 10};
    RenderBuildHelp = false;
    RenderBorders = true;
    BitsPerPixel = 32;
    ChangeSection_ = 1;
    lastChangeSection = ChangeSection_;
    ChangeSectionHexagonMode = true;
    VertexFillRSU = true;
    VertexFillUSD = true;
    VertexFillRandom = false;
    VertexActivityRandom = false;
    // calculate the maximum number of vertices for cursor
    VertexCounter = 0;
    for(int i = -MAX_CHANGE_SECTION; i <= MAX_CHANGE_SECTION; i++)
    {
        if(abs(i) % 2 == 0)
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION; j++)
                VertexCounter++;
        else
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION - 1; j++)
                VertexCounter++;
    }
    Vertices.resize(VertexCounter);
    calculateVertices();
    setupVerticesActivity();
    lastMode = EDITOR_MODE_HEIGHT_RAISE;
    modeContent = 0x00;
    modeContent2 = 0x00;
    modify = false;
    MaxRaiseHeight = MAX_VERTEX_HEIGHT;
    MinReduceHeight = MIN_VERTEX_HEIGHT;
    saveCurrentVertices = false;
    undoBuffer.clear();
    redoBuffer.clear();

    // we count the players, cause the original editor writes number of players to header no matter if they are set or
    // not
    int CountPlayers = 0;
    // now for internal reasons save all players to a new array, also players with number greater than 7
    // initalize the internal array
    for(int i = 0; i < MAXPLAYERS; i++)
    {
        PlayerHQx[i] = 0xFFFF;
        PlayerHQy[i] = 0xFFFF;
    }
    // find out player positions
    for(int y = 0; y < map->height; y++)
    {
        for(int x = 0; x < map->width; x++)
        {
            MapNode& curVertex = map->getVertex(x, y);
            if(curVertex.objectInfo == 0x80)
            {
                CountPlayers++;
                // objectType is the number of the player
                if(curVertex.objectType < MAXPLAYERS)
                {
                    PlayerHQx[curVertex.objectType] = x;
                    PlayerHQy[curVertex.objectType] = y;

                    // for compatibility with original settlers 2 save the first 7 player positions to the map header
                    // NOTE: this is already done by map loading, but to prevent inconsistence we do it again this way
                    if(curVertex.objectType < 0x07)
                    {
                        map->HQx[curVertex.objectType] = x;
                        map->HQy[curVertex.objectType] = y;
                    }
                }
            }
        }
    }
    map->player = CountPlayers;

    HorizontalMovementLocked = false;
    VerticalMovementLocked = false;
}

std::unique_ptr<bobMAP> CMap::loadMap(const boost::filesystem::path& filepath)
{
    std::unique_ptr<bobMAP> newMap(static_cast<bobMAP*>(CFile::open_file(filepath, WLD)));
    if(!newMap)
        return nullptr;
    initTerrainIds(*newMap);
    for(const MapNode& node : newMap->vertex)
    {
        if(!getTerrainDesc(*newMap, node.rsuTexture) || !getTerrainDesc(*newMap, node.usdTexture))
            return nullptr;
    }
    return newMap;
}

void CMap::destructMap()
{
    // free all surfaces that MAP0x.LST needed
    unloadMapPics();
    undoBuffer.clear();
    redoBuffer.clear();
    Surf_Map.reset();
    Surf_RightMenubar.reset();
    // free vertex array
    Vertices.clear();
    // free map structure memory
    map.reset();
    filepath_.clear();
}

std::unique_ptr<bobMAP> CMap::generateMap(int width, int height, MapType type, TriangleTerrainType texture, int border,
                                          int border_texture)
{
    auto myMap = std::make_unique<bobMAP>();

    myMap->setName("Ohne Namen");
    myMap->width = width;
    myMap->width_old = width;
    myMap->height = height;
    myMap->height_old = height;
    myMap->type = type;
    myMap->player = 0;
    myMap->setAuthor("Niemand");
    for(int i = 0; i < 7; i++)
    {
        myMap->HQx[i] = 0xFFFF;
        myMap->HQy[i] = 0xFFFF;
    }

    myMap->vertex.resize(myMap->width * myMap->height);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
        {
            MapNode& curVertex = myMap->getVertex(i, j);
            curVertex.h = GROUND_VERTEX_HEIGHT;

            if((j < border || myMap->height - j <= border) || (i < border || myMap->width - i <= border))
            {
                curVertex.rsuTexture = border_texture;
                curVertex.usdTexture = border_texture;
            } else
            {
                curVertex.rsuTexture = texture;
                curVertex.usdTexture = texture;
            }

            // initialize all other blocks -- outcommented blocks are recalculated at map load
            curVertex.road = 0x00;
            curVertex.objectType = 0x00;
            curVertex.objectInfo = 0x00;
            curVertex.animal = 0x00;
            curVertex.unknown1 = 0x00;
            // curVertex.build = 0x00;
            curVertex.unknown2 = 0x07;
            curVertex.unknown3 = 0x00;
            // curVertex.resource = 0x00;
            // curVertex.shading = 0x00;
            curVertex.unknown5 = 0x00;
        }
    }
    myMap->initVertexCoords();
    initTerrainIds(*myMap);

    return myMap;
}

void CMap::rotateMap()
{
    // we allocate memory for the new triangle field but with x equals the height and y equals the width
    std::vector<MapNode> new_vertex(map->vertex.size());

    undoBuffer.clear();
    redoBuffer.clear();

    // copy old to new while permuting x and y
    for(int y = 0; y < map->height; y++)
    {
        for(int x = 0; x < map->width; x++)
        {
            new_vertex[x * map->height + (map->height - 1 - y)] = map->getVertex(x, y);
        }
    }

    // release old map and point to new
    std::swap(map->vertex, new_vertex);

    // permute width and height
    std::swap(map->width, map->height);
    std::swap(map->width_old, map->height_old);

    // permute player positions
    // at first the internal array
    swap(PlayerHQx, PlayerHQy);
    // and now the map array
    swap(map->HQx, map->HQy);

    // recalculate some values
    map->initVertexCoords();
    for(int y = 0; y < map->height; y++)
    {
        for(int x = 0; x < map->width; x++)
        {
            modifyBuild(Position(x, y));
            modifyShading(Position(x, y));
            modifyResource(Position(x, y));
            CSurface::update_shading(*map, Position(x, y));
        }
    }

    // reset mouse and view position to prevent failures
    Vertex_ = {12, 12};
    calculateVertices();
    displayRect.left = 0;
    displayRect.top = 0;
}

/// Sets the terrain of a texture value to that of another one. The flags stay, because they belong to the node.
static void copyTerrain(Uint8& texture, Uint8 sourceTexture)
{
    texture = (texture & ~0x3F) | (sourceTexture & 0x3F);
}

void CMap::MirrorMapOnXAxis()
{
    // Assign (objects etc. of) nodes[y] to nodes[height - y].
    // So the nodes in the middle row and in row 0 are their own mirror images, because the map wraps.
    // The terrain is turned upside down.
    for(int top = 1, bottom = map->height - 1; top <= bottom; top++, bottom--)
    {
        for(int x = 0; x < map->width; x++)
        {
            MapNode& node = map->getVertex(x, bottom);
            node = map->getVertex(x, top);
            // Each node stores the two terrain triangles below it.
            // The triangles below the mirrored node are the flipped triangles above the original node.
            std::array<Point32, 7> topAround;
            calculateVerticesAround(topAround, Position(x, top));
            const MapNode& upperLeft = map->getVertex(topAround[1]);
            const MapNode& upperRight = map->getVertex(topAround[2]);
            copyTerrain(node.rsuTexture, upperLeft.usdTexture);
            copyTerrain(node.usdTexture, upperRight.rsuTexture);
        }
    }

    // recalculate some values
    map->initVertexCoords();
    for(int y = 0; y < map->height; y++)
    {
        for(int x = 0; x < map->width; x++)
        {
            modifyBuild(Position(x, y));
            modifyShading(Position(x, y));
            modifyResource(Position(x, y));
            CSurface::update_shading(*map, Position(x, y));
        }
    }
}

void CMap::MirrorMapOnYAxis()
{
    for(int y = 0; y < map->height; y++)
    {
        // Odd rows are shifted half a triangle to the right, so their mirror image starts one node further left.
        // A node in the middle keeps its data, but its triangle pointing down lies in the right half.
        const int shift = y % 2;
        for(int left = 0, right = map->width - 1 - shift; left <= right; left++, right--)
        {
            // A triangle pointing down lies right of its node, so its mirror image lies left of the mirrored node.
            // In even rows the triangle left of node 0 belongs to the last node, so read it before overwriting it.
            const Uint8 usdTexture = map->getVertex(positiveModulo(left - 1, map->width), y).usdTexture;
            MapNode& node = map->getVertex(right, y);
            node = map->getVertex(left, y);
            copyTerrain(node.usdTexture, usdTexture);
        }
    }

    // recalculate some values
    map->initVertexCoords();
    for(int y = 0; y < map->height; y++)
    {
        for(int x = 0; x < map->width; x++)
        {
            modifyBuild(Position(x, y));
            modifyShading(Position(x, y));
            modifyResource(Position(x, y));
            CSurface::update_shading(*map, Position(x, y));
        }
    }
}

void CMap::loadMapPics()
{
    std::string picFile, palFile;
    switch(map->type)
    {
        case 0:
            picFile = "DATA/MAP00.LST";
            palFile = "GFX/PALETTE/PAL5.BBM";
            break;
        case 1:
            picFile = "DATA/MAP01.LST";
            palFile = "GFX/PALETTE/PAL6.BBM";
            break;
        case 2:
            picFile = "DATA/MAP02.LST";
            palFile = "GFX/PALETTE/PAL7.BBM";
            break;
        default:
            picFile = "DATA/MAP00.LST";
            palFile = "GFX/PALETTE/PAL5.BBM";
            break;
    }
    // make sure the slots for the map pictures and shadows exist (they are destroyed by unloadMapPics)
    // and set the write indices to the first map-pic slots
    global::bmpArray.resize(global::bmpArray.capacity());
    global::shadowArray.resize(global::shadowArray.capacity());
    CFile::setBmpWriteIdx(MAPPIC_FIRST);
    CFile::setShadowWriteIdx(MAPPIC_FIRST_SHADOW);
    CFile::setPalWriteIdx(PAL_MAPxx);
    // load only the palette at this time from MAP0x.LST
    std::cout << "\nLoading palette from file: " << picFile << "...";
    if(!CFile::open_file(global::gameDataFilePath / picFile, LST, true))
    {
        std::cout << "failure\n";
        return;
    }
    std::cout << "ok\n";
    // set the right palette
    CFile::setPalToLastLoaded();
    std::cout << "Loading file: " << picFile << "...";
    if(!CFile::open_file(global::gameDataFilePath / picFile, LST))
    {
        std::cout << "failure\n";
        return;
    }
    std::cout << "ok\n";
    CFile::setPalWriteIdx(PAL_xBBM);
    // load palette file for the map (for precalculated shading)
    std::cout << "Loading palette from file: " << palFile << "...";
    if(!CFile::open_file(global::gameDataFilePath / palFile, BBM, true))
    {
        std::cout << "failure\n";
    } else
        CFile::setPalToLastLoaded();
}

void CMap::unloadMapPics()
{
    // shrink the arrays, this destroys the map pictures and shadows including their surfaces
    // Also reset the write indices, to keep them in bounds
    global::bmpArray.resize(MAPPIC_FIRST);
    CFile::setBmpWriteIdx(MAPPIC_FIRST);
    global::shadowArray.resize(MAPPIC_FIRST_SHADOW);
    CFile::setShadowWriteIdx(MAPPIC_FIRST_SHADOW);
    // set back the palette, cause PALx.BBM is no longer needed
    CFile::setPalActualIdx(PAL_IO);
    CFile::setPalWriteIdx(PAL_IO + 1);

    clearTextureCache();
}

void CMap::moveMap(Position offset)
{
    displayRect.move(offset);
}

void CMap::startScrolling(Position pos)
{
    startScrollPos = pos;
    dragScrolling_ = global::s2->dragScrolling;
    // The cursor stays in place while the mouse motion moves the map
    if(!dragScrolling_)
        SDL_SetRelativeMouseMode(SDL_TRUE);
}

void CMap::stopScrolling()
{
    if(startScrollPos && !dragScrolling_)
    {
        SDL_SetRelativeMouseMode(SDL_FALSE);
        // SDL moved the cursor while the map was scrolled. When another window has the focus, the cursor belongs to it.
        if(SDL_GetKeyboardFocus())
            SDL_WarpMouseInWindow(nullptr, startScrollPos->x, startScrollPos->y);
    }
    startScrollPos = std::nullopt;
}

void CMap::onMouseMotion(const SDL_MouseMotionEvent& motion)
{
    // The right button was released outside of the window or while another one had the focus
    if(!(motion.state & SDL_BUTTON_RMASK))
        stopScrolling();
    // Same for the left button, otherwise we would keep modifying the vertices
    if(!(motion.state & SDL_BUTTON_LMASK))
        stopModifying();
}

void CMap::setMouseData(const SDL_MouseMotionEvent& motion)
{
    // following code important for blitting the right field of the map
    // Are we scrolling? (right mouse button held)
    if(startScrollPos)
    {
        // The map moves by the mouse motion while the cursor stays at the start position.
        // When dragging, the map follows the cursor instead, so the part of the map under it stays there.
        Position offset(motion.xrel, motion.yrel);
        if(dragScrolling_)
            offset = -offset;
        if(HorizontalMovementLocked)
            offset.x = 0;
        if(VerticalMovementLocked)
            offset.y = 0;
        moveMap(offset);
    }

    storeVerticesFromMouse(isCursorFrozen() ? *startScrollPos : Position(motion.x, motion.y), motion.state);
}

void CMap::onLeftMouseDown(const Point32& pos)
{ // find out if user clicked on one of the game menu pictures
    // we start with lower menubar
    const Point32 displaySize(displayRect.getSize());
    if(pos.x >= (displaySize.x / 2 - 236) && pos.x <= (displaySize.x / 2 - 199) && pos.y >= (displaySize.y - 35)
       && pos.y <= (displaySize.y - 3))
    {
        // the height-mode picture was clicked
        mode = EDITOR_MODE_HEIGHT_RAISE;
    } else if(pos.x >= (displaySize.x / 2 - 199) && pos.x <= (displaySize.x / 2 - 162) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the texture-mode picture was clicked
        callback::EditorTextureMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 - 162) && pos.x <= (displaySize.x / 2 - 125) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the tree-mode picture was clicked
        callback::EditorTreeMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 - 125) && pos.x <= (displaySize.x / 2 - 88) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the resource-mode picture was clicked
        callback::EditorResourceMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 - 88) && pos.x <= (displaySize.x / 2 - 51) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the landscape-mode picture was clicked
        callback::EditorLandscapeMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 - 51) && pos.x <= (displaySize.x / 2 - 14) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the animal-mode picture was clicked
        callback::EditorAnimalMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 - 14) && pos.x <= (displaySize.x / 2 + 23) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the player-mode picture was clicked
        ChangeSection_ = 0;
        setupVerticesActivity();
        callback::EditorPlayerMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 + 96) && pos.x <= (displaySize.x / 2 + 133) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the build-help picture was clicked
        RenderBuildHelp = !RenderBuildHelp;
    } else if(pos.x >= (displaySize.x / 2 + 131) && pos.x <= (displaySize.x / 2 + 168) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the minimap picture was clicked
        callback::MinimapMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 + 166) && pos.x <= (displaySize.x / 2 + 203) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the create-world picture was clicked
        callback::EditorCreateMenu(INITIALIZING_CALL);
    } else if(pos.x >= (displaySize.x / 2 + 203) && pos.x <= (displaySize.x / 2 + 240) && pos.y >= (displaySize.y - 35)
              && pos.y <= (displaySize.y - 3))
    {
        // the editor-main-menu picture was clicked
        callback::EditorMainMenu(INITIALIZING_CALL);
    }
    // now we check the right menubar
    else if(pos.x >= (displaySize.x - 37) && pos.x <= (displaySize.x) && pos.y >= (displaySize.y / 2 + 162)
            && pos.y <= (displaySize.y / 2 + 199))
    {
        // the bugkill picture was clicked for quickload
        const auto filepath = global::userMapsPath / "quicksave.swd";
        auto newMap = loadMap(filepath);
        if(!newMap)
        {
            callback::ShowStatus(INITIALIZING_CALL);
            callback::ShowStatus(callback::SHOW_LOADING_FAILED);
            return;
        }
        callback::PleaseWait(INITIALIZING_CALL);
        // we have to close the windows and initialize them again to prevent failures
        callback::EditorCursorMenu(MAP_QUIT);
        callback::EditorTextureMenu(MAP_QUIT);
        callback::EditorTreeMenu(MAP_QUIT);
        callback::EditorLandscapeMenu(MAP_QUIT);
        callback::EditorSpecialObjectsMenu(MAP_QUIT);
        callback::MinimapMenu(MAP_QUIT);
        callback::EditorResourceMenu(MAP_QUIT);
        callback::EditorAnimalMenu(MAP_QUIT);
        callback::EditorPlayerMenu(MAP_QUIT);
        callback::EditorSaveMenu(MAP_QUIT);
        callback::ShowStatus(MAP_QUIT);

        destructMap();
        constructMap(std::move(newMap), filepath);
        callback::PleaseWait(WINDOW_QUIT_MESSAGE);
    } else if(pos.x >= (displaySize.x - 37) && pos.x <= (displaySize.x) && pos.y >= (displaySize.y / 2 + 200)
              && pos.y <= (displaySize.y / 2 + 237))
    {
        // the bugkill picture was clicked for quicksave
        callback::PleaseWait(INITIALIZING_CALL);
        callback::ShowStatus(MAP_QUIT);
        if(!CFile::save_file(global::userMapsPath / "quicksave.swd", SWD, getMap()))
        {
            callback::ShowStatus(INITIALIZING_CALL);
            callback::ShowStatus(callback::SHOW_SAVING_FAILED);
        }
        callback::PleaseWait(WINDOW_QUIT_MESSAGE);
    } else if(pos.x >= (displaySize.x - 37) && pos.x <= (displaySize.x) && pos.y >= (displaySize.y / 2 - 239)
              && pos.y <= (displaySize.y / 2 - 202))
    {
        // the cursor picture was clicked
        callback::EditorCursorMenu(INITIALIZING_CALL);
    } else if(isPointInRect(pos, Rect::move(SPECIAL_OBJECTS_ICON_AREA, Position(displaySize.x, displaySize.y / 2))))
    {
        // the special-objects picture was clicked
        callback::EditorSpecialObjectsMenu(INITIALIZING_CALL);
    } else
    {
        // no picture was clicked
        // touch vertex data
        modify = true;
        saveCurrentVertices = true;
    }
}

void CMap::setMouseData(const SDL_MouseButtonEvent& button)
{
    if(button.state == SDL_PRESSED)
    {
        if(button.button == SDL_BUTTON_LEFT)
            onLeftMouseDown({button.x, button.y});
        else if(button.button == SDL_BUTTON_RIGHT)
            startScrolling(Position(button.x, button.y));
    } else if(button.state == SDL_RELEASED)
    {
        // stop touching vertex data
        if(button.button == SDL_BUTTON_LEFT)
            stopModifying();
        else if(button.button == SDL_BUTTON_RIGHT)
            stopScrolling();
    }
}

namespace {
SavedVertex saveVertex(Position pt, const bobMAP& map)
{
    SavedVertex res;
    res.pos = pt;
    for(int i = pt.x - SavedVertex::NODES_PER_DIR, k = 0; i <= pt.x + SavedVertex::NODES_PER_DIR; i++, k++)
    {
        for(int j = pt.y - SavedVertex::NODES_PER_DIR, l = 0; j <= pt.y + SavedVertex::NODES_PER_DIR; j++, l++)
        {
            // Correct i and j to take wrap around map borders into account
            int m = i;
            if(m < 0)
                m += map.width;
            else if(m >= map.width)
                m -= map.width;
            int n = j;
            if(n < 0)
                n += map.height;
            else if(n >= map.height)
                n -= map.height;
            res.PointsArroundVertex[l][k] = map.getVertex(m, n);
        }
    }
    return res;
}

void restoreVertex(const SavedVertex& vertex, bobMAP& map)
{
    for(int i = vertex.pos.x - SavedVertex::NODES_PER_DIR, k = 0; i <= vertex.pos.x + SavedVertex::NODES_PER_DIR;
        i++, k++)
    {
        for(int j = vertex.pos.y - SavedVertex::NODES_PER_DIR, l = 0; j <= vertex.pos.y + SavedVertex::NODES_PER_DIR;
            j++, l++)
        {
            int m = i;
            if(m < 0)
                m += map.width;
            else if(m >= map.width)
                m -= map.width;
            int n = j;
            if(n < 0)
                n += map.height;
            else if(n >= map.height)
                n -= map.height;
            map.getVertex(m, n) = vertex.PointsArroundVertex[l][k];
        }
    }
}
} // namespace

void CMap::setKeyboardData(const SDL_KeyboardEvent& key)
{
    if(key.type == SDL_KEYDOWN)
    {
        switch(key.keysym.sym)
        {
            case SDLK_LSHIFT:
                if(mode == EDITOR_MODE_HEIGHT_RAISE)
                    mode = EDITOR_MODE_HEIGHT_REDUCE;
                else if(mode == EDITOR_MODE_RESOURCE_RAISE)
                    mode = EDITOR_MODE_RESOURCE_REDUCE;
                else if(mode == EDITOR_MODE_FLAG)
                    mode = EDITOR_MODE_FLAG_DELETE;
                break;
            case SDLK_LALT:
                if(mode == EDITOR_MODE_HEIGHT_RAISE)
                    mode = EDITOR_MODE_HEIGHT_PLANE;
                break;
            case SDLK_INSERT:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    if(MaxRaiseHeight > MIN_VERTEX_HEIGHT)
                        MaxRaiseHeight--;
                }
                break;
            case SDLK_HOME:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    MaxRaiseHeight = MAX_VERTEX_HEIGHT;
                }
                break;
            case SDLK_PAGEUP:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    if(MaxRaiseHeight < MAX_VERTEX_HEIGHT)
                        MaxRaiseHeight++;
                }
                break;
            case SDLK_DELETE:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    if(MinReduceHeight > MIN_VERTEX_HEIGHT)
                        MinReduceHeight--;
                }
                break;
            case SDLK_END:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    MinReduceHeight = MIN_VERTEX_HEIGHT;
                }
                break;
            case SDLK_PAGEDOWN:
                if(mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE)
                {
                    if(MinReduceHeight < MAX_VERTEX_HEIGHT)
                        MinReduceHeight++;
                }
                break;
            case SDLK_LCTRL:
                if(!key.repeat)
                {
                    lastMode = mode;
                    mode = EDITOR_MODE_CUT;
                }
                break;
            case SDLK_b:
                if(mode != EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE && mode != EDITOR_MODE_TEXTURE_MAKE_HARBOUR)
                {
                    lastMode = mode;
                    lastChangeSection = ChangeSection_;
                    ChangeSection_ = 0;
                    setupVerticesActivity();
                    mode = EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE;
                }
                break;
            case SDLK_h:
                if(mode != EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE && mode != EDITOR_MODE_TEXTURE_MAKE_HARBOUR)
                {
                    lastMode = mode;
                    lastChangeSection = ChangeSection_;
                    ChangeSection_ = 0;
                    setupVerticesActivity();
                    mode = EDITOR_MODE_TEXTURE_MAKE_HARBOUR;
                }
                break;
            case SDLK_r:
                callback::PleaseWait(INITIALIZING_CALL);
                rotateMap();
                rotateMap();
                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_x:
                callback::PleaseWait(INITIALIZING_CALL);
                MirrorMapOnXAxis();
                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_y:
                callback::PleaseWait(INITIALIZING_CALL);
                MirrorMapOnYAxis();
                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_KP_PLUS:
                if(ChangeSection_ < MAX_CHANGE_SECTION)
                {
                    ChangeSection_++;
                    setupVerticesActivity();
                }
                break;
            case SDLK_KP_MINUS:
                if(ChangeSection_ > 0)
                {
                    ChangeSection_--;
                    setupVerticesActivity();
                }
                break;
            case SDLK_1:
            case SDLK_KP_1:
                ChangeSection_ = 0;
                setupVerticesActivity();
                break;
            case SDLK_2:
            case SDLK_KP_2:
                ChangeSection_ = 1;
                setupVerticesActivity();
                break;
            case SDLK_3:
            case SDLK_KP_3:
                ChangeSection_ = 2;
                setupVerticesActivity();
                break;
            case SDLK_4:
            case SDLK_KP_4:
                ChangeSection_ = 3;
                setupVerticesActivity();
                break;
            case SDLK_5:
            case SDLK_KP_5:
                ChangeSection_ = 4;
                setupVerticesActivity();
                break;
            case SDLK_6:
            case SDLK_KP_6:
                ChangeSection_ = 5;
                setupVerticesActivity();
                break;
            case SDLK_7:
            case SDLK_KP_7:
                ChangeSection_ = 6;
                setupVerticesActivity();
                break;
            case SDLK_8:
            case SDLK_KP_8:
                ChangeSection_ = 7;
                setupVerticesActivity();
                break;
            case SDLK_9:
            case SDLK_KP_9:
                ChangeSection_ = 8;
                setupVerticesActivity();
                break;
            case SDLK_SPACE: RenderBuildHelp = !RenderBuildHelp; break;
            case SDLK_F11: RenderBorders = !RenderBorders; break;
            case SDLK_q:
                if(!saveCurrentVertices)
                {
                    if(SDL_GetModState() & (KMOD_LSHIFT | KMOD_RSHIFT))
                    {
                        if(!redoBuffer.empty())
                        {
                            undoBuffer.push_back(saveVertex(redoBuffer.back().pos, *map));
                            restoreVertex(redoBuffer.back(), *map);
                            redoBuffer.pop_back();
                        }
                    } else if(!undoBuffer.empty())
                    {
                        redoBuffer.push_back(saveVertex(undoBuffer.back().pos, *map));
                        restoreVertex(undoBuffer.back(), *map);
                        undoBuffer.pop_back();
                    }
                }
                break;
            case SDLK_UP:
            case SDLK_DOWN:
            case SDLK_LEFT:
            case SDLK_RIGHT:
            {
                Position offset{key.keysym.sym == SDLK_LEFT ? -100 : (key.keysym.sym == SDLK_RIGHT ? 100 : 0),
                                key.keysym.sym == SDLK_UP ? -100 : (key.keysym.sym == SDLK_DOWN ? 100 : 0)};
                moveMap(offset);
            }
            break;
            case SDLK_F1: // help menu
                callback::EditorHelpMenu(INITIALIZING_CALL);
                break;
            case SDLK_g: // convert map to greenland
                callback::PleaseWait(INITIALIZING_CALL);

                // we have to close the windows and initialize them again to prevent failures
                callback::EditorCursorMenu(MAP_QUIT);
                callback::EditorTextureMenu(MAP_QUIT);
                callback::EditorTreeMenu(MAP_QUIT);
                callback::EditorLandscapeMenu(MAP_QUIT);
                callback::EditorSpecialObjectsMenu(MAP_QUIT);
                callback::MinimapMenu(MAP_QUIT);
                callback::EditorResourceMenu(MAP_QUIT);
                callback::EditorAnimalMenu(MAP_QUIT);
                callback::EditorPlayerMenu(MAP_QUIT);

                map->type = MAP_GREENLAND;
                unloadMapPics();
                loadMapPics();

                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_o: // convert map to wasteland
                callback::PleaseWait(INITIALIZING_CALL);

                // we have to close the windows and initialize them again to prevent failures
                callback::EditorCursorMenu(MAP_QUIT);
                callback::EditorTextureMenu(MAP_QUIT);
                callback::EditorTreeMenu(MAP_QUIT);
                callback::EditorLandscapeMenu(MAP_QUIT);
                callback::EditorSpecialObjectsMenu(MAP_QUIT);
                callback::MinimapMenu(MAP_QUIT);
                callback::EditorResourceMenu(MAP_QUIT);
                callback::EditorAnimalMenu(MAP_QUIT);
                callback::EditorPlayerMenu(MAP_QUIT);

                map->type = MAP_WASTELAND;
                unloadMapPics();
                loadMapPics();

                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_w: // convert map to winterland
                callback::PleaseWait(INITIALIZING_CALL);

                // we have to close the windows and initialize them again to prevent failures
                callback::EditorCursorMenu(MAP_QUIT);
                callback::EditorTextureMenu(MAP_QUIT);
                callback::EditorTreeMenu(MAP_QUIT);
                callback::EditorLandscapeMenu(MAP_QUIT);
                callback::EditorSpecialObjectsMenu(MAP_QUIT);
                callback::MinimapMenu(MAP_QUIT);
                callback::EditorResourceMenu(MAP_QUIT);
                callback::EditorAnimalMenu(MAP_QUIT);
                callback::EditorPlayerMenu(MAP_QUIT);

                map->type = MAP_WINTERLAND;
                unloadMapPics();
                loadMapPics();

                callback::PleaseWait(WINDOW_QUIT_MESSAGE);
                break;
            case SDLK_p:
                if(BitsPerPixel == 8)
                    setBitsPerPixel(32);
                else
                    setBitsPerPixel(8);
                break;
            case SDLK_F9: // lock horizontal movement
                HorizontalMovementLocked = !HorizontalMovementLocked;

                break;
            case SDLK_F10: // lock vertical movement
                           // VerticalMovementLocked = !VerticalMovementLocked;
            default: break;
        }
    } else if(key.type == SDL_KEYUP)
    {
        switch(key.keysym.sym)
        {
            case SDLK_LSHIFT: // user probably released EDITOR_MODE_HEIGHT_REDUCE
                if(mode == EDITOR_MODE_HEIGHT_REDUCE)
                    mode = EDITOR_MODE_HEIGHT_RAISE;
                else if(mode == EDITOR_MODE_RESOURCE_REDUCE)
                    mode = EDITOR_MODE_RESOURCE_RAISE;
                else if(mode == EDITOR_MODE_FLAG_DELETE)
                    mode = EDITOR_MODE_FLAG;
                break;
            case SDLK_LALT: // user probably released EDITOR_MODE_HEIGHT_PLANE
                if(mode == EDITOR_MODE_HEIGHT_PLANE)
                    mode = EDITOR_MODE_HEIGHT_RAISE;
                break;
            case SDLK_LCTRL: // user probably released EDITOR_MODE_CUT
                if(mode == EDITOR_MODE_CUT)
                    mode = lastMode;
                break;
            case SDLK_b: // user probably released EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE
            case SDLK_h: // user probably released EDITOR_MODE_TEXTURE_MAKE_HARBOUR
                mode = lastMode;
                ChangeSection_ = lastChangeSection;
                setupVerticesActivity();
                break;
            default: break;
        }
    }
}

void CMap::storeVerticesFromMouse(Position mousePos, Uint8 /*MouseState*/)
{
    // if user raises or reduces the height of a vertex, don't let the cursor jump to another vertex
    // if ( (MouseState == SDL_PRESSED) && (mode == EDITOR_MODE_HEIGHT_RAISE || mode == EDITOR_MODE_HEIGHT_REDUCE) )
    // return;

    int X = 0, xInOddRows = 0, xInEvenRows = 0;
    int Y = 0, MousePosY = 0;

    lastMousePos_ = mousePos;

    // Columns of the nearest vertex in odd and even rows: Dividing rounds down, which gives the nearest vertex in odd
    // rows because they are shifted half a triangle to the right.
    // Even rows add half a triangle first to round to the nearest vertex.
    // Important: Divide AFTER positiveModulo, because dividing a negative value rounds towards 0 instead of down.
    xInOddRows = positiveModulo(mousePos.x + displayRect.left, map->width_pixel) / triangleWidth;
    xInEvenRows = positiveModulo(mousePos.x + displayRect.left + triangleWidth / 2, map->width_pixel) / triangleWidth;

    MousePosY = positiveModulo(mousePos.y + displayRect.top, map->height_pixel);

    // Lowering/raising terrain moves the last/first rows of the map copy above/below over the map edge: Check them too.
    const int loweredTolerance = triangleIncrease * GROUND_VERTEX_HEIGHT;
    for(int row = floorDiv(-loweredTolerance, triangleHeight) - 1;; row++)
    {
        const int mapRow = positiveModulo(row, map->height);
        const int column = mapRow % 2 == 0 ? xInEvenRows : xInOddRows;
        const int vertexY = map->getVertex(column, mapRow).y + floorDiv(row, map->height) * map->height_pixel;
        // At most half a row below this vertex: The next row is not closer
        if(MousePosY - triangleHeight / 2 <= vertexY)
        {
            X = column;
            Y = mapRow;
            break;
        }
    }

    Vertex_ = {X, Y};

    calculateVertices();
}

Position CMap::vertexScreenPos(Position vertexPos) const
{
    const auto& vertex = map->getVertex(vertexPos);
    return map->nearestCopy(Position(vertex.x, vertex.y) - displayRect.getOrigin(), lastMousePos_);
}

/// Palette entries of the water and lava colors, which are cycled to animate them
constexpr unsigned firstWaterColor = 240;
constexpr unsigned numWaterColors = 8;
constexpr unsigned firstLavaColor = firstWaterColor + numWaterColors;
constexpr unsigned numLavaColors = 4;

void CMap::showWaterAndLavaStep(unsigned step)
{
    const bobPAL& palette = global::palArray[PAL_xBBM];
    std::array<SDL_Color, numWaterColors + numLavaColors> colors;
    for(unsigned i = 0; i < numWaterColors; i++)
        colors[i] = palette[firstWaterColor + (i + step) % numWaterColors];
    for(unsigned i = 0; i < numLavaColors; i++)
        colors[numWaterColors + i] = palette[firstLavaColor + (i + step) % numLavaColors];

    // In 8 bit mode the map surface holds palette indices like the tileset, so its palette is changed
    if(BitsPerPixel == 8)
    {
        SDL_SetPaletteColors(Surf_Map->format->palette, colors.data(), firstWaterColor, colors.size());
        return;
    }

    // The 32 bit tileset is drawn again from the 8 bit tileset with the colors of this step
    SDL_Surface& tileset = CSurface::GetTileset(map->type, 8);
    SDL_SetPaletteColors(tileset.format->palette, colors.data(), firstWaterColor, colors.size());
    CSurface::Draw(CSurface::GetTileset(map->type, 32), &tileset, 0, 0);
}

void CMap::render()
{
    // check if game resolution has been changed
    if(displayRect.getSize() != global::s2->GameResolution)
    {
        displayRect.setSize(global::s2->GameResolution);
        Surf_Map.reset();
    }
    // Move the view back into the map: As the map repeats, moving it by whole map sizes shows the same.
    displayRect.setOrigin(
      Position(positiveModulo(displayRect.left, map->width_pixel), positiveModulo(displayRect.top, map->height_pixel)));

    // if we need a new surface
    if(!Surf_Map)
    {
        if(BitsPerPixel == 8)
            Surf_Map = makePalSurface(displayRect.getSize().x, displayRect.getSize().y, global::palArray[PAL_xBBM]);
        else
            Surf_Map = makeRGBSurface(displayRect.getSize().x, displayRect.getSize().y);
        waterAndLavaStep.reset();
    }
    constexpr unsigned duration = 1575; // in ms, in which water runs through its colors once and lava twice
    const unsigned step = CSurface::GetAnimationFrame(numWaterColors, duration);
    if(step != waterAndLavaStep)
    {
        showWaterAndLavaStep(step);
        waterAndLavaStep = step;
    }
    // Clear the surface before drawing so areas not covered by triangles stay black
    SDL_FillRect(Surf_Map.get(), nullptr, SDL_MapRGBA(Surf_Map->format, 0, 0, 0, 0));

    // touch vertex data if user modifies it
    if(modify)
        modifyVertex();

    if(!map->vertex.empty())
        CSurface::DrawTriangleField(*Surf_Map, displayRect, *map);

    // draw pictures to cursor position
    int symbol_index, symbol_index2 = -1;
    switch(mode)
    {
        case EDITOR_MODE_CUT: symbol_index = CURSOR_SYMBOL_SCISSORS; break;
        case EDITOR_MODE_TREE: symbol_index = CURSOR_SYMBOL_TREE; break;
        case EDITOR_MODE_HEIGHT_RAISE: symbol_index = CURSOR_SYMBOL_ARROW_UP; break;
        case EDITOR_MODE_HEIGHT_REDUCE: symbol_index = CURSOR_SYMBOL_ARROW_DOWN; break;
        case EDITOR_MODE_HEIGHT_PLANE:
            symbol_index = CURSOR_SYMBOL_ARROW_UP;
            symbol_index2 = CURSOR_SYMBOL_ARROW_DOWN;
            break;
        case EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE: symbol_index = MAPPIC_ARROWCROSS_RED_HOUSE_BIG; break;
        case EDITOR_MODE_TEXTURE: symbol_index = CURSOR_SYMBOL_TEXTURE; break;
        case EDITOR_MODE_TEXTURE_MAKE_HARBOUR: symbol_index = MAPPIC_ARROWCROSS_RED_HOUSE_HARBOUR; break;
        case EDITOR_MODE_LANDSCAPE: symbol_index = CURSOR_SYMBOL_LANDSCAPE; break;
        case EDITOR_MODE_FLAG:
        case EDITOR_MODE_FLAG_DELETE: symbol_index = CURSOR_SYMBOL_FLAG; break;
        case EDITOR_MODE_RESOURCE_REDUCE: symbol_index = CURSOR_SYMBOL_PICKAXE_MINUS; break;
        case EDITOR_MODE_RESOURCE_RAISE: symbol_index = CURSOR_SYMBOL_PICKAXE_PLUS; break;
        case EDITOR_MODE_ANIMAL: symbol_index = CURSOR_SYMBOL_ANIMAL; break;
        default: symbol_index = CURSOR_SYMBOL_ARROW_UP; break;
    }
    // The symbols grow with the map when zooming in, but never shrink, so that they stay visible
    const float symbolScale = std::max(1.f, CSurface::GetZoomFactor());
    // Positioned at draw time so that the symbols move with vertices being raised or lowered
    for(int i = 0; i < VertexCounter; i++)
    {
        if(Vertices[i].active)
        {
            const Position pos = vertexScreenPos(Vertices[i]);
            CSurface::DrawScaled(*Surf_Map, global::bmpArray[symbol_index], pos, Position::all(10), symbolScale);
            if(symbol_index2 >= 0)
                CSurface::DrawScaled(*Surf_Map, global::bmpArray[symbol_index2], pos, Position(0, 7), symbolScale);
        }
    }

    // draw the frame
    if(displayRect.getSize() == Extent(640, 480))
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface);
    else if(displayRect.getSize() == Extent(800, 600))
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_800_600].surface);
    else if(displayRect.getSize() == Extent(1024, 768))
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_1024_768].surface);
    else if(displayRect.getSize() == Extent(1280, 1024))
    {
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_LEFT_1280_1024].surface);
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_RIGHT_1280_1024].surface, Position(640, 0));
    } else
    {
        // draw the corners
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, 0, 0, 0, 0, 150, 150);
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, 0, displayRect.getSize().y - 150, 0,
                       480 - 150, 150, 150);
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, displayRect.getSize().x - 150, 0,
                       640 - 150, 0, 150, 150);
        CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, displayRect.getSize().x - 150,
                       displayRect.getSize().y - 150, 640 - 150, 480 - 150, 150, 150);
        // draw the edges
        unsigned x = 150, y = 150;
        while(x + 150 < displayRect.getSize().x)
        {
            CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, x, 0, 150, 0, 150, 12);
            CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, x, displayRect.getSize().y - 12, 150,
                           0, 150, 12);
            x += 150;
        }
        while(y + 150 < displayRect.getSize().y)
        {
            CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, 0, y, 0, 150, 12, 150);
            CSurface::Draw(*Surf_Map, global::bmpArray[MAINFRAME_640_480].surface, displayRect.getSize().x - 12, y, 0,
                           150, 12, 150);
            y += 150;
        }
    }

    // draw the statues at the frame
    CSurface::Draw(*Surf_Map, global::bmpArray[STATUE_UP_LEFT].surface, Position(12, 12));
    CSurface::Draw(*Surf_Map, global::bmpArray[STATUE_UP_RIGHT].surface,
                   Position(displayRect.getSize().x - global::bmpArray[STATUE_UP_RIGHT].w - 12, 12));
    CSurface::Draw(*Surf_Map, global::bmpArray[STATUE_DOWN_LEFT].surface,
                   Position(12, displayRect.getSize().y - global::bmpArray[STATUE_DOWN_LEFT].h - 12));
    CSurface::Draw(*Surf_Map, global::bmpArray[STATUE_DOWN_RIGHT].surface,
                   displayRect.getSize()
                     - Position(global::bmpArray[STATUE_DOWN_RIGHT].w, global::bmpArray[STATUE_DOWN_RIGHT].h)
                     - Position::all(12));

    // lower menubar
    const Position menubarPos = Position(displayRect.getSize().x / 2, displayRect.getSize().y);
    // draw lower menubar
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR].surface,
                   menubarPos - Extent(global::bmpArray[MENUBAR].w / 2, global::bmpArray[MENUBAR].h));

    // draw pictures to lower menubar
    // backgrounds
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 236, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 199, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 162, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 125, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 88, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 51, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x - 14, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x + 92, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x + 129, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x + 166, menubarPos.y - 36, 0, 0,
                   37, 32);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, menubarPos.x + 203, menubarPos.y - 36, 0, 0,
                   37, 32);
    // pictures
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_HEIGHT].surface, menubarPos - Extent(232, 35));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_TEXTURE].surface, menubarPos - Extent(195, 35));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_TREE].surface, menubarPos - Extent(158, 37));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_RESOURCE].surface, menubarPos - Extent(121, 32));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_LANDSCAPE].surface, menubarPos - Extent(84, 37));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_ANIMAL].surface, menubarPos - Extent(48, 36));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_PLAYER].surface, menubarPos - Extent(10, 34));

    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_BUILDHELP].surface, menubarPos + Position(96, -35));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_MINIMAP].surface, menubarPos + Position(131, -37));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_NEWWORLD].surface, menubarPos + Position(166, -37));
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_COMPUTER].surface, menubarPos + Position(207, -35));

    // right menubar
    // do we need a surface?
    if(!Surf_RightMenubar)
    {
        // we permute width and height, cause we want to rotate the menubar 90 degrees
        if((Surf_RightMenubar =
              makePalSurface(global::bmpArray[MENUBAR].h, global::bmpArray[MENUBAR].w, global::palArray[PAL_RESOURCE]))
           != nullptr)
        {
            SDL_SetColorKey(Surf_RightMenubar.get(), SDL_TRUE, SDL_MapRGB(Surf_RightMenubar->format, 0, 0, 0));
            CSurface::Draw(*Surf_RightMenubar, global::bmpArray[MENUBAR].surface, 0, 0, 270);
        }
    }
    // draw right menubar (remember permutation of width and height)
    const Position rightMenubarPos = Position(displayRect.getSize().x, displayRect.getSize().y / 2);
    CSurface::Draw(*Surf_Map, Surf_RightMenubar,
                   rightMenubarPos - Extent(global::bmpArray[MENUBAR].h, global::bmpArray[MENUBAR].w / 2));

    // draw pictures to right menubar
    // backgrounds
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y - 239, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y - 202, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y - 165, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y - 128, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y - 22, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 15, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 52, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 89, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 126, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 163, 0, 0, 32, 37);
    CSurface::Draw(*Surf_Map, global::bmpArray[BUTTON_GREEN1_DARK].surface, rightMenubarPos.x - 36,
                   rightMenubarPos.y + 200, 0, 0, 32, 37);
    // pictures
    // four cursor menu pictures
    CSurface::Draw(*Surf_Map, global::bmpArray[CURSOR_SYMBOL_ARROW_UP].surface, rightMenubarPos - Extent(33, 237));
    CSurface::Draw(*Surf_Map, global::bmpArray[CURSOR_SYMBOL_ARROW_DOWN].surface, rightMenubarPos - Extent(20, 235));
    CSurface::Draw(*Surf_Map, global::bmpArray[CURSOR_SYMBOL_ARROW_DOWN].surface, rightMenubarPos - Extent(33, 220));
    CSurface::Draw(*Surf_Map, global::bmpArray[CURSOR_SYMBOL_ARROW_UP].surface, rightMenubarPos - Extent(20, 220));
    // bugkill picture for quickload with text
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_BUGKILL].surface, rightMenubarPos + Position(-37, 162));
    CFont::writeText(*Surf_Map, "Load", Position(rightMenubarPos.x - 35, rightMenubarPos.y + 193));
    // bugkill picture for quicksave with text
    CSurface::Draw(*Surf_Map, global::bmpArray[MENUBAR_BUGKILL].surface, rightMenubarPos + Position(-37, 200));
    CFont::writeText(*Surf_Map, "Save", Position(rightMenubarPos.x - 35, rightMenubarPos.y + 231));
}

const TerrainDesc* getTerrainDesc(const bobMAP& map, Uint8 rawTextureId)
{
    // The lower 6 bits are the terrain, the upper 2 bits are flags
    const Uint8 s2Id = rawTextureId & 0x3F;
    if(s2Id < map.s2IdToTerrain.size())
    {
        const auto idx = map.s2IdToTerrain[s2Id];
        if(idx)
            return &global::worldDesc.get(idx);
    }
    return nullptr;
}

static bool nodeHasTerrainFlag(const bobMAP& map, const MapNode& node, ETerrain flag, bool checkBoth = true)
{
    const auto* rsu = getTerrainDesc(map, node.rsuTexture);
    const auto* usd = getTerrainDesc(map, node.usdTexture);
    if(checkBoth)
        return rsu && usd && rsu->is(flag) && usd->is(flag);
    return (rsu && rsu->is(flag)) || (usd && usd->is(flag));
}

static void getTriangleColor(const bobMAP& map, Uint8 rawTextureId, Sint16& r, Sint16& g, Sint16& b)
{
    const auto* desc = getTerrainDesc(map, rawTextureId);
    if(desc)
    {
        r = (desc->minimapColor >> 16) & 0xFF;
        g = (desc->minimapColor >> 8) & 0xFF;
        b = desc->minimapColor & 0xFF;
        return;
    }
    // Fallback: grey for unknown terrain (e.g. MEADOW_MIXED sentinel)
    r = 128;
    g = 128;
    b = 128;
}

void CMap::drawMinimap(std::vector<uint32_t>& pixels, int w, int h, int& scale)
{
    // Scale factor to keep minimap within a reasonable size
    int sx = (map->width > 256 ? map->width / 256 : 1);
    int sy = (map->height > 256 ? map->height / 256 : 1);

    // Keep aspect ratio uniform
    scale = (sx > sy ? sx : sy);

    // Ensure pixel buffer is the right size
    pixels.assign(static_cast<size_t>(w) * h, 0);

    for(int y = 0; y < map->height; y++)
    {
        if(y % scale != 0)
            continue;

        for(int x = 0; x < map->width; x++)
        {
            if(x % scale != 0)
                continue;

            Sint16 r, g, b;
            getTriangleColor(*map, map->getVertex(x, y).rsuTexture, r, g, b);

            const int py = y / scale;
            const int px = x / scale;
            if(py >= h || px >= w)
                continue;

            auto& pixel = pixels[static_cast<size_t>(py) * w + px];

            Sint32 vertexLighting = map->getVertex(x, y).i;
            r = ((r * vertexLighting) >> 16);
            g = ((g * vertexLighting) >> 16);
            b = ((b * vertexLighting) >> 16);
            const auto r8 = (Uint8)(r > 255 ? 255 : (r < 0 ? 0 : r));
            const auto g8 = (Uint8)(g > 255 ? 255 : (g < 0 ? 0 : g));
            const auto b8 = (Uint8)(b > 255 ? 255 : (b < 0 ? 0 : b));
            pixel = (0xFFu << 24) | (r8 << 16) | (g8 << 8) | b8;
        }
    }
}

void CMap::modifyVertex()
{
    static Uint32 TimeOfLastModification = SDL_GetTicks();

    if((SDL_GetTicks() - TimeOfLastModification) < 5)
        return;
    else
        TimeOfLastModification = SDL_GetTicks();

    // save vertices for "undo"
    if(saveCurrentVertices)
    {
        // Cannot redo anymore
        redoBuffer.clear();
        undoBuffer.push_back(saveVertex(Vertex_, *map));
        saveCurrentVertices = false;
    }

    if(mode == EDITOR_MODE_HEIGHT_RAISE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyHeightRaise(Vertices[i]);
    } else if(mode == EDITOR_MODE_HEIGHT_REDUCE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyHeightReduce(Vertices[i]);
    } else if(mode == EDITOR_MODE_HEIGHT_PLANE)
    {
        // calculate height average over all vertices
        int h_sum = 0;
        int h_count = 0;
        Uint8 h_avg = 0x00;

        for(int i = 0; i < VertexCounter; i++)
        {
            if(Vertices[i].active)
            {
                h_sum += map->getVertex(Vertices[i]).h;
                h_count++;
            }
        }

        if(h_count > 0)
        {
            h_avg = h_sum / h_count;

            for(int i = 0; i < VertexCounter; i++)
                if(Vertices[i].active)
                    modifyHeightPlane(Vertices[i], h_avg);
        }
    } else if(mode == EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE)
    {
        modifyHeightMakeBigHouse(Vertex_);
    } else if(mode == EDITOR_MODE_TEXTURE_MAKE_HARBOUR)
    {
        modifyHeightMakeBigHouse(Vertex_);
        modifyTextureMakeHarbour(Vertex_);
    }
    // at this time we need a modeContent to set
    else if(mode == EDITOR_MODE_CUT)
    {
        for(int i = 0; i < VertexCounter; i++)
        {
            if(Vertices[i].active)
            {
                modifyObject(Vertices[i]);
                modifyAnimal(Vertices[i]);
            }
        }
    } else if(mode == EDITOR_MODE_TEXTURE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyTexture(Vertices[i], Vertices[i].fill_rsu, Vertices[i].fill_usd);
    } else if(mode == EDITOR_MODE_TREE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyObject(Vertices[i]);
    } else if(mode == EDITOR_MODE_LANDSCAPE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyObject(Vertices[i]);
    } else if(mode == EDITOR_MODE_RESOURCE_RAISE || mode == EDITOR_MODE_RESOURCE_REDUCE)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyResource(Vertices[i]);
    } else if(mode == EDITOR_MODE_ANIMAL)
    {
        for(int i = 0; i < VertexCounter; i++)
            if(Vertices[i].active)
                modifyAnimal(Vertices[i]);
    } else if(mode == EDITOR_MODE_FLAG || mode == EDITOR_MODE_FLAG_DELETE)
    {
        modifyPlayer(Vertex_);
    }
}

void CMap::modifyHeightRaise(Position pos)
{
    // vertex count for the points
    int X, Y;
    MapNode* tempP = &map->getVertex(pos.x, pos.y);
    // this is to setup the building depending on the vertices around
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);

    bool even = false;
    if(pos.y % 2 == 0)
        even = true;

    // DO IT
    if(tempP->h >= MaxRaiseHeight) // user specified maximum reached
        return;

    if(tempP->h >= MAX_VERTEX_HEIGHT) // maximum reached
        return;

    tempP->y -= triangleIncrease;
    tempP->z += triangleIncrease;
    tempP->h += 0x01;
    CSurface::update_shading(*map, pos);

    // after (5*triangleIncrease) pixel all vertices around will be raised too
    // update first vertex left upside
    X = pos.x - (even ? 1 : 0);
    if(X < 0)
        X += map->width;
    Y = pos.y - 1;
    if(Y < 0)
        Y += map->height;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease)) //-V807
        modifyHeightRaise(Position(X, Y));
    // update second vertex right upside
    X = pos.x + (even ? 0 : 1);
    if(X >= map->width)
        X -= map->width;
    Y = pos.y - 1;
    if(Y < 0)
        Y += map->height;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease))
        modifyHeightRaise(Position(X, Y));
    // update third point bottom left
    X = pos.x - 1;
    if(X < 0)
        X += map->width;
    Y = pos.y;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease))
        modifyHeightRaise(Position(X, Y));
    // update fourth point bottom right
    X = pos.x + 1;
    if(X >= map->width)
        X -= map->width;
    Y = pos.y;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease))
        modifyHeightRaise(Position(X, Y));
    // update fifth point down left
    X = pos.x - (even ? 1 : 0);
    if(X < 0)
        X += map->width;
    Y = pos.y + 1;
    if(Y >= map->height)
        Y -= map->height;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease))
        modifyHeightRaise(Position(X, Y));
    // update sixth point down right
    X = pos.x + (even ? 0 : 1);
    if(X >= map->width)
        X -= map->width;
    Y = pos.y + 1;
    if(Y >= map->height)
        Y -= map->height;
    // only modify if the other point is lower than the middle point of the hexagon (-5 cause point was raised a few
    // lines before)
    if(map->getVertex(X, Y).z < tempP->z - (5 * triangleIncrease))
        modifyHeightRaise(Position(X, Y));

    // at least setup the possible building and shading at the vertex and 2 sections around
    for(int i = 0; i < 19; i++)
    {
        modifyBuild(tempVertices[i]);
        modifyShading(tempVertices[i]);
    }
}

void CMap::modifyHeightReduce(Position pos)
{
    // vertex count for the points
    int X, Y;
    MapNode* tempP = &map->getVertex(pos.x, pos.y);
    // this is to setup the building depending on the vertices around
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);

    bool even = false;
    if(pos.y % 2 == 0)
        even = true;

    // DO IT
    if(tempP->h <= MinReduceHeight) // user specified minimum reached
        return;

    if(tempP->h <= MIN_VERTEX_HEIGHT) // minimum reached
        return;

    tempP->y += triangleIncrease;
    tempP->z -= triangleIncrease;
    tempP->h -= 0x01;
    CSurface::update_shading(*map, pos);
    // after (5*triangleIncrease) pixel all vertices around will be reduced too
    // update first vertex left upside
    X = pos.x - (even ? 1 : 0);
    if(X < 0)
        X += map->width;
    Y = pos.y - 1;
    if(Y < 0)
        Y += map->height;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease)) //-V807
        modifyHeightReduce(Position(X, Y));
    // update second vertex right upside
    X = pos.x + (even ? 0 : 1);
    if(X >= map->width)
        X -= map->width;
    Y = pos.y - 1;
    if(Y < 0)
        Y += map->height;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease))
        modifyHeightReduce(Position(X, Y));
    // update third point bottom left
    X = pos.x - 1;
    if(X < 0)
        X += map->width;
    Y = pos.y;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease))
        modifyHeightReduce(Position(X, Y));
    // update fourth point bottom right
    X = pos.x + 1;
    if(X >= map->width)
        X -= map->width;
    Y = pos.y;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease))
        modifyHeightReduce(Position(X, Y));
    // update fifth point down left
    X = pos.x - (even ? 1 : 0);
    if(X < 0)
        X += map->width;
    Y = pos.y + 1;
    if(Y >= map->height)
        Y -= map->height;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease))
        modifyHeightReduce(Position(X, Y));
    // update sixth point down right
    X = pos.x + (even ? 0 : 1);
    if(X >= map->width)
        X -= map->width;
    Y = pos.y + 1;
    if(Y >= map->height)
        Y -= map->height;
    // only modify if the other point is higher than the middle point of the hexagon (+5 cause point was reduced a few
    // lines before)
    if(map->getVertex(X, Y).z > tempP->z + (5 * triangleIncrease))
        modifyHeightReduce(Position(X, Y));

    // at least setup the possible building and shading at the vertex and 2 sections around
    for(int i = 0; i < 19; i++)
    {
        modifyBuild(tempVertices[i]);
        modifyShading(tempVertices[i]);
    }
}

void CMap::modifyHeightPlane(Position pos, Uint8 h)
{
    // we could do "while" but "if" looks better during planing (optical effect)
    if(map->getVertex(pos.x, pos.y).h < h)
        modifyHeightRaise(pos);
    // we could do "while" but "if" looks better during planing (optical effect)
    if(map->getVertex(pos.x, pos.y).h > h)
        modifyHeightReduce(pos);
}

void CMap::modifyHeightMakeBigHouse(Position pos)
{
    // at first save all vertices we need to calculate the new building
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);

    MapNode& middleVertex = map->getVertex(pos.x, pos.y);
    Uint8 height = middleVertex.h;

    // calculate the building using the height of the vertices

    // test the whole section
    for(int i = 0; i < 6; i++)
    {
        MapNode& vertex = map->getVertex(tempVertices[i]);
        for(int j = height - vertex.h; j >= 0x04; --j)
            modifyHeightRaise(tempVertices[i]);

        for(int j = vertex.h - height; j >= 0x04; --j)
            modifyHeightReduce(tempVertices[i]);
    }

    // test vertex lower right
    MapNode& vertex = map->getVertex(tempVertices[6]);
    for(int j = height - vertex.h; j >= 0x04; --j)
        modifyHeightRaise(tempVertices[6]);

    for(int j = vertex.h - height; j >= 0x02; --j)
        modifyHeightReduce(tempVertices[6]);

    // now test the second section around the vertex

    // test the whole section
    for(int i = 7; i < 19; i++)
    {
        MapNode& vertex = map->getVertex(tempVertices[i]);
        for(int j = height - vertex.h; j >= 0x03; --j)
            modifyHeightRaise(tempVertices[i]);

        for(int j = vertex.h - height; j >= 0x03; --j)
            modifyHeightReduce(tempVertices[i]);
    }

    // remove harbour if there is one
    if(middleVertex.rsuTexture & 0x40)
    {
        middleVertex.rsuTexture &= ~0x40;
    }
}

void CMap::modifyShading(Position pos)
{
    // temporary to keep the lines short
    int X, Y;
    // this is to setup the shading depending on the vertices around (2 sections from the cursor)
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);
    MapNode& middleVertex = map->getVertex(pos.x, pos.y);

    // shading stakes
    int A, B, C, D, Result;

    // shading stake of point right upside (first section)
    X = tempVertices[2].x;
    Y = tempVertices[2].y;
    A = 9 * (map->getVertex(X, Y).h - middleVertex.h); //-V807
    // shading stake of point left (first section)
    X = tempVertices[3].x;
    Y = tempVertices[3].y;
    B = -6 * (map->getVertex(X, Y).h - middleVertex.h);
    // shading stake of point left (second section)
    X = tempVertices[12].x;
    Y = tempVertices[12].y;
    C = -3 * (map->getVertex(X, Y).h - middleVertex.h);
    // shading stake of point bottom/middle left (second section)
    X = tempVertices[14].x;
    Y = tempVertices[14].y;
    D = -9 * (map->getVertex(X, Y).h - middleVertex.h);

    Result = 0x40 + A + B + C + D;
    if(Result > 0x80)
        Result = 0x80;
    else if(Result < 0x00)
        Result = 0x00;

    middleVertex.shading = Result;
}

void CMap::modifyTexture(Position pos, bool rsu, bool usd)
{
    if(modeContent == TRIANGLE_TEXTURE_MEADOW_MIXED || modeContent == TRIANGLE_TEXTURE_MEADOW_MIXED_HARBOUR)
    {
        int newContent = rand() % 3;
        if(newContent == 0)
        {
            if(modeContent == TRIANGLE_TEXTURE_MEADOW_MIXED)
                newContent = TRIANGLE_TEXTURE_MEADOW1;
            else
                newContent = TRIANGLE_TEXTURE_MEADOW1_HARBOUR;
        } else if(newContent == 1)
        {
            if(modeContent == TRIANGLE_TEXTURE_MEADOW_MIXED)
                newContent = TRIANGLE_TEXTURE_MEADOW2;
            else
                newContent = TRIANGLE_TEXTURE_MEADOW2_HARBOUR;
        } else
        {
            if(modeContent == TRIANGLE_TEXTURE_MEADOW_MIXED)
                newContent = TRIANGLE_TEXTURE_MEADOW3;
            else
                newContent = TRIANGLE_TEXTURE_MEADOW3_HARBOUR;
        }
        if(rsu)
            map->getVertex(pos.x, pos.y).rsuTexture = newContent;
        if(usd)
            map->getVertex(pos.x, pos.y).usdTexture = newContent;
    } else
    {
        if(rsu)
            map->getVertex(pos.x, pos.y).rsuTexture = modeContent;
        if(usd)
            map->getVertex(pos.x, pos.y).usdTexture = modeContent;
    }

    // at least setup the possible building and the resources at the vertex and 1 section/2 sections around
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);
    for(int i = 0; i < 19; i++)
    {
        if(i < 7)
            modifyBuild(tempVertices[i]);
        modifyResource(tempVertices[i]);
    }
}

void CMap::modifyTextureMakeHarbour(Position pos)
{
    MapNode& vertex = map->getVertex(pos.x, pos.y);
    const auto* desc = getTerrainDesc(*map, vertex.rsuTexture);
    if(desc && desc->kind == TerrainKind::Land && desc->is(ETerrain::Buildable))
    {
        vertex.rsuTexture |= 0x40;
    }
}

/// Returns the given object or one of its other variants, whose numbers directly follow it
static LandscapeObject getRandomVariant(LandscapeObject firstVariant, int numVariants)
{
    return static_cast<LandscapeObject>(static_cast<int>(firstVariant) + rand() % numVariants);
}

void CMap::modifyObject(Position pos)
{
    MapNode& curVertex = map->getVertex(pos.x, pos.y);
    if(mode == EDITOR_MODE_CUT)
    {
        // prevent cutting a player position
        if(curVertex.objectInfo != 0x80)
        {
            curVertex.objectType = 0x00;
            curVertex.objectInfo = 0x00;
        }
    }
    // Don't replace other objects or place new ones on vertices covered by a castle ruin
    else if(curVertex.objectInfo != 0x00 || isCoveredByCastleRuin(pos))
        return;
    else if(mode == EDITOR_MODE_TREE)
    {
        if(modeContent == 0xFF)
        {
            // mixed wood
            if(modeContent2 == 0xC4)
            {
                int newContent = rand() % 3;
                if(newContent == 0)
                    newContent = 0x30;
                else if(newContent == 1)
                    newContent = 0x70;
                else
                    newContent = 0xB0;
                // we set different start pictures for the tree, cause the trees should move different, so we add a
                // random value that walks from 0 to 7
                curVertex.objectType = newContent + rand() % 8;
                curVertex.objectInfo = modeContent2;
            }
            // mixed palm
            else // if (modeContent2 == 0xC5)
            {
                int newContent = rand() % 2;
                int newContent2;
                if(newContent == 0)
                {
                    newContent = 0x30;
                    newContent2 = 0xC5;
                } else
                {
                    newContent = 0xF0;
                    newContent2 = 0xC4;
                }
                // we set different start pictures for the tree, cause the trees should move different, so we add a
                // random value that walks from 0 to 7
                curVertex.objectType = newContent + rand() % 8;
                curVertex.objectInfo = newContent2;
            }
        } else
        {
            // we set different start pictures for the tree, cause the trees should move different, so we add a random
            // value that walks from 0 to 7
            curVertex.objectType = modeContent + rand() % 8;
            curVertex.objectInfo = modeContent2;
        }
    } else if(mode == EDITOR_MODE_LANDSCAPE)
    {
        if(modeContent2 == 0xCC)
        {
            // Granite has the object info 0xCC or 0xCD and its size from 0x01 to 0x06 as object type
            curVertex.objectType = 0x01 + rand() % 6;
            curVertex.objectInfo = 0xCC + rand() % 2;
        } else
        {
            auto newObject = static_cast<LandscapeObject>(modeContent);
            switch(newObject)
            {
                case LandscapeObject::CastleRuin:
                {
                    // The castle ruin also needs the vertices to its left, upper left and upper right. They must be
                    // free and not covered by another castle ruin.
                    std::array<Point32, 7> verticesAround;
                    calculateVerticesAround(verticesAround, pos);
                    for(int i = 1; i < 4; i++)
                    {
                        if(map->getVertex(verticesAround[i]).objectInfo != 0x00
                           || isCoveredByCastleRuin(verticesAround[i]))
                            return;
                    }
                    break;
                }
                case LandscapeObject::DeadTreeTrunk:
                case LandscapeObject::Bone1:
                case LandscapeObject::Cactus1:
                case LandscapeObject::BigDeadTree1:
                case LandscapeObject::Stone4:
                case LandscapeObject::WhaleSkeleton1: newObject = getRandomVariant(newObject, 2); break;
                case LandscapeObject::Stone1:
                case LandscapeObject::Pebble1: newObject = getRandomVariant(newObject, 3); break;
                case LandscapeObject::Stalagmite1: newObject = getRandomVariant(newObject, 7); break;
                case LandscapeObject::Bush1:
                {
                    constexpr std::array<LandscapeObject, 4> bushes = {LandscapeObject::Bush1, LandscapeObject::Bush2,
                                                                       LandscapeObject::Bush3, LandscapeObject::Bush4};
                    newObject = bushes[rand() % bushes.size()];
                    break;
                }
                case LandscapeObject::Shrub1:
                {
                    constexpr std::array<LandscapeObject, 4> shrubs = {LandscapeObject::Shrub1, LandscapeObject::Shrub2,
                                                                       LandscapeObject::Shrub3,
                                                                       LandscapeObject::Shrub4};
                    newObject = shrubs[rand() % shrubs.size()];
                    break;
                }
                case LandscapeObject::Mushroom1:
                {
                    constexpr std::array<LandscapeObject, 3> mushrooms = {
                      LandscapeObject::Mushroom1, LandscapeObject::Mushroom2, LandscapeObject::Mushroom3};
                    newObject = mushrooms[rand() % mushrooms.size()];
                    break;
                }
                case LandscapeObject::BigGrass:
                {
                    // 10% blue flowers, 30% big grass and 60% small grass
                    const int chance = rand() % 10;
                    if(chance == 0)
                        newObject = LandscapeObject::BlueFlowers;
                    else if(chance <= 3)
                        newObject = LandscapeObject::BigGrass;
                    else
                        newObject = LandscapeObject::SmallGrass;
                    break;
                }
                default: break;
            }
            curVertex.objectType = static_cast<Uint8>(newObject);
            curVertex.objectInfo = modeContent2;
        }
    }
    // The castle ruin affects buildings up to 2 vertices away
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);
    for(const Point32& vertex : tempVertices)
        modifyBuild(vertex);
}

void CMap::modifyAnimal(Position pos)
{
    if(mode == EDITOR_MODE_CUT)
    {
        map->getVertex(pos.x, pos.y).animal = 0x00;
    } else if(mode == EDITOR_MODE_ANIMAL)
    {
        // if there is another object at the vertex, return
        if(map->getVertex(pos.x, pos.y).animal != 0x00)
            return;

        if(modeContent > 0x00 && modeContent <= 0x06)
            map->getVertex(pos.x, pos.y).animal = modeContent;
    }
}

bool CMap::isCoveredByCastleRuin(Position pos)
{
    // The castle ruin also covers the vertices to its left, upper left and upper right, so look for it in the opposite
    // directions
    std::array<Point32, 7> verticesAround;
    calculateVerticesAround(verticesAround, pos);
    for(int i = 4; i < 7; i++)
    {
        const MapNode& neighbor = map->getVertex(verticesAround[i]);
        if(neighbor.objectInfo == 0xC8
           && static_cast<LandscapeObject>(neighbor.objectType) == LandscapeObject::CastleRuin)
            return true;
    }
    return false;
}

void CMap::modifyBuild(Position pos)
{
    // at first save all vertices we need to calculate the new building
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);

    /// evtl. keine festen werte sondern addition und subtraktion wegen originalkompatibilitaet (bei baeumen bspw. keine
    /// 0x00 sondern 0x68)

    Uint8 building;
    MapNode& curVertex = map->getVertex(pos.x, pos.y);
    const Uint8 height = curVertex.h;
    std::array<const MapNode*, 7> mapVertices;
    for(unsigned i = 0; i < mapVertices.size(); i++)
        mapVertices[i] = &map->getVertex(tempVertices[i]);

    // Determine building quality from terrain following s25client's BQCalculator:
    // Check the 6 terrain triangles around the point (same layout as World::getTerrainsAround):
    //   {nwNode.t1, nwNode.t2, neNode.t1, curNode.t2, curNode.t1, wNode.t2}
    // where t1 = rsuTexture, t2 = usdTexture
    int buildingHits = 0, mineHits = 0, flagHits = 0;
    bool danger = false;

    auto checkTerrainBQ = [&](const TerrainDesc* desc) {
        if(!desc)
            return;
        switch(desc->getBQ())
        {
            case TerrainBQ::Castle: ++buildingHits; break;
            case TerrainBQ::Mine: ++mineHits; break;
            case TerrainBQ::Flag: ++flagHits; break;
            case TerrainBQ::Danger: danger = true; break;
            default: break; // Nothing
        }
    };

    checkTerrainBQ(getTerrainDesc(*map, mapVertices[1]->rsuTexture)); // nwNode.t1
    checkTerrainBQ(getTerrainDesc(*map, mapVertices[1]->usdTexture)); // nwNode.t2
    checkTerrainBQ(getTerrainDesc(*map, mapVertices[2]->rsuTexture)); // neNode.t1
    checkTerrainBQ(getTerrainDesc(*map, mapVertices[0]->usdTexture)); // curNode.t2
    checkTerrainBQ(getTerrainDesc(*map, mapVertices[0]->rsuTexture)); // curNode.t1
    checkTerrainBQ(getTerrainDesc(*map, mapVertices[3]->usdTexture)); // wNode.t2

    if(danger)
        building = 0x00;
    else
    {
        if(mineHits == 6)
            building = 0x05;
        else if(buildingHits == 6)
            building = 0x04;
        else if(buildingHits || mineHits || flagHits)
            building = 0x01;
        else
            building = 0x00;
    }
    // Now reduce BQ based on altitude (matching s25client altitude checks)
    if(building == 0x04) // Castle
    {
        // flag point (SE neighbour) more than 1 higher? -> Flag
        if(mapVertices[6]->h > height + 1)
            building = 0x01;
        else
        {
            // Direct neighbours: Flag for altitude difference > 3
            for(int i = 1; i < 7; i++)
            {
                const auto tmpHeight = mapVertices[i]->h;
                if(height > tmpHeight + 3 || tmpHeight > height + 3)
                {
                    building = 0x01;
                    break;
                }
            }

            if(building == 0x04)
            {
                // Radius-2 neighbours: Hut (small house) for altitude difference > 2
                for(int i = 7; i < 19; i++)
                {
                    const auto tmpHeight = map->getVertex(tempVertices[i]).h;
                    if(height > tmpHeight + 2 || tmpHeight > height + 2)
                    {
                        building = 0x02;
                        break;
                    }
                }
            }
        }
    } else if(building == 0x05) // Mine
    {
        // Mines only possible till altitude diff of 3 to SE neighbour
        if(mapVertices[6]->h > height + 3)
            building = 0x01;
    }

    enum class Blocking
    {
        None,
        Single, // blocks only its own vertex
        Tree,
        Granite
    };
    const auto getBlocking = [&](unsigned i) {
        // The game removes trees and granite covered by a castle ruin, so check for the ruin first
        if(isCoveredByCastleRuin(tempVertices[i]))
            return Blocking::Single;
        switch(mapVertices[i]->objectInfo)
        {
            case 0xC4:
            case 0xC5:
            case 0xC6: return Blocking::Tree;
            case 0xCC:
            case 0xCD: return Blocking::Granite;
            case 0xC8:
                return isBlockingLandscapeObject(static_cast<LandscapeObject>(mapVertices[i]->objectType)) ?
                         Blocking::Single :
                         Blocking::None;
            default: return Blocking::None;
        }
    };

    if(getBlocking(0) != Blocking::None)
        building = 0x00;
    for(unsigned i = 1; i < 7 && building > 0x01; i++)
    {
        const Blocking blocking = getBlocking(i);
        // the flag of a building is at the lower right
        if(blocking == Blocking::Granite || (i == 6 && blocking != Blocking::None))
            building = 0x01;
        // mines are possible next to trees
        else if(blocking == Blocking::Tree && building != 0x05)
            building = 0x02;
        // a castle also covers the vertices to its left, upper left and upper right
        else if(blocking == Blocking::Single && building == 0x04 && i <= 3)
            building = 0x03;
    }

    // test for headquarters around the point
    // NOTE: In EDITORMODE don't test AT the point, cause in Original game we need a big house AT the point, otherwise
    // the game wouldn't set a player there
    if(building > 0x00)
    {
        for(int i = 1; i < 7; i++)
        {
            if(map->getVertex(tempVertices[i]).objectInfo == 0x80)
                building = 0x00;
        }
    }

    // test for headquarters around (second section)
    if(building > 0x01)
    {
        for(int i = 7; i < 19; i++)
        {
            if(map->getVertex(tempVertices[i]).objectInfo == 0x80)
            {
                if(i == 15 || i == 17 || i == 18)
                    building = 0x01;
                else
                {
                    // make middle house, but only if it's not a mine
                    if(building > 0x03 && building < 0x05)
                        building = 0x03;
                }
            }
        }
    }

    // Some additional information for "ingame"-building-calculation:
    // There is no difference between small, middle and big houses. If you set a small house on a vertex, the
    // buildings around will change like this where a middle or a big house.
    // Only a flag has another algorithm.
    //--Flagge einfuegen!!!

    curVertex.build = building;
}

void CMap::modifyResource(Position pos)
{
    // at first save all vertices we need to check
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);
    MapNode& curVertex = map->getVertex(pos.x, pos.y);
    std::array<const MapNode*, 7> mapVertices;
    for(unsigned i = 0; i < mapVertices.size(); i++)
        mapVertices[i] = &map->getVertex(tempVertices[i]);

    // SPECIAL CASE: test if we should set water only
    // test if vertex is surrounded by meadow and meadow-like textures
    // Original logic: both triangles for v0/v1, only rsu for v2, only usd for v3
    if(getTerrainDesc(*map, mapVertices[0]->rsuTexture)->is(ETerrain::Buildable)
       && getTerrainDesc(*map, mapVertices[0]->usdTexture)->is(ETerrain::Buildable)
       && getTerrainDesc(*map, mapVertices[1]->rsuTexture)->is(ETerrain::Buildable)
       && getTerrainDesc(*map, mapVertices[1]->usdTexture)->is(ETerrain::Buildable)
       && getTerrainDesc(*map, mapVertices[2]->rsuTexture)->is(ETerrain::Buildable)
       && getTerrainDesc(*map, mapVertices[3]->usdTexture)->is(ETerrain::Buildable))
    {
        curVertex.resource = 0x21;
    }
    // SPECIAL CASE: test if we should set fishes only
    // test if vertex is surrounded by water (first section) and at least one non-water texture in the second section
    // Original logic: both triangles for v0/v1, only rsu for v2, only usd for v3
    else if(nodeHasTerrainFlag(*map, *mapVertices[0], ETerrain::Shippable, true)
            && nodeHasTerrainFlag(*map, *mapVertices[1], ETerrain::Shippable, true)
            && getTerrainDesc(*map, mapVertices[2]->rsuTexture)->is(ETerrain::Shippable)
            && getTerrainDesc(*map, mapVertices[3]->usdTexture)->is(ETerrain::Shippable)
            && (!nodeHasTerrainFlag(*map, *mapVertices[2], ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, *mapVertices[3], ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, *mapVertices[4], ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, *mapVertices[5], ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, *mapVertices[6], ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[7]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[8]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[9]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[10]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[11]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[12]), ETerrain::Shippable, false)
                || !nodeHasTerrainFlag(*map, map->getVertex(tempVertices[14]), ETerrain::Shippable, false)))
    {
        curVertex.resource = 0x87;
    }
    // test if vertex is surrounded by mining textures
    // Original logic: both triangles for v0/v1, only rsu for v2, only usd for v3
    else if(getTerrainDesc(*map, mapVertices[0]->rsuTexture)->is(ETerrain::Mineable)
            && getTerrainDesc(*map, mapVertices[0]->usdTexture)->is(ETerrain::Mineable)
            && getTerrainDesc(*map, mapVertices[1]->rsuTexture)->is(ETerrain::Mineable)
            && getTerrainDesc(*map, mapVertices[1]->usdTexture)->is(ETerrain::Mineable)
            && getTerrainDesc(*map, mapVertices[2]->rsuTexture)->is(ETerrain::Mineable)
            && getTerrainDesc(*map, mapVertices[3]->usdTexture)->is(ETerrain::Mineable))
    {
        // check which resource to set
        if(mode == EDITOR_MODE_RESOURCE_RAISE)
        {
            // if there is no or another resource at the moment
            if(curVertex.resource == 0x40 || curVertex.resource < modeContent || curVertex.resource > modeContent + 6)
            {
                curVertex.resource = modeContent;
            } else if(curVertex.resource >= modeContent && curVertex.resource <= modeContent + 6)
            {
                // maximum not reached?
                if(curVertex.resource != modeContent + 6)
                    curVertex.resource++;
            }
        } else if(mode == EDITOR_MODE_RESOURCE_REDUCE)
        {
            // minimum not reached?
            if(curVertex.resource != 0x40)
            {
                curVertex.resource--;
                // minimum now reached? if so, set it to 0x40
                if(curVertex.resource == 0x48 || curVertex.resource == 0x50 || curVertex.resource == 0x58
                   // in case of coal we already have a 0x40, so don't check this
                )
                    curVertex.resource = 0x40;
            }
        } else if(curVertex.resource == 0x00)
            curVertex.resource = 0x40;
    } else
        curVertex.resource = 0x00;
}

void CMap::modifyPlayer(Position pos)
{
    // if we have repositioned a player, we need the old position to recalculate the buildings there
    bool PlayerRePositioned = false;
    int oldPositionX = 0;
    int oldPositionY = 0;
    MapNode& vertex = map->getVertex(pos.x, pos.y);

    // set player position
    if(mode == EDITOR_MODE_FLAG)
    {
        // only allowed on big houses (0x04) --> but in cheat mode within the game also small houses (0x02) are allowed
        if(vertex.build % 8 == 0x04 && vertex.objectInfo != 0x80)
        {
            vertex.objectType = modeContent;
            vertex.objectInfo = 0x80;

            // for compatibility with original settlers 2 we write the headquarters positions to the map header (for the
            // first 7 players)
            if(modeContent >= 0 && modeContent < 7)
            {
                map->HQx[modeContent] = pos.x;
                map->HQy[modeContent] = pos.y;
            }

            // save old position if exists
            if(PlayerHQx[modeContent] != 0xFFFF && PlayerHQy[modeContent] != 0xFFFF)
            {
                oldPositionX = PlayerHQx[modeContent];
                oldPositionY = PlayerHQy[modeContent];
                map->getVertex(oldPositionX, oldPositionY).objectType = 0x00;
                map->getVertex(oldPositionX, oldPositionY).objectInfo = 0x00;
                PlayerRePositioned = true;
            }
            PlayerHQx[modeContent] = pos.x;
            PlayerHQy[modeContent] = pos.y;

            // setup number of players in map header
            if(!PlayerRePositioned)
                map->player++;
        }
    }
    // delete player position
    else if(mode == EDITOR_MODE_FLAG_DELETE)
    {
        if(vertex.objectInfo == 0x80)
        {
            // at first delete the player position using the number of the player as saved in objectType
            if(vertex.objectType < MAXPLAYERS)
            {
                PlayerHQx[vertex.objectType] = 0xFFFF;
                PlayerHQy[vertex.objectType] = 0xFFFF;

                // for compatibility with original settlers 2 we write the headquarters positions to the map header (for
                // the first 7 players)
                if(vertex.objectType < 7)
                {
                    map->HQx[vertex.objectType] = 0xFFFF;
                    map->HQy[vertex.objectType] = 0xFFFF;
                }
            }

            vertex.objectType = 0x00;
            vertex.objectInfo = 0x00;

            // setup number of players in map header
            map->player--;
        }
    }

    // at least setup the possible building at the vertex and 2 sections around
    std::array<Point32, 19> tempVertices;
    calculateVerticesAround(tempVertices, pos);
    for(int i = 0; i < 19; i++)
        modifyBuild(tempVertices[i]);

    if(PlayerRePositioned)
    {
        calculateVerticesAround(tempVertices, Position(oldPositionX, oldPositionY));
        for(int i = 0; i < 19; i++)
            modifyBuild(tempVertices[i]);
    }
}

void CMap::calculateVertices()
{
    const bool even = Vertex_.y % 2 == 0;

    int index = 0;
    for(int i = -MAX_CHANGE_SECTION; i <= MAX_CHANGE_SECTION; i++)
    {
        if(abs(i) % 2 == 0)
        {
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION; j++, index++)
            {
                static_cast<Position&>(Vertices[index]) = Vertex_ + Position(j, i);
                if(Vertices[index].x < 0)
                    Vertices[index].x += map->width;
                else if(Vertices[index].x >= map->width)
                    Vertices[index].x -= map->width;
                if(Vertices[index].y < 0)
                    Vertices[index].y += map->height;
                else if(Vertices[index].y >= map->height)
                    Vertices[index].y -= map->height;
            }
        } else
        {
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION - 1; j++, index++)
            {
                static_cast<Position&>(Vertices[index]) = Vertex_ + Position(even ? j : j + 1, i);
                if(Vertices[index].x < 0)
                    Vertices[index].x += map->width;
                else if(Vertices[index].x >= map->width)
                    Vertices[index].x -= map->width;
                if(Vertices[index].y < 0)
                    Vertices[index].y += map->height;
                else if(Vertices[index].y >= map->height)
                    Vertices[index].y -= map->height;
            }
        }
    }
    // check if cursor vertices should change randomly
    if(VertexActivityRandom || VertexFillRandom)
        setupVerticesActivity();
}

template<size_t T_size>
void CMap::calculateVerticesAround(std::array<Point32, T_size>& newVertices, Position pos)
{
    int x = pos.x, y = pos.y;
    static_assert(T_size == 1u || T_size == 7u || T_size == 19u, "Only 1, 7 or 19 are allowed");
    bool even = false;
    if(y % 2 == 0)
        even = true;

    newVertices[0].x = x;
    newVertices[0].y = y;

    if(T_size >= 7u)
    {
        newVertices[1].x = x - (even ? 1 : 0);
        if(newVertices[1].x < 0)
            newVertices[1].x += map->width;
        newVertices[1].y = y - 1;
        if(newVertices[1].y < 0)
            newVertices[1].y += map->height;
        newVertices[2].x = x + (even ? 0 : 1);
        if(newVertices[2].x >= map->width)
            newVertices[2].x -= map->width;
        newVertices[2].y = y - 1;
        if(newVertices[2].y < 0)
            newVertices[2].y += map->height;
        newVertices[3].x = x - 1;
        if(newVertices[3].x < 0)
            newVertices[3].x += map->width;
        newVertices[3].y = y;
        newVertices[4].x = x + 1;
        if(newVertices[4].x >= map->width)
            newVertices[4].x -= map->width;
        newVertices[4].y = y;
        newVertices[5].x = x - (even ? 1 : 0);
        if(newVertices[5].x < 0)
            newVertices[5].x += map->width;
        newVertices[5].y = y + 1;
        if(newVertices[5].y >= map->height)
            newVertices[5].y -= map->height;
        newVertices[6].x = x + (even ? 0 : 1);
        if(newVertices[6].x >= map->width)
            newVertices[6].x -= map->width;
        newVertices[6].y = y + 1;
        if(newVertices[6].y >= map->height)
            newVertices[6].y -= map->height;
    }
    if(T_size >= 19)
    {
        newVertices[7].x = x - 1;
        if(newVertices[7].x < 0)
            newVertices[7].x += map->width;
        newVertices[7].y = y - 2;
        if(newVertices[7].y < 0)
            newVertices[7].y += map->height;
        newVertices[8].x = x;
        newVertices[8].y = y - 2;
        if(newVertices[8].y < 0)
            newVertices[8].y += map->height;
        newVertices[9].x = x + 1;
        if(newVertices[9].x >= map->width)
            newVertices[9].x -= map->width;
        newVertices[9].y = y - 2;
        if(newVertices[9].y < 0)
            newVertices[9].y += map->height;
        newVertices[10].x = x - (even ? 2 : 1);
        if(newVertices[10].x < 0)
            newVertices[10].x += map->width;
        newVertices[10].y = y - 1;
        if(newVertices[10].y < 0)
            newVertices[10].y += map->height;
        newVertices[11].x = x + (even ? 1 : 2);
        if(newVertices[11].x >= map->width)
            newVertices[11].x -= map->width;
        newVertices[11].y = y - 1;
        if(newVertices[11].y < 0)
            newVertices[11].y += map->height;
        newVertices[12].x = x - 2;
        if(newVertices[12].x < 0)
            newVertices[12].x += map->width;
        newVertices[12].y = y;
        newVertices[13].x = x + 2;
        if(newVertices[13].x >= map->width)
            newVertices[13].x -= map->width;
        newVertices[13].y = y;
        newVertices[14].x = x - (even ? 2 : 1);
        if(newVertices[14].x < 0)
            newVertices[14].x += map->width;
        newVertices[14].y = y + 1;
        if(newVertices[14].y >= map->height)
            newVertices[14].y -= map->height;
        newVertices[15].x = x + (even ? 1 : 2);
        if(newVertices[15].x >= map->width)
            newVertices[15].x -= map->width;
        newVertices[15].y = y + 1;
        if(newVertices[15].y >= map->height)
            newVertices[15].y -= map->height;
        newVertices[16].x = x - 1;
        if(newVertices[16].x < 0)
            newVertices[16].x += map->width;
        newVertices[16].y = y + 2;
        if(newVertices[16].y >= map->height)
            newVertices[16].y -= map->height;
        newVertices[17].x = x;
        newVertices[17].y = y + 2;
        if(newVertices[17].y >= map->height)
            newVertices[17].y -= map->height;
        newVertices[18].x = x + 1;
        if(newVertices[18].x >= map->width)
            newVertices[18].x -= map->width;
        newVertices[18].y = y + 2;
        if(newVertices[18].y >= map->height)
            newVertices[18].y -= map->height;
    }
}

void CMap::setupVerticesActivity()
{
    int index = 0;
    for(int i = -MAX_CHANGE_SECTION; i <= MAX_CHANGE_SECTION; i++)
    {
        if(abs(i) % 2 == 0)
        {
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION; j++, index++)
            {
                if(abs(i) <= ChangeSection_ && abs(j) <= ChangeSection_ - (ChangeSectionHexagonMode ? abs(i / 2) : 0))
                {
                    // check if cursor vertices should change randomly
                    if(VertexActivityRandom)
                        Vertices[index].active = (rand() % 2 == 1);
                    else
                        Vertices[index].active = true;

                    // decide which triangle-textures will be filled at this vertex (necessary for border)
                    Vertices[index].fill_rsu = VertexFillRSU || (VertexFillRandom && (rand() % 2 == 1));
                    Vertices[index].fill_usd = VertexFillUSD || (VertexFillRandom && (rand() % 2 == 1));

                    // if we have a ChangeSection greater than zero
                    if(ChangeSection_)
                    {
                        // if we are in hexagon mode
                        if(ChangeSectionHexagonMode)
                        {
                            // if we walk through the upper rows of the cursor field
                            if(i < 0)
                            {
                                // right vertex of the row
                                if(j == ChangeSection_ - abs(i / 2))
                                    Vertices[index].fill_usd = false;
                            }
                            // if we are at the last lower row
                            else if(i == ChangeSection_)
                            {
                                Vertices[index].fill_rsu = false;
                                Vertices[index].fill_usd = false;
                            }
                            // if we walk through the lower rows of the cursor field
                            else // if (i >= 0 && i != ChangeSection)
                            {
                                // left vertex of the row
                                if(j == -ChangeSection_ + abs(i / 2))
                                    Vertices[index].fill_rsu = false;
                                // right vertex of the row
                                else if(j == ChangeSection_ - abs(i / 2))
                                {
                                    Vertices[index].fill_rsu = false;
                                    Vertices[index].fill_usd = false;
                                }
                            }
                        }
                        // we are in square mode
                        else
                        {
                            // if we are at the last lower row or right vertex of the row
                            if(i == ChangeSection_ || j == ChangeSection_)
                            {
                                Vertices[index].fill_rsu = false;
                                Vertices[index].fill_usd = false;
                            }
                            // left vertex of the row
                            else if(j == -ChangeSection_)
                                Vertices[index].fill_rsu = false;
                        }
                    }
                } else
                {
                    Vertices[index].active = false;
                    Vertices[index].fill_rsu = false;
                    Vertices[index].fill_usd = false;
                }
            }
        } else
        {
            for(int j = -MAX_CHANGE_SECTION; j <= MAX_CHANGE_SECTION - 1; j++, index++)
            {
                if(abs(i) <= ChangeSection_
                   && (j < 0 ? abs(j) <= ChangeSection_ - (ChangeSectionHexagonMode ? abs(i / 2) : 0) :
                               j <= ChangeSection_ - 1 - (ChangeSectionHexagonMode ? abs(i / 2) : 0)))
                {
                    // check if cursor vertices should change randomly
                    if(VertexActivityRandom)
                        Vertices[index].active = (rand() % 2 == 1);
                    else
                        Vertices[index].active = true;

                    // decide which triangle-textures will be filled at this vertex (necessary for border)
                    Vertices[index].fill_rsu = VertexFillRSU || (VertexFillRandom && (rand() % 2 == 1));
                    Vertices[index].fill_usd = VertexFillUSD || (VertexFillRandom && (rand() % 2 == 1));

                    // if we have a ChangeSection greater than zero
                    if(ChangeSection_)
                    {
                        // if we are in hexagon mode
                        if(ChangeSectionHexagonMode)
                        {
                            // if we walk through the upper rows of the cursor field
                            if(i < 0)
                            {
                                // right vertex of the row
                                if(j == ChangeSection_ - 1 - abs(i / 2))
                                    Vertices[index].fill_usd = false;
                            }
                            // if we are at the last lower row
                            else if(i == ChangeSection_)
                            {
                                Vertices[index].fill_rsu = false;
                                Vertices[index].fill_usd = false;
                            }
                            // if we walk through the lower rows of the cursor field
                            else // if (i >= 0 && i != ChangeSection)
                            {
                                // left vertex of the row
                                if(j == -ChangeSection_ + abs(i / 2))
                                    Vertices[index].fill_rsu = false;
                                // right vertex of the row
                                else if(j == ChangeSection_ - 1 - abs(i / 2))
                                {
                                    Vertices[index].fill_rsu = false;
                                    Vertices[index].fill_usd = false;
                                }
                            }
                        }
                        // we are in square mode
                        else
                        {
                            // if we are at the last lower row
                            if(i == ChangeSection_)
                            {
                                Vertices[index].fill_rsu = false;
                                Vertices[index].fill_usd = false;
                            }
                            // right vertex of the row
                            else if(j == ChangeSection_ - 1)
                                Vertices[index].fill_usd = false;
                        }
                    }
                } else
                {
                    Vertices[index].active = false;
                    Vertices[index].fill_rsu = false;
                    Vertices[index].fill_usd = false;
                }
            }
        }
    }
    // NOTE: to understand this '-(ChangeSectionHexagonMode ? abs(i/2) : 0)'
    // if we don't change the cursor size in square-mode, but in hexagon mode,
    // at each row there have to be missing as much vertices as the row number is
    // i = row number --> so at the left side of the row there are missing i/2
    // and at the right side there are missing i/2. That makes it look like an hexagon.
}
