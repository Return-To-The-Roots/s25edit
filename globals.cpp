// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "globals.h"
#include "defines.h"

// array for all pictures
boost::container::static_vector<bobBMP, MAXBOBBMP> global::bmpArray;
// array for all shadows
boost::container::static_vector<bobSHADOW, MAXBOBSHADOW> global::shadowArray;
// array for all palettes (fixed slots, see the PAL_* enumerators)
std::array<bobPAL, MAXBOBPAL> global::palArray;
// the game object
CGame* global::s2;

boost::filesystem::path global::gameDataFilePath(".");
boost::filesystem::path global::userMapsPath;
WorldDescription global::worldDesc;

unsigned char triangleHeight = TRIANGLE_HEIGHT_DEFAULT;
unsigned char triangleWidth = TRIANGLE_WIDTH_DEFAULT;
unsigned char triangleIncrease = TRIANGLE_INCREASE_DEFAULT;

// three-dimensional array for the GOUx.DAT-Files (3 files * 256 * 256 values)
Uint8 gouData[3][256][256];
