// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "SdlSurface.h"
#include "gameData/DescIdx.h"
#include <SDL.h>
#include <array>
#include <string>
#include <vector>

// structure for display, cause SDL_Rect's datatypes are too small
using DisplayRectangle = RectBase<Sint32>;
using Point16 = Point<Sint16>;
using Point32 = Point<Sint32>;
using Extent16 = Point<Uint16>;

constexpr int positiveModulo(int value, int divisor)
{
    // C++ % can be negative for negative inputs; this always returns [0, divisor-1]
    return ((value % divisor) + divisor) % divisor;
}

/// Division rounding towards negative infinity (for positive divisors)
constexpr int floorDiv(int value, int divisor)
{
    return (value - positiveModulo(value, divisor)) / divisor;
}

struct TerrainDesc;

// define the mode to compile (if all is uncommented, the game will compile in normal mode
// in admin mode, there are some key combos to open debugger, resource viewer and so on
// #define _ADMINMODE

// callback parameters
enum
{
    // NOTE: we don't have a global WINDOW_QUIT_MESSAGE, cause if there were more than one window created by a callback
    // function
    //      we wouldn't know which window was closed by the user. so we need a specified quit-message for each window.

    // first call of a callback function
    INITIALIZING_CALL = -1,
    // a callback that is registered at the gameloop will be called from the gameloop with this value
    CALL_FROM_GAMELOOP = -2,
    // if user goes to main menu, all menubar callbacks will be called with MAP_QUIT
    MAP_QUIT = -3,
    // parameter for closing the debugger window
    DEBUGGER_QUIT = -4,
    // this will happen every time the user clicks anywhere on the window
    WINDOW_CLICKED_CALL = -5,
    // this window quit message is ONLY usable to call a callback function explicit with this value
    WINDOW_QUIT_MESSAGE = -6,
    // this will happen every time the window is resized
    WINDOW_RESIZED_CALL = -7
};

// BOBTYPES
enum
{
    BOBTYPE01 = 1,
    BOBTYPE02 = 2,
    BOBTYPE03 = 3,
    BOBTYPE04 = 4,
    BOBTYPE05 = 5,
    BOBTYPE07 = 7,
    BOBTYPE14 = 14
};

// FILE ENDINGS
enum
{
    LST = 0,
    BOB,
    IDX,
    BBM,
    LBM,
    WLD,
    SWD,
    GOU
};

/// Copy of a picture, scaled for the zoomed map
struct ScaledSurface
{
    SdlSurface surface;
    /// The copy is `factor` times the size of the picture, scaled around the picture's point `origin`
    float factor = 0;
    Position origin;
};

// Structure for Bobtypes 2 (RLE-Bitmaps), 4 (specific Bitmaps), 14 (uncompressed Bitmaps)
struct bobBMP
{
    Sint16 nx;
    Sint16 ny;
    Uint16 w;
    Uint16 h;
    Extent16 getSize() const { return {w, h}; }
    SdlSurface surface;
    ScaledSurface scaled;
};

// Structure for Bobtype 5 (Palette)
using bobPAL = std::array<SDL_Color, 256>;

// Structure for Bobtype 7 (Shadow-Bitmaps)
struct bobSHADOW
{
    Sint16 nx;
    Sint16 ny;
    Uint16 w;
    Uint16 h;
    SdlSurface surface;
    ScaledSurface scaled;
};

// Datatypes for the Map
// vector structure
struct vector
{
    float x, y, z;
};
struct IntVector
{
    Sint32 x, y, z;
};
// structure for the 250 9Byte-Items from die 2250Bytes long map header
struct MapHeaderItem
{
    Uint8 type; // land or water (snow, swamp and lava are not counted)
    Uint16 x;
    Uint16 y;
    Uint32 area; // number of vertices this area has
};

/// Range of the vertex heights and the height of flat ground
constexpr Uint8 MIN_VERTEX_HEIGHT = 0x00;
constexpr Uint8 GROUND_VERTEX_HEIGHT = 0x0A;
constexpr Uint8 MAX_VERTEX_HEIGHT = 0x3C;

// Object types of the landscape objects, which have the object info 0xC8 (blocks 5 and 6 in WLD_reference.md)
enum class LandscapeObject : Uint8
{
    Mushroom1 = 0x00,
    Mushroom2 = 0x01,
    Stone1 = 0x02,
    Stone2 = 0x03,
    Stone3 = 0x04,
    DeadTreeTrunk = 0x05,
    DeadTree = 0x06,
    Bone1 = 0x07,
    Bone2 = 0x08,
    Flowers = 0x09,
    Bush1 = 0x0A,
    BigRock = 0x0B,
    Cactus1 = 0x0C,
    Cactus2 = 0x0D,
    Shrub1 = 0x0E,
    Shrub2 = 0x0F,
    Bush2 = 0x10,
    Bush3 = 0x11,
    Bush4 = 0x12,
    Shrub3 = 0x13,
    Shrub4 = 0x14,
    StrandedShip = 0x15,
    Gate = 0x16,
    OpenGate = 0x17,
    Stalagmite1 = 0x18,
    Stalagmite2 = 0x19,
    Stalagmite3 = 0x1A,
    Stalagmite4 = 0x1B,
    Stalagmite5 = 0x1C,
    Stalagmite6 = 0x1D,
    Stalagmite7 = 0x1E,
    BigDeadTree1 = 0x1F,
    BigDeadTree2 = 0x20,
    RibCage = 0x21,
    Mushroom3 = 0x22,
    Stone4 = 0x23,
    Stone5 = 0x24,
    Pebble1 = 0x25,
    Pebble2 = 0x26,
    Pebble3 = 0x27,
    BigGrass = 0x28,
    BlueFlowers = 0x29,
    SmallGrass = 0x2A,
    Snowman = 0x2B,
    Tent = 0x2C,
    GuardhouseRuin = 0x2D,
    GuardTowerRuin = 0x2E,
    CastleRuin = 0x2F,
    Doll = 0x30,
    VikingWithBoat = 0x31,
    Scrolls = 0x32,
    WhaleSkeleton1 = 0x33,
    WhaleSkeleton2 = 0x34,
    Cave = 0x35,
};
static constexpr auto maxEnumValue(LandscapeObject)
{
    return LandscapeObject::Cave;
}

/// Returns whether a landscape object of this type prevents building on its vertex
constexpr bool isBlockingLandscapeObject(LandscapeObject object)
{
    // stranded ship, gates, stalagmites, big dead trees and rib cage
    if(object >= LandscapeObject::StrandedShip && object <= LandscapeObject::RibCage)
        return true;
    // tent, ruins, doll, viking, scrolls, whale skeletons and cave
    if(object >= LandscapeObject::Tent && object <= LandscapeObject::Cave)
        return true;
    return object == LandscapeObject::BigRock;
}

// point structure
struct MapNode
{
    Uint16 VertexX; /* number of the vertex on x-axis */
    Uint16 VertexY; /* number of the vertex on y-axis */
    Sint32 x;
    Sint32 y; /* calculated with section 1 */
    int z;    /* calculated with section 1 */
    Uint8 h;  /* section 1 */
    Sint32 i; /* calculated light values for new shading by SGE (a 16 bit integer shifted left 16 times --> fixed point
                 math for speed) */
    vector flatVector;
    vector normVector;
    Uint8 rsuTexture; /* section 2 */
    Uint8 usdTexture; /* section 3 */
    Uint8 road;       /* section 4 */
    Uint8 objectType; /* section 5 */
    Uint8 objectInfo; /* section 6 */
    Uint8 animal;     /* section 7 */
    Uint8 unknown1;   /* section 8 */
    Uint8 build;      /* section 9 */
    Uint8 unknown2;   /* section 10 */
    Uint8 unknown3;   /* section 11 */
    Uint8 resource;   /* section 12 */
    Uint8 shading;    /* section 13 */
    Uint8 unknown5;   /* section 14 */

    /// Returns whether this node has an animal. A few maps contain higher values, which are meaningless leftovers.
    bool hasAnimal() const { return animal >= 0x01 && animal <= 0x06; }

    operator IntVector() const
    {
        IntVector result;
        result.x = x;
        result.y = y;
        result.z = z;
        return result;
    }
};
// map types
enum MapType
{
    MAP_GREENLAND = 0x00,
    MAP_WASTELAND = 0x01,
    MAP_WINTERLAND = 0x02
};
// map strutcture
struct bobMAP
{
    /// Maximum number of characters in the name and the author, given by the map file format
    static constexpr std::size_t MAX_NAME_LENGTH = 20;

    Uint16 height;
    Uint16 height_old;
    unsigned height_pixel;
    Uint16 width;
    Uint16 width_old;
    unsigned width_pixel;
    MapType type;
    Uint8 player;
    // these are the original values
    std::array<Uint16, 7> HQx;
    std::array<Uint16, 7> HQy;
    // 250 items from the big map header
    std::array<MapHeaderItem, 250> header;
    std::vector<MapNode> vertex;
    MapNode& getVertex(unsigned x, unsigned y) { return vertex[y * width + x]; }
    MapNode& getVertex(Point32 pos) { return vertex[pos.y * width + pos.x]; }
    const MapNode& getVertex(unsigned x, unsigned y) const { return vertex[y * width + x]; }
    const MapNode& getVertex(Point32 pos) const { return vertex[pos.y * width + pos.x]; }
    std::vector<DescIdx<TerrainDesc>> s2IdToTerrain;
    // Initializes or updates the vertex indices and coordinates
    void initVertexCoords();
    /// Updates x,y,z positions (e.g. after height change)
    void updateVertexCoords();
    /// Returns the position closest to `ref` that shows the same point of the repeated map as `pos`.
    Point32 nearestCopy(Point32 pos, Point32 ref) const;

    // Name and author are always UTF-8; map files store them in CP437.
    const std::string& getName() const { return name; }
    const std::string& getAuthor() const { return author; }
    void setName(const std::string& newName) { name = newName; }
    void setAuthor(const std::string& newAuthor) { author = newAuthor; }

private:
    std::string name;
    std::string author;
};
// structure to save vertex coordinates
struct cursorPoint : public Point32
{
    bool active;
    bool fill_rsu;
    bool fill_usd;
};

// IMPORTANT: for enumerating the contents of loaded files put the constants in the right order here.
//           if the order of file loading changes, so change the constants in the same way!
//           (these are the array-indices for an array of BobtypeBMP-Structures)

// enumeration for BobtypePAL (palettes)
enum
{
    RESOURCE_PALETTE = 0,
    IO_PALETTE
};

// font alignment (after all used by CFont and other objects using CFont)
enum class FontAlign
{
    Left = 0,
    Middle,
    Right
};

enum class FontColor
{
    Blue,
    Red,
    Orange,
    Green,
    MintGreen,
    Yellow,
    BrightRed,
};
constexpr unsigned NUM_FONT_COLORS = static_cast<unsigned>(FontColor::BrightRed) + 1u;

/// Font sizes matching their indices in fonts.lst
enum class FontSize
{
    Small,
    Medium,
    Large
};
/// Pixel height of Latin glyphs for the given font size, available once CFont::loadFonts() has succeeded
unsigned getFontHeight(FontSize size);
/// Height of 1 line for the given font including vertical spacing
inline unsigned getLineHeight(FontSize size)
{
    const auto fontHeight = getFontHeight(size);
    switch(size)
    {
        default:
        case FontSize::Small: return fontHeight + 1;
        case FontSize::Medium: return fontHeight + 2;
        case FontSize::Large: return fontHeight + 3;
    }
}

// player colors, necessary for read_bob04 and font coloring
enum
{
    PLAYER_BLUE = 0x80,
    PLAYER_RED = 0x88,
    PLAYER_ORANGE = 0x04,
    PLAYER_GREEN = 0x85,
    PLAYER_MINTGREEN = 0x94,
    PLAYER_YELLOW = 0x01,
    PLAYER_RED_BRIGHT = 0x10
};

// enumeration for BobtypeBMP (pics)
enum
{
    // BEGIN: /GFX/PICS/SETUP997.LBM
    SPLASHSCREEN_LOADING_S2SCREEN = 0,
    // END: /GFX/PICS/SETUP997.LBM

    // BEGIN: /GFX/PICS/SETUP000.LBM
    SPLASHSCREEN_MAINMENU_BROWN,
    // END: /GFX/PICS/SETUP000.LBM

    // BEGIN: /GFX/PICS/SETUP010.LBM
    SPLASHSCREEN_MAINMENU,
    // END: /GFX/PICS/SETUP010.LBM

    // BEGIN: /GFX/PICS/SETUP011.LBM
    SPLASHSCREEN_SUBMENU1,
    // END: /GFX/PICS/SETUP011.LBM

    // BEGIN: /GFX/PICS/SETUP012.LBM
    SPLASHSCREEN_SUBMENU2,
    // END: /GFX/PICS/SETUP012.LBM

    // BEGIN: /GFX/PICS/SETUP013.LBM
    SPLASHSCREEN_SUBMENU3,
    // END: /GFX/PICS/SETUP013.LBM

    // BEGIN: /GFX/PICS/SETUP014.LBM
    SPLASHSCREEN_SUBMENU4,
    // END: /GFX/PICS/SETUP014.LBM

    // BEGIN: /GFX/PICS/SETUP015.LBM
    SPLASHSCREEN_SUBMENU5,
    // END: /GFX/PICS/SETUP015.LBM

    // BEGIN: /GFX/PICS/SETUP666.LBM
    SPLASHSCREEN_UNIVERSE1,
    // END: /GFX/PICS/SETUP666.LBM

    // BEGIN: /GFX/PICS/SETUP667.LBM
    SPLASHSCREEN_SUN1,
    // END: /GFX/PICS/SETUP667.LBM

    // BEGIN: /GFX/PICS/SETUP801.LBM
    SPLASHSCREEN_SETUP801,
    // END: /GFX/PICS/SETUP801.LBM

    // BEGIN: /GFX/PICS/SETUP802.LBM
    SPLASHSCREEN_LOADING_STANDARD,
    // END: /GFX/PICS/SETUP802.LBM

    // BEGIN: /GFX/PICS/SETUP803.LBM
    SPLASHSCREEN_LOADING_GREENLAND1,
    // END: /GFX/PICS/SETUP803.LBM

    // BEGIN: /GFX/PICS/SETUP804.LBM
    SPLASHSCREEN_LOADING_WASTELAND,
    // END: /GFX/PICS/SETUP804.LBM

    // BEGIN: /GFX/PICS/SETUP805.LBM
    SPLASHSCREEN_LOADING_GREENLAND2,
    // END: /GFX/PICS/SETUP805.LBM

    // BEGIN: /GFX/PICS/SETUP806.LBM
    SPLASHSCREEN_LOADING_GREENLAND3,
    // END: /GFX/PICS/SETUP806.LBM

    // BEGIN: /GFX/PICS/SETUP810.LBM
    SPLASHSCREEN_LOADING_WINTER1,
    // END: /GFX/PICS/SETUP810.LBM

    // BEGIN: /GFX/PICS/SETUP811.LBM
    SPLASHSCREEN_LOADING_WINTER2,
    // END: /GFX/PICS/SETUP811.LBM

    // BEGIN: /GFX/PICS/SETUP895.LBM
    SPLASHSCREEN_LOADING_SETUP895,
    // END: /GFX/PICS/SETUP895.LBM

    // BEGIN: /GFX/PICS/SETUP896.LBM
    SPLASHSCREEN_LOADING_ROMANCAMPAIGN1,
    // END: /GFX/PICS/SETUP896.LBM

    // BEGIN: /GFX/PICS/SETUP897.LBM
    SPLASHSCREEN_LOADING_ROMANCAMPAIGN2,
    // END: /GFX/PICS/SETUP897.LBM

    // BEGIN: /GFX/PICS/SETUP898.LBM
    SPLASHSCREEN_LOADING_ROMANCAMPAIGN3,
    // END: /GFX/PICS/SETUP898.LBM

    // BEGIN: /GFX/PICS/SETUP899.LBM
    SPLASHSCREEN_LOADING_ROMANCAMPAIGN_GREY,
    // END: /GFX/PICS/SETUP899.LBM

    // BEGIN: /GFX/PICS/SETUP990.LBM
    SPLASHSCREEN_SETUP990,
    // END: /GFX/PICS/SETUP990.LBM

    // BEGIN: /GFX/PICS/WORLD.LBM
    SPLASHSCREEN_WORLDCAMPAIGN,
    // END: /GFX/PICS/WORLD.LBM

    // BEGIN: /GFX/PICS/WORLDMSK.LBM
    SPLASHSCREEN_WORLDCAMPAIGN_SECTIONS,
    // END: /GFX/PICS/WORLDMSK.LBM

    // BEGIN: /DATA/RESOURCE.IDX (AND /DATA/RESOURCE.DAT) OR /DATA/EDITRES.IDX (AND /DATA/EDITRES.DAT)
    // The fonts at the start of these files are skipped because text is drawn with the RTTR fonts.
    // Main resources (frames, cursor, ...) follow.
    // resolution behind means not resolution of the pic but window resolution the pic belongs to
    MAINFRAME_640_480,
    SPLITFRAME_LEFT_640_480,
    SPLITFRAME_RIGHT_640_480,
    MAINFRAME_800_600,
    SPLITFRAME_LEFT_800_600,
    SPLITFRAME_RIGHT_800_600,
    MAINFRAME_1024_768,
    SPLITFRAME_LEFT_1024_768,
    SPLITFRAME_RIGHT_1024_768,
    MAINFRAME_LEFT_1280_1024,
    MAINFRAME_RIGHT_1280_1024,
    SPLITFRAME_LEFT_1280_1024,
    SPLITFRAME_RIGHT_1280_1024,
    STATUE_UP_LEFT,
    STATUE_UP_RIGHT,
    STATUE_DOWN_LEFT,
    STATUE_DOWN_RIGHT,
    SPLITFRAME_ADDITIONAL_LEFT_640_480,
    SPLITFRAME_ADDITIONAL_RIGHT_640_480,
    SPLITFRAME_ADDITIONAL_LEFT_800_600,
    SPLITFRAME_ADDITIONAL_RIGHT_800_600,
    SPLITFRAME_ADDITIONAL_LEFT_1024_768,
    SPLITFRAME_ADDITIONAL_RIGHT_1024_768,
    SPLITFRAME_ADDITIONAL_LEFT_1280_1024,
    SPLITFRAME_ADDITIONAL_RIGHT_1280_1024,
    MENUBAR,
    CURSOR,
    CURSOR_CLICKED,
    CROSS,
    MOON,
    CIRCLE_HIGH_GREY,
    CIRCLE_FLAT_GREY,
    WINDOW_LEFT_UPPER_CORNER,
    WINDOW_RIGHT_UPPER_CORNER,
    WINDOW_LEFT_FRAME,
    WINDOW_RIGHT_FRAME,
    WINDOW_LOWER_FRAME,
    WINDOW_BACKGROUND,
    WINDOW_UPPER_FRAME,
    WINDOW_UPPER_FRAME_MARKED,
    WINDOW_UPPER_FRAME_CLICKED,
    WINDOW_CORNER_RECTANGLE,
    WINDOW_BUTTON_RESIZE,
    WINDOW_BUTTON_CLOSE,
    WINDOW_BUTTON_MINIMIZE,
    WINDOW_CORNER_RECTANGLE_2, // unknown function
    WINDOW_BUTTON_RESIZE_CLICKED,
    WINDOW_BUTTON_CLOSE_CLICKED,
    WINDOW_BUTTON_MINIMIZE_CLICKED,
    WINDOW_CORNER_RECTANGLE_3, // unknown function
    WINDOW_BUTTON_RESIZE_MARKED,
    WINDOW_BUTTON_CLOSE_MARKED,
    WINDOW_BUTTON_MINIMIZE_MARKED,
    // END: /DATA/RESOURCE.IDX (AND /DATA/RESOURCE.DAT) OR /DATA/EDITRES.IDX (AND /DATA/EDITRES.DAT)

    // BEGIN: /DATA/IO/EDITIO.IDX (AND /DATA/IO/EDITIO.DAT)
    BUTTON_GREY_BRIGHT,
    BUTTON_GREY_DARK,
    BUTTON_RED1_BRIGHT,
    BUTTON_RED1_DARK,
    BUTTON_GREEN1_BRIGHT,
    BUTTON_GREEN1_DARK,
    BUTTON_GREEN2_BRIGHT,
    BUTTON_GREEN2_DARK,
    BUTTON_RED2_BRIGHT,
    BUTTON_RED2_DARK,
    BUTTON_STONE_BRIGHT,
    BUTTON_STONE_DARK,
    BUTTON_GREY_BACKGROUND,
    BUTTON_RED1_BACKGROUND,
    BUTTON_GREEN1_BACKGROUND,
    BUTTON_GREEN2_BACKGROUND,
    BUTTON_RED2_BACKGROUND,
    BUTTON_STONE_BACKGROUND,
    MENUBAR_BUILDHELP,
    PICTURE_SHOW_POLITICAL_EDGES,
    CIRCLE_BANG,
    MENUBAR_BUGKILL,
    PICTURE_SMALL_ARROW_UP,
    PICTURE_SMALL_ARROW_DOWN,
    PICTURE_SMALL_CIRCLE,
    PICTURE_TROWEL,
    MENUBAR_COMPUTER,
    MENUBAR_LOUPE,
    PICTURE_SMALL_TICK,
    PICTURE_SMALL_CROSS,
    MENUBAR_MINIMAP,
    PICTURE_SMALL_ARROW_LEFT,
    PICTURE_SMALL_ARROW_RIGHT,
    PICTURE_LETTER_I,
    PICTURE_GREENLAND_TEXTURE_SNOW,
    PICTURE_GREENLAND_TEXTURE_STEPPE,
    PICTURE_GREENLAND_TEXTURE_SWAMP,
    PICTURE_GREENLAND_TEXTURE_FLOWER,
    PICTURE_GREENLAND_TEXTURE_MINING1,
    PICTURE_GREENLAND_TEXTURE_MINING2,
    PICTURE_GREENLAND_TEXTURE_MINING3,
    PICTURE_GREENLAND_TEXTURE_MINING4,
    PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW1,
    PICTURE_GREENLAND_TEXTURE_MEADOW1,
    PICTURE_GREENLAND_TEXTURE_MEADOW2,
    PICTURE_GREENLAND_TEXTURE_MEADOW3,
    PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW2,
    PICTURE_GREENLAND_TEXTURE_MINING_MEADOW,
    PICTURE_GREENLAND_TEXTURE_WATER,
    PICTURE_GREENLAND_TEXTURE_LAVA,
    PICTURE_GREENLAND_TEXTURE_MEADOW_MIXED,
    PICTURE_WASTELAND_TEXTURE_SNOW,
    PICTURE_WASTELAND_TEXTURE_STEPPE,
    PICTURE_WASTELAND_TEXTURE_SWAMP,
    PICTURE_WASTELAND_TEXTURE_FLOWER,
    PICTURE_WASTELAND_TEXTURE_MINING1,
    PICTURE_WASTELAND_TEXTURE_MINING2,
    PICTURE_WASTELAND_TEXTURE_MINING3,
    PICTURE_WASTELAND_TEXTURE_MINING4,
    PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW1,
    PICTURE_WASTELAND_TEXTURE_MEADOW1,
    PICTURE_WASTELAND_TEXTURE_MEADOW2,
    PICTURE_WASTELAND_TEXTURE_MEADOW3,
    PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW2,
    PICTURE_WASTELAND_TEXTURE_MINING_MEADOW,
    PICTURE_WASTELAND_TEXTURE_WATER,
    PICTURE_WASTELAND_TEXTURE_LAVA,
    PICTURE_WINTERLAND_TEXTURE_SNOW,
    PICTURE_WINTERLAND_TEXTURE_STEPPE,
    PICTURE_WINTERLAND_TEXTURE_SWAMP,
    PICTURE_WINTERLAND_TEXTURE_FLOWER,
    PICTURE_WINTERLAND_TEXTURE_MINING1,
    PICTURE_WINTERLAND_TEXTURE_MINING2,
    PICTURE_WINTERLAND_TEXTURE_MINING3,
    PICTURE_WINTERLAND_TEXTURE_MINING4,
    PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW1,
    PICTURE_WINTERLAND_TEXTURE_MEADOW1,
    PICTURE_WINTERLAND_TEXTURE_MEADOW2,
    PICTURE_WINTERLAND_TEXTURE_MEADOW3,
    PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW2,
    PICTURE_WINTERLAND_TEXTURE_MINING_MEADOW,
    PICTURE_WINTERLAND_TEXTURE_WATER,
    PICTURE_WINTERLAND_TEXTURE_LAVA,
    PICTURE_WINTERLAND_TEXTURE_MEADOW_MIXED,
    PICTURE_TREE_CYPRESS,
    PICTURE_TREE_PINE,
    PICTURE_TREE_PALM2,
    PICTURE_TREE_PINEAPPLE,
    PICTURE_TREE_FIR,
    PICTURE_TREE_OAK,
    PICTURE_TREE_BIRCH,
    PICTURE_TREE_CHERRY,
    PICTURE_TREE_PALM1,
    PICTURE_TREE_FLAPHAT,
    PICTURE_TREE_SPIDER,
    PICTURE_TREE_WOOD_MIXED,
    PICTURE_TREE_PALM_MIXED,
    PICTURE_SQUARE_CIRCLE1,
    PICTURE_SQUARE_CIRCLE2,
    PICTURE_SQUARE_CIRCLE3,
    PICTURE_SQUARE_CIRCLE4,
    PICTURE_RESOURCE_GOLD,
    PICTURE_RESOURCE_ORE,
    PICTURE_RESOURCE_COAL,
    PICTURE_RESOURCE_GRANITE,
    // 8 bobtype 14 pictures missing here
    MENUBAR_TREE = PICTURE_RESOURCE_GRANITE + 9,
    MENUBAR_RESOURCE,
    MENUBAR_TEXTURE,
    MENUBAR_HEIGHT,
    MENUBAR_PLAYER,
    MENUBAR_LANDSCAPE,
    MENUBAR_ANIMAL,
    MENUBAR_NEWWORLD,
    PICTURE_EYE_CROSS,
    MENUBAR_COMPUTER_DOUBLE_ENTRY,
    // 3 bobtype 14 pictures missing here
    PICTURE_LANDSCAPE_GRANITE = MENUBAR_COMPUTER_DOUBLE_ENTRY + 4,
    PICTURE_LANDSCAPE_TREE_DEAD,
    PICTURE_LANDSCAPE_STONE,
    PICTURE_LANDSCAPE_CACTUS,
    PICTURE_LANDSCAPE_PEBBLE,
    PICTURE_LANDSCAPE_BUSH,
    PICTURE_LANDSCAPE_SHRUB,
    PICTURE_LANDSCAPE_BONE,
    PICTURE_LANDSCAPE_MUSHROOM,
    PICTURE_LANDSCAPE_STALAGMITE,
    PICTURE_LANDSCAPE_GRANITE_WINTER,
    PICTURE_LANDSCAPE_TREE_DEAD_WINTER,
    PICTURE_LANDSCAPE_STONE_WINTER,
    PICTURE_LANDSCAPE_PEBBLE_WINTER,
    PICTURE_LANDSCAPE_BONE_WINTER,
    PICTURE_LANDSCAPE_MUSHROOM_WINTER,
    PICTURE_ANIMAL_BEAR,
    PICTURE_ANIMAL_RABBIT,
    PICTURE_ANIMAL_FOX,
    PICTURE_ANIMAL_STAG,
    PICTURE_ANIMAL_ROE,
    PICTURE_ANIMAL_DUCK,
    PICTURE_ANIMAL_SHEEP,
    // END: /DATA/IO/EDITIO.IDX (AND /DATA/IO/EDITIO.DAT)

    // BEGIN: /DATA/EDITBOB.LST
    CURSOR_SYMBOL_SCISSORS,
    CURSOR_SYMBOL_TREE,
    CURSOR_SYMBOL_ARROW_UP,
    CURSOR_SYMBOL_ARROW_DOWN,
    CURSOR_SYMBOL_TEXTURE,
    CURSOR_SYMBOL_LANDSCAPE,
    CURSOR_SYMBOL_FLAG,
    CURSOR_SYMBOL_PICKAXE_MINUS,
    CURSOR_SYMBOL_PICKAXE_PLUS,
    CURSOR_SYMBOL_ANIMAL,
    FLAG_BLUE_DARK,
    FLAG_YELLOW,
    FLAG_RED,
    FLAG_BLUE_BRIGHT,
    FLAG_GREEN_DARK,
    FLAG_GREEN_BRIGHT,
    FLAG_ORANGE,
    PICTURE_SMALL_BEAR,
    PICTURE_SMALL_RABBIT,
    PICTURE_SMALL_FOX,
    PICTURE_SMALL_STAG,
    PICTURE_SMALL_DEER,
    PICTURE_SMALL_DUCK,
    PICTURE_SMALL_SHEEP,
    // END: /DATA/EDITBOB.LST

    // BEGIN: /GFX/TEXTURES/TEX5.LBM
    TILESET_GREENLAND_8BPP,
    TILESET_GREENLAND_32BPP,
    // END: /GFX/TEXTURES/TEX5.LBM

    // BEGIN: /GFX/TEXTURES/TEX6.LBM
    TILESET_WASTELAND_8BPP,
    TILESET_WASTELAND_32BPP,
    // END: /GFX/TEXTURES/TEX6.LBM

    // BEGIN: /GFX/TEXTURES/TEX7.LBM
    TILESET_WINTERLAND_8BPP,
    TILESET_WINTERLAND_32BPP,
    // END: /GFX/TEXTURES/TEX7.LBM

    // BEGIN: /DATA/MIS*BOBS.LST   * = 0,1,2,3,4,5
    MIS0BOBS_SHIP,
    MIS0BOBS_TENT,
    MIS1BOBS_STONE1,
    MIS1BOBS_STONE2,
    MIS1BOBS_STONE3,
    MIS1BOBS_STONE4,
    MIS1BOBS_STONE5,
    MIS1BOBS_STONE6,
    MIS1BOBS_STONE7,
    MIS1BOBS_TREE1,
    MIS1BOBS_TREE2,
    MIS1BOBS_SKELETON,
    MIS2BOBS_TENT,
    MIS2BOBS_GUARDHOUSE,
    MIS2BOBS_GUARDTOWER,
    MIS2BOBS_FORTRESS,
    MIS2BOBS_PUPPY,
    MIS3BOBS_VIKING,
    MIS4BOBS_SCROLLS,
    MIS5BOBS_SKELETON1,
    MIS5BOBS_SKELETON2,
    MIS5BOBS_CAVE,
    MIS5BOBS_VIKING,
    // END: /DATA/MIS*BOBS.LST

    // Crossed-out house for objects that prevent building, from RTTR/editor/not_removable.bmp
    PICTURE_NOT_REMOVABLE,

    // BEGIN: /DATA/MAP00.LST (ONLY IF A MAP IS ACTIVE)
    MAPPIC_FIRST,
    MAPPIC_ARROWCROSS_YELLOW = MAPPIC_FIRST,
    MAPPIC_CIRCLE_YELLOW,
    MAPPIC_ARROWCROSS_RED,
    MAPPIC_ARROWCROSS_ORANGE,
    MAPPIC_ARROWCROSS_RED_FLAG,
    MAPPIC_ARROWCROSS_RED_MINE,
    MAPPIC_ARROWCROSS_RED_HOUSE_SMALL,
    MAPPIC_ARROWCROSS_RED_HOUSE_MIDDLE,
    MAPPIC_ARROWCROSS_RED_HOUSE_BIG,
    MAPPIC_ARROWCROSS_RED_HOUSE_HARBOUR,
    MAPPIC_PAPER_RED_CROSS,
    MAPPIC_FLAG,
    MAPPIC_HOUSE_SMALL,
    MAPPIC_HOUSE_MIDDLE,
    MAPPIC_HOUSE_BIG,
    MAPPIC_MINE,
    MAPPIC_HOUSE_HARBOUR,
    // some pictures missing here
    MAPPIC_FIRST_ENV = MAPPIC_HOUSE_HARBOUR + 10,
    MAPPIC_TREE_PINE = MAPPIC_FIRST_ENV,
    MAPPIC_TREE_BIRCH = MAPPIC_TREE_PINE + 15,
    MAPPIC_TREE_OAK = MAPPIC_TREE_PINE + 30,
    MAPPIC_TREE_PALM1 = MAPPIC_TREE_PINE + 45,
    MAPPIC_TREE_PALM2 = MAPPIC_TREE_PINE + 60,
    MAPPIC_TREE_PINEAPPLE = MAPPIC_TREE_PINE + 75,
    MAPPIC_TREE_CYPRESS = MAPPIC_TREE_PINE + 83,
    MAPPIC_TREE_CHERRY = MAPPIC_TREE_PINE + 98,
    MAPPIC_TREE_FIR = MAPPIC_TREE_PINE + 113,
    MAPPIC_MUSHROOM1 = MAPPIC_TREE_FIR + 15,
    MAPPIC_MUSHROOM2,
    MAPPIC_STONE1,
    MAPPIC_STONE2,
    MAPPIC_STONE3,
    MAPPIC_TREE_TRUNK_DEAD,
    MAPPIC_TREE_DEAD,
    MAPPIC_BONE1,
    MAPPIC_BONE2,
    MAPPIC_FLOWERS,
    MAPPIC_BUSH1,
    MAPPIC_ROCK4,
    MAPPIC_CACTUS1,
    MAPPIC_CACTUS2,
    MAPPIC_SHRUB1,
    MAPPIC_SHRUB2,
    MAPPIC_GRANITE_1_1,
    MAPPIC_GRANITE_1_2,
    MAPPIC_GRANITE_1_3,
    MAPPIC_GRANITE_1_4,
    MAPPIC_GRANITE_1_5,
    MAPPIC_GRANITE_1_6,
    MAPPIC_GRANITE_2_1,
    MAPPIC_GRANITE_2_2,
    MAPPIC_GRANITE_2_3,
    MAPPIC_GRANITE_2_4,
    MAPPIC_GRANITE_2_5,
    MAPPIC_GRANITE_2_6,
    MAPPIC_UNKNOWN_PICTURE,
    MAPPIC_FIELD_1_1,
    MAPPIC_FIELD_1_2,
    MAPPIC_FIELD_1_3,
    MAPPIC_FIELD_1_4,
    MAPPIC_FIELD_1_5,
    MAPPIC_FIELD_2_1,
    MAPPIC_FIELD_2_2,
    MAPPIC_FIELD_2_3,
    MAPPIC_FIELD_2_4,
    MAPPIC_FIELD_2_5,
    MAPPIC_BUSH2,
    MAPPIC_BUSH3,
    MAPPIC_BUSH4,
    MAPPIC_SHRUB3,
    MAPPIC_SHRUB4,
    MAPPIC_BONE3,
    MAPPIC_BONE4,
    MAPPIC_MUSHROOM3,
    MAPPIC_STONE4,
    MAPPIC_STONE5,
    MAPPIC_PEBBLE1,
    MAPPIC_PEBBLE2,
    MAPPIC_PEBBLE3,
    MAPPIC_SHRUB5,
    MAPPIC_SHRUB6,
    MAPPIC_SHRUB7,
    MAPPIC_SNOWMAN,
    MAPPIC_GATE,
    MAPPIC_GATE_OPEN,
    // some pictures missing here
    MAPPIC_LAST_ENTRY = MAPPIC_FIRST + 814,
    // END: /DATA/MAP00.LST
    // number of picture slots
    MAXBOBBMP
};

// enumeration for BobtypeSHADOW (shadows for the pics)
enum
{
    MIS0BOBS_SHIP_SHADOW = 0,
    MIS0BOBS_TENT_SHADOW,
    MIS1BOBS_STONE1_SHADOW,
    MIS1BOBS_STONE2_SHADOW,
    MIS1BOBS_STONE3_SHADOW,
    MIS1BOBS_STONE4_SHADOW,
    MIS1BOBS_STONE5_SHADOW,
    MIS1BOBS_STONE6_SHADOW,
    MIS1BOBS_STONE7_SHADOW,
    MIS1BOBS_TREE1_SHADOW,
    MIS1BOBS_TREE2_SHADOW,
    MIS1BOBS_SKELETON_SHADOW,
    MIS2BOBS_TENT_SHADOW,
    MIS2BOBS_GUARDHOUSE_SHADOW,
    MIS2BOBS_GUARDTOWER_SHADOW,
    MIS2BOBS_FORTRESS_SHADOW,
    MIS2BOBS_PUPPY_SHADOW,
    MIS3BOBS_VIKING_SHADOW,
    MIS4BOBS_SCROLLS_SHADOW,
    MIS5BOBS_SKELETON1_SHADOW,
    MIS5BOBS_SKELETON2_SHADOW,
    MIS5BOBS_CAVE_SHADOW,
    MIS5BOBS_VIKING_SHADOW,

    // BEGIN: /DATA/MAP0x.LST (ONLY IF A MAP IS ACTIVE)
    MAPPIC_FIRST_SHADOW,
    MAPPIC_FIRST_ENV_SHADOW = MAPPIC_FIRST_SHADOW,
    MAPPIC_MUSHROOM1_SHADOW = 151,
    MAPPIC_MUSHROOM2_SHADOW,
    MAPPIC_STONE1_SHADOW,
    MAPPIC_STONE2_SHADOW,
    MAPPIC_STONE3_SHADOW,
    MAPPIC_TREE_TRUNK_DEAD_SHADOW,
    MAPPIC_TREE_DEAD_SHADOW,
    MAPPIC_BONE1_SHADOW,
    MAPPIC_BONE2_SHADOW,
    MAPPIC_FLOWERS_SHADOW,
    MAPPIC_BUSH1_SHADOW,
    MAPPIC_ROCK4_SHADOW,
    MAPPIC_CACTUS1_SHADOW,
    MAPPIC_CACTUS2_SHADOW,
    MAPPIC_SHRUB1_SHADOW,
    MAPPIC_SHRUB2_SHADOW,
    MAPPIC_GRANITE_1_1_SHADOW,
    MAPPIC_GRANITE_1_2_SHADOW,
    MAPPIC_GRANITE_1_3_SHADOW,
    MAPPIC_GRANITE_1_4_SHADOW,
    MAPPIC_GRANITE_1_5_SHADOW,
    MAPPIC_GRANITE_1_6_SHADOW,
    MAPPIC_GRANITE_2_1_SHADOW,
    MAPPIC_GRANITE_2_2_SHADOW,
    MAPPIC_GRANITE_2_3_SHADOW,
    MAPPIC_GRANITE_2_4_SHADOW,
    MAPPIC_GRANITE_2_5_SHADOW,
    MAPPIC_GRANITE_2_6_SHADOW,
    MAPPIC_UNKNOWN_PICTURE_SHADOW,
    MAPPIC_FIELD_1_1_SHADOW,
    MAPPIC_FIELD_1_2_SHADOW,
    MAPPIC_FIELD_1_3_SHADOW,
    MAPPIC_FIELD_1_4_SHADOW,
    MAPPIC_FIELD_1_5_SHADOW,
    MAPPIC_FIELD_2_1_SHADOW,
    MAPPIC_FIELD_2_2_SHADOW,
    MAPPIC_FIELD_2_3_SHADOW,
    MAPPIC_FIELD_2_4_SHADOW,
    MAPPIC_FIELD_2_5_SHADOW,
    MAPPIC_BUSH2_SHADOW,
    MAPPIC_BUSH3_SHADOW,
    MAPPIC_BUSH4_SHADOW,
    MAPPIC_SHRUB3_SHADOW,
    MAPPIC_SHRUB4_SHADOW,
    // BONE3, BONE4 and STONE4 have no shadow entries in MAP0x.LST
    MAPPIC_END_DENSE_SHADOWS,
    MAPPIC_MUSHROOM3_SHADOW = MAPPIC_END_DENSE_SHADOWS,
    MAPPIC_STONE5_SHADOW,
    MAPPIC_PEBBLE1_SHADOW,
    MAPPIC_PEBBLE2_SHADOW,
    MAPPIC_PEBBLE3_SHADOW,
    MAPPIC_SHRUB5_SHADOW,
    MAPPIC_SHRUB6_SHADOW,
    MAPPIC_SHRUB7_SHADOW,
    MAPPIC_SNOWMAN_SHADOW,
    MAPPIC_GATE_SHADOW,
    MAPPIC_GATE_OPEN_SHADOW,
    // END: /DATA/MAP00.LST
    // extra shadows in MAP01/MAP02.LST
    MAPPIC_END_EXTRA_SHADOWS = MAPPIC_GATE_SHADOW + 182,
    // number of shadow slots
    MAXBOBSHADOW
};

/// Returns the picture of a landscape object, which is drawn in the map,
/// or -1 if the map format contains no picture for it
constexpr int getLandscapeObjectPicture(LandscapeObject object)
{
    switch(object)
    {
        case LandscapeObject::Mushroom1: return MAPPIC_MUSHROOM1;
        case LandscapeObject::Mushroom2: return MAPPIC_MUSHROOM2;
        case LandscapeObject::Mushroom3: return MAPPIC_MUSHROOM3;
        case LandscapeObject::Stone1: return MAPPIC_STONE1;
        case LandscapeObject::Stone2: return MAPPIC_STONE2;
        case LandscapeObject::Stone3: return MAPPIC_STONE3;
        case LandscapeObject::Stone4: return MAPPIC_STONE4;
        case LandscapeObject::Stone5: return MAPPIC_STONE5;
        case LandscapeObject::DeadTreeTrunk: return MAPPIC_TREE_TRUNK_DEAD;
        case LandscapeObject::DeadTree: return MAPPIC_TREE_DEAD;
        case LandscapeObject::Bone1: return MAPPIC_BONE1;
        case LandscapeObject::Bone2: return MAPPIC_BONE2;
        case LandscapeObject::Flowers: return MAPPIC_FLOWERS;
        case LandscapeObject::Bush1: return MAPPIC_BUSH1;
        case LandscapeObject::Bush2: return MAPPIC_BUSH2;
        case LandscapeObject::Bush3: return MAPPIC_BUSH3;
        case LandscapeObject::Bush4: return MAPPIC_BUSH4;
        case LandscapeObject::BigRock: return MAPPIC_ROCK4;
        case LandscapeObject::Cactus1: return MAPPIC_CACTUS1;
        case LandscapeObject::Cactus2: return MAPPIC_CACTUS2;
        case LandscapeObject::Shrub1: return MAPPIC_SHRUB1;
        case LandscapeObject::Shrub2: return MAPPIC_SHRUB2;
        case LandscapeObject::Shrub3: return MAPPIC_SHRUB3;
        case LandscapeObject::Shrub4: return MAPPIC_SHRUB4;
        case LandscapeObject::Pebble1: return MAPPIC_PEBBLE1;
        case LandscapeObject::Pebble2: return MAPPIC_PEBBLE2;
        case LandscapeObject::Pebble3: return MAPPIC_PEBBLE3;
        case LandscapeObject::BigGrass: return MAPPIC_SHRUB5;
        case LandscapeObject::BlueFlowers: return MAPPIC_SHRUB6;
        case LandscapeObject::SmallGrass: return MAPPIC_SHRUB7;
        case LandscapeObject::Snowman: return MAPPIC_SNOWMAN;
        case LandscapeObject::StrandedShip: return MIS0BOBS_SHIP;
        case LandscapeObject::Gate: return MAPPIC_GATE;
        case LandscapeObject::OpenGate: return MAPPIC_GATE_OPEN;
        case LandscapeObject::Stalagmite1: return MIS1BOBS_STONE1;
        case LandscapeObject::Stalagmite2: return MIS1BOBS_STONE2;
        case LandscapeObject::Stalagmite3: return MIS1BOBS_STONE3;
        case LandscapeObject::Stalagmite4: return MIS1BOBS_STONE4;
        case LandscapeObject::Stalagmite5: return MIS1BOBS_STONE5;
        case LandscapeObject::Stalagmite6: return MIS1BOBS_STONE6;
        case LandscapeObject::Stalagmite7: return MIS1BOBS_STONE7;
        case LandscapeObject::BigDeadTree1: return MIS1BOBS_TREE1;
        case LandscapeObject::BigDeadTree2: return MIS1BOBS_TREE2;
        case LandscapeObject::RibCage: return MIS1BOBS_SKELETON;
        case LandscapeObject::Tent: return MIS2BOBS_TENT;
        case LandscapeObject::GuardhouseRuin: return MIS2BOBS_GUARDHOUSE;
        case LandscapeObject::GuardTowerRuin: return MIS2BOBS_GUARDTOWER;
        case LandscapeObject::CastleRuin: return MIS2BOBS_FORTRESS;
        case LandscapeObject::Doll: return MIS2BOBS_PUPPY;
        case LandscapeObject::VikingWithBoat: return MIS3BOBS_VIKING;
        case LandscapeObject::Scrolls: return MIS4BOBS_SCROLLS;
        case LandscapeObject::WhaleSkeleton1: return MIS5BOBS_SKELETON1;
        case LandscapeObject::WhaleSkeleton2: return MIS5BOBS_SKELETON2;
        case LandscapeObject::Cave: return MIS5BOBS_CAVE;
        default: return -1;
    }
}

// enumeration for BobtypePAL (palettes for the pics)
enum
{
    PAL_RESOURCE = 0,
    PAL_IO,
    PAL_MAPxx,
    PAL_xBBM,
    // palette supplied by EDITBOB.LST (used for the editor bob images)
    PAL_EDITBOB,
    // number of palette slots
    MAXBOBPAL
};

// Button-Colors (after all used by CButton and other Objects using CButton)
enum
{
    BUTTON_GREY = BUTTON_GREY_BRIGHT,
    BUTTON_RED1 = BUTTON_RED1_BRIGHT,
    BUTTON_GREEN1 = BUTTON_GREEN1_BRIGHT,
    BUTTON_GREEN2 = BUTTON_GREEN2_BRIGHT,
    BUTTON_RED2 = BUTTON_RED2_BRIGHT,
    BUTTON_STONE = BUTTON_STONE_BRIGHT
};

// some necessary data for CWindow
// background color
enum
{
    WINDOW_NOTHING = -1,
    WINDOW_GREEN1 = WINDOW_BACKGROUND,
    WINDOW_GREEN2 = BUTTON_GREEN1_DARK,
    WINDOW_GREEN3 = BUTTON_GREEN1_BRIGHT,
    WINDOW_GREEN4 = BUTTON_GREEN1_BACKGROUND,
    WINDOW_GREEN5 = BUTTON_GREEN2_DARK,
    WINDOW_GREEN6 = BUTTON_GREEN2_BRIGHT,
    WINDOW_GREEN7 = BUTTON_GREEN2_BACKGROUND,
    WINDOW_GREY1 = BUTTON_GREY_DARK,
    WINDOW_GREY2 = BUTTON_GREY_BRIGHT,
    WINDOW_GREY3 = BUTTON_GREY_BACKGROUND,
    WINDOW_RED1 = BUTTON_RED1_DARK,
    WINDOW_RED2 = BUTTON_RED1_BRIGHT,
    WINDOW_RED3 = BUTTON_RED1_BACKGROUND,
    WINDOW_RED4 = BUTTON_RED2_DARK,
    WINDOW_RED5 = BUTTON_RED2_BRIGHT,
    WINDOW_RED6 = BUTTON_RED2_BACKGROUND,
    WINDOW_STONE1 = BUTTON_STONE_DARK,
    WINDOW_STONE2 = BUTTON_STONE_BRIGHT,
    WINDOW_STONE3 = BUTTON_STONE_BACKGROUND
};
// flags
enum
{
    WINDOW_MOVE = 1,
    WINDOW_CLOSE = 2,
    WINDOW_MINIMIZE = 4,
    WINDOW_RESIZE = 8
};

// modes for editor (what will happen if user clicks somewhere on the map in editor mode)
enum
{
    EDITOR_MODE_CUT = 0,
    EDITOR_MODE_TREE,
    EDITOR_MODE_HEIGHT_RAISE,
    EDITOR_MODE_HEIGHT_REDUCE,
    EDITOR_MODE_HEIGHT_PLANE,
    EDITOR_MODE_HEIGHT_MAKE_BIG_HOUSE,
    EDITOR_MODE_TEXTURE,
    EDITOR_MODE_TEXTURE_MAKE_HARBOUR,
    EDITOR_MODE_LANDSCAPE,
    EDITOR_MODE_FLAG,
    EDITOR_MODE_FLAG_DELETE,
    EDITOR_MODE_RESOURCE_RAISE,
    EDITOR_MODE_RESOURCE_REDUCE,
    EDITOR_MODE_ANIMAL
};

// maximum range for the cursor in editor mode (user can increase or decrease by pressing '+' or '-') --> Must be >= 0.
constexpr auto MAX_CHANGE_SECTION = 10;

// maximum players for a map
constexpr auto MAXPLAYERS = 16;
// minimum and maximum map size: smaller maps can crash the editor, the game rejects bigger ones
constexpr auto MINMAPWIDTH = 32;
constexpr auto MINMAPHEIGHT = 32;
constexpr auto MAXMAPWIDTH = 2048;
constexpr auto MAXMAPHEIGHT = 2048;

enum TriangleTerrainType
{
    TRIANGLE_TEXTURE_STEPPE_MEADOW1 = 0x00,
    TRIANGLE_TEXTURE_MINING1 = 0x01,
    TRIANGLE_TEXTURE_SNOW = 0x02,
    TRIANGLE_TEXTURE_SWAMP = 0x03,
    TRIANGLE_TEXTURE_STEPPE = 0x04,
    TRIANGLE_TEXTURE_WATER = 0x05,
    TRIANGLE_TEXTURE_WATER_ = 0x06,
    TRIANGLE_TEXTURE_STEPPE_ = 0x07,
    TRIANGLE_TEXTURE_MEADOW1 = 0x08,
    TRIANGLE_TEXTURE_MEADOW2 = 0x09,
    TRIANGLE_TEXTURE_MEADOW3 = 0x0A,
    TRIANGLE_TEXTURE_MINING2 = 0x0B,
    TRIANGLE_TEXTURE_MINING3 = 0x0C,
    TRIANGLE_TEXTURE_MINING4 = 0x0D,
    TRIANGLE_TEXTURE_STEPPE_MEADOW2 = 0x0E,
    TRIANGLE_TEXTURE_FLOWER = 0x0F,
    TRIANGLE_TEXTURE_LAVA = 0x10,
    TRIANGLE_TEXTURE_COLOR = 0x11,
    TRIANGLE_TEXTURE_MINING_MEADOW = 0x12,
    TRIANGLE_TEXTURE_WATER__ = 0x13,
    TRIANGLE_TEXTURE_STEPPE__ = 0x80,
    TRIANGLE_TEXTURE_STEPPE___ = 0x84,
    TRIANGLE_TEXTURE_MEADOW_MIXED =
      0xBF, // this will not be written to map-files, it is only a indicator for mixed meadow in editor mode
    TRIANGLE_TEXTURE_COUNT,
};
