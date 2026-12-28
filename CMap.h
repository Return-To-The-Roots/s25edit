// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "defines.h"
#include <boost/filesystem/path.hpp>
#include <Point.h>
#include <Rect.h>
#include <SDL.h>
#include <array>
#include <list>
#include <memory>
#include <optional>
#include <string>

/// Area of the special objects icon in the right menu bar that opens the menu when clicked,
/// relative to the middle of the window's right edge
constexpr Rect SPECIAL_OBJECTS_ICON_AREA(-37, -202, 37, 37);
/// Area of the tent picture drawn as that icon, relative to the same point
constexpr Rect SPECIAL_OBJECTS_ICON_PICTURE_AREA(SPECIAL_OBJECTS_ICON_AREA.left + 1, SPECIAL_OBJECTS_ICON_AREA.top + 9,
                                                 32, 18);

struct SavedVertex
{
    template<typename T>
    struct ArrayPtr
    {
        std::unique_ptr<T> array_;
        auto& operator[](size_t index) { return (*array_)[index]; }
        const auto& operator[](size_t index) const { return (*array_)[index]; }
        ArrayPtr() : array_(std::make_unique<T>()) {}
    };
    Position pos;
    // NUM_NODES = number of vertices in one row or col
    //+ 10 because if we raise a vertex then the other vertices will be raised too after 5 times
    // this ranges up to 10 vertices
    //+ 2 because modifications on a vertex will touch building and shading around
    // Using int due to signed arithmetic used later
    static constexpr int NODES_PER_DIR = MAX_CHANGE_SECTION + 10 + 2;
    static constexpr size_t NUM_NODES = NODES_PER_DIR * 2 + 1;
    using PointArray = std::array<std::array<MapNode, NUM_NODES>, NUM_NODES>;
    // Use a unique pointer to not create huge stack arrays
    ArrayPtr<PointArray> PointsArroundVertex;
};

class CMap
{
    friend class CDebug;
    friend class CSurface;

private:
    boost::filesystem::path filepath_;
    SdlSurface Surf_Map;
    SdlSurface Surf_RightMenubar;
    /// Step of the water and lava animation that is currently shown
    std::optional<unsigned> waterAndLavaStep;
    /// Sets the colors of water and lava in the terrain to the given step of their animation
    void setWaterAndLavaColors(unsigned step);
    /// Keeps the terrain and objects of the map, but shows and handles them as in the new landscape
    void changeLandscape(MapType type);
    std::unique_ptr<bobMAP> map;
    DisplayRectangle displayRect;
    bool active;
    Position Vertex_;
    bool RenderBuildHelp;
    bool RenderBorders;
    int BitsPerPixel;
    // editor mode variables
    int mode;
    /// Mode to return to when the held key is released
    int lastMode;
    /// Held key that temporarily switched the mode, or SDLK_UNKNOWN
    SDL_Keycode heldModeKey_ = SDLK_UNKNOWN;
    // these variables are used by the callback functions to define what new data should go into the vertex
    int modeContent;
    int modeContent2;
    // is the user currently modifying?
    bool modify;
    // necessary for "undo"- and "do"-function
    bool saveCurrentVertices;
    std::list<SavedVertex> undoBuffer;
    std::list<SavedVertex> redoBuffer;
    // get the number of the triangle nearest to cursor and save it to VertexX and VertexY
    void storeVerticesFromMouse(Position mousePos, Uint8 MouseState);
    // last mouse position (display coordinates)
    Position lastMousePos_ = Position(0, 0);
    // counts the distance from the cursor vertex to the farest vertex that can be involved in changes (0 - only cursor
    // vertex, 1 - six vertices around the cursor vertex ....) (editor mode)
    int ChangeSection_;
    // in some cases we change the ChangeSection manually but want to reset it (this is user friendly)
    int lastChangeSection;
    // decides what to do if user presses '+' or '-', if true, then cursor will increase like an hexagon, otherwise like
    // a square
    bool ChangeSectionHexagonMode;
    // user can decide that only RSU-Triangles will be filled (within the cursor field)
    bool VertexFillRSU;
    // user can decide that only USD-Triangles will be filled (within the cursor field)
    bool VertexFillUSD;
    // user can decide that all triangles will be filled randomly (within the cursor field)
    bool VertexFillRandom;
    // user can set activity to random, so all active cursor vertices (within the ChangeSection) will change each
    // gameloop
    bool VertexActivityRandom;
    // counts how many vertices we have around the cursor (and including the cursor)
    int VertexCounter;
    // array to store all vertices (editor mode) --> after constructing class CMap this will have 'VertexCounter'
    // elements
    std::vector<cursorPoint> Vertices;
    // these are the new (internal) values for player positions (otherwise we had to walk through the objectXXXX-Blocks
    // step by step)
    std::array<Uint16, MAXPLAYERS> PlayerHQx;
    std::array<Uint16, MAXPLAYERS> PlayerHQy;
    // maximum value of height (user can modify this)
    Uint8 MaxRaiseHeight;
    Uint8 MinReduceHeight;
    // lock vertical or horizontal movement
    bool HorizontalMovementLocked;
    bool VerticalMovementLocked;
    std::optional<Position> startScrollPos;
    /// Drag the map with the cursor instead of keeping the cursor at startScrollPos
    bool dragScrolling_ = false;

    void startScrolling(Position pos);

public:
    CMap(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath);
    ~CMap();
    void constructMap(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath = {});
    static std::unique_ptr<bobMAP> generateMap(int width = 32, int height = 32, MapType type = MAP_GREENLAND,
                                               TriangleTerrainType texture = TRIANGLE_TEXTURE_MEADOW1, int border = 4,
                                               int border_texture = TRIANGLE_TEXTURE_WATER);
    /// Returns nullptr if the file is missing or damaged
    static std::unique_ptr<bobMAP> loadMap(const boost::filesystem::path& filepath);
    void destructMap();
    void loadMapPics();
    static void unloadMapPics();

    void moveMap(Position offset);
    bool isScrolling() const { return startScrollPos.has_value(); }
    /// While scrolling (unless dragging the map), the cursor stays at the start position. SDL moves the real cursor to
    /// the center of the window after each movement, so only the movements in the mouse events are used, not their
    /// positions.
    bool isCursorFrozen() const { return isScrolling() && !dragScrolling_; }
    void stopScrolling();
    /// Stop scrolling or modifying the map if the mouse button for it is no longer held
    void stopActionsOfReleasedButtons(Uint32 heldButtons);
    void stopModifying() { modify = false; }
    void onMouseMotion(const SDL_MouseMotionEvent& motion);
    void onMouseButton(const SDL_MouseButtonEvent& button);
    void onKey(const SDL_KeyboardEvent& key);
    void setActive() { active = true; }
    void setInactive() { active = false; }
    bool isActive() const { return active; }
    int getVertexX() const { return Vertex_.x; }
    int getVertexY() const { return Vertex_.y; }
    /// Returns the screen position of the vertex at its current height,
    /// in the copy of the repeated map closest to the mouse.
    Position vertexScreenPos(Position vertexPos) const;
    auto getMaxRaiseHeight() const { return MaxRaiseHeight; }
    auto getMinReduceHeight() const { return MinReduceHeight; }
    bool isHorizontalMovementLocked() const { return HorizontalMovementLocked; }
    bool isVerticalMovementLocked() const { return VerticalMovementLocked; }
    bool getRenderBuildHelp() const { return RenderBuildHelp; }
    bool getRenderBorders() const { return RenderBorders; }
    int getBitsPerPixel() const { return BitsPerPixel; }
    void setBitsPerPixel(int bbp)
    {
        BitsPerPixel = bbp;
        Surf_Map.reset();
    }
    void setMode(int mode) { this->mode = mode; }
    int getMode() const { return mode; }
    void setModeContent(int modeContent) { this->modeContent = modeContent; }
    void setModeContent(LandscapeObject object) { modeContent = static_cast<int>(object); }
    void setModeContent2(int modeContent2) { this->modeContent2 = modeContent2; }
    int getModeContent() const { return modeContent; }
    int getModeContent2() const { return modeContent2; }
    bobMAP* getMap() { return map.get(); }
    SDL_Surface* getSurface()
    {
        render();
        return Surf_Map.get();
    }
    DisplayRectangle getDisplayRect() { return displayRect; }
    void setDisplayRect(const DisplayRectangle& displayRect) { this->displayRect = displayRect; }
    auto& getPlayerHQx() { return PlayerHQx; }
    auto& getPlayerHQy() { return PlayerHQy; }
    const boost::filesystem::path& getFilepath() const { return filepath_; }
    void setFilepath(boost::filesystem::path filepath) { filepath_ = std::move(filepath); }
    std::string getMapname() const { return map->getName(); }
    void setMapname(const std::string& name) { map->setName(name); }
    std::string getAuthor() const { return map->getAuthor(); }
    void setAuthor(const std::string& author) { map->setAuthor(author); }

    void drawMinimap(std::vector<uint32_t>& pixels, int w, int h, int& scale);
    void render();
    // get and set some variables necessary for cursor behavior
    void setHexagonMode(bool HexagonMode)
    {
        ChangeSectionHexagonMode = HexagonMode;
        setupVerticesActivity();
    }
    bool getHexagonMode() const { return ChangeSectionHexagonMode; }
    void setVertexFillRSU(bool fillRSU)
    {
        VertexFillRSU = fillRSU;
        setupVerticesActivity();
    }
    bool getVertexFillRSU() const { return VertexFillRSU; }
    void setVertexFillUSD(bool fillUSD)
    {
        VertexFillUSD = fillUSD;
        setupVerticesActivity();
    }
    bool getVertexFillUSD() const { return VertexFillUSD; }
    void setVertexFillRandom(bool fillRandom)
    {
        VertexFillRandom = fillRandom;
        setupVerticesActivity();
    }
    bool getVertexFillRandom() const { return VertexFillRandom; }
    void setVertexActivityRandom(bool activityRandom)
    {
        VertexActivityRandom = activityRandom;
        setupVerticesActivity();
    }
    bool getVertexActivityRandom() const { return VertexActivityRandom; }

private:
    // this will calculate ALL vertices for the whole square
    void calculateVertices();
    // this will calculate the vertices two sections around one vertex (like a great hexagon) --> necessary to calculate
    // the possible building for a vertex  view this pic to understand the indices
    //              X=7     X=8     X=9
    //          X=10    X=1     X=2     X=11
    //      X=12    X=3     X=0     X=4     X=13
    //          X=14    X=5     X=6     X=15
    //              X=16    X=17    X=18
    template<size_t T_size>
    void calculateVerticesAround(std::array<Point32, T_size>& newVertices, Position pos);
    // this will setup the 'active' variable of each vertices depending on 'ChangeSection'
    void setupVerticesActivity();
    void modifyVertex();
    void modifyHeightRaise(Position pos);
    void modifyHeightReduce(Position pos);
    void modifyHeightPlane(Position pos, Uint8 h);
    void modifyHeightMakeBigHouse(Position pos);
    void modifyShading(Position pos);
    void modifyTexture(Position pos, bool rsu, bool usd);
    void modifyTextureMakeHarbour(Position pos);
    void modifyObject(Position pos);
    void modifyAnimal(Position pos);
    /// Returns whether the vertex is covered by a castle ruin that stands on another vertex
    bool isCoveredByCastleRuin(Position pos);
    void modifyBuild(Position pos);
    void modifyResource(Position pos);
    void modifyPlayer(Position pos);
    void rotateMap();
    void MirrorMapOnXAxis();
    void MirrorMapOnYAxis();
    void onLeftMouseDown(const Point32& pos);
};

/// Returns the terrain of a texture value from the map, or nullptr if it is unknown. The second lava of the wasteland
/// is normal lava in the other landscapes.
const TerrainDesc* getTerrainDesc(const bobMAP& map, Uint8 rawTextureId);
/// Returns the texture value with the second lava of the wasteland (0x11) replaced by normal lava (0x10) if the map has
/// a landscape where 0x11 cannot be used. All other terrain and the flags, e.g. for harbors, stay the same.
Uint8 getLandscapeTexture(const bobMAP& map, Uint8 rawTextureId);
