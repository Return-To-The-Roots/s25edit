// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2024 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CFile.h"
#include "../CMap.h"
#include "../CSurface.h"
#include "../globals.h"
#include "libendian/libendian.h"
#include "s25util/file_handle.h"
#include "s25util/utf8.h"
#include <boost/endian/conversion.hpp>
#include <boost/nowide/cstdio.hpp>
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>

//-V:fseek:303
//-V:ftell:303

std::size_t CFile::bmpWriteIdx = 0;
std::size_t CFile::shadowWriteIdx = 0;
std::size_t CFile::palWriteIdx = 0;
std::size_t CFile::palActualIdx = 0;
bool CFile::initialized = false;
bool CFile::loadPAL = false;

#define STRINGIZE(x) STRINGIZE2(x)
#define STRINGIZE2(x) #x
#define LINE_STRING STRINGIZE(__LINE__)
#define CHECK_READ(readCmd) \
    if(!(readCmd))          \
    throw std::runtime_error("Read failed at line " LINE_STRING)

namespace {
/// Unicode characters of the CP437 bytes 0x80 to 0xFF
constexpr std::array<char32_t, 0x80> cp437ToUnicode = {
  0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, // 0x80
  0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5, // 0x88
  0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, // 0x90
  0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192, // 0x98
  0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, // 0xA0
  0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB, // 0xA8
  0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, // 0xB0
  0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510, // 0xB8
  0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, // 0xC0
  0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, // 0xC8
  0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, // 0xD0
  0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580, // 0xD8
  0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, // 0xE0
  0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229, // 0xE8
  0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, // 0xF0
  0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0, // 0xF8
};

/// Convert CP437 map text to UTF-8
std::string mapTextToUtf8(const std::string& text)
{
    std::u32string result;
    for(const char c : text)
    {
        const auto mapChar = static_cast<unsigned char>(c);
        result += (mapChar < 0x80) ? static_cast<char32_t>(mapChar) : cp437ToUnicode[mapChar - 0x80];
    }
    return s25util::utf32to8(result);
}

/// Convert UTF-8 to CP437 map text, replacing characters missing in CP437 with '?'
std::string utf8ToMapText(const std::string& text)
{
    std::string result;
    for(const char32_t c : s25util::utf8to32(text))
    {
        const auto it = std::find(cp437ToUnicode.begin(), cp437ToUnicode.end(), c);
        if(c < 0x80)
            result += static_cast<char>(c);
        else if(it != cp437ToUnicode.end())
            result += static_cast<char>(0x80 + (it - cp437ToUnicode.begin()));
        else
            result += '?';
    }
    return result;
}
} // namespace

void CFile::init()
{
    bmpWriteIdx = 0;
    shadowWriteIdx = 0;
    palWriteIdx = 0;
    palActualIdx = 0;
    loadPAL = false;
    initialized = true;

    // pre-grow the arrays for the pictures and shadows loaded at startup,
    // the slots for the map pictures (added by CMap::loadMapPics) do not exist yet
    global::bmpArray.resize(MAPPIC_FIRST);
    global::shadowArray.resize(MAPPIC_FIRST_SHADOW);
}

void* CFile::open_file(const boost::filesystem::path& filepath, char filetype, bool only_loadPAL)
{
    void* return_value = nullptr;

    if(filepath.empty() || !initialized)
        return nullptr;
    s25util::file_handle fh(boost::nowide::fopen(filepath.string().c_str(), "rb"));
    if(!fh)
        return nullptr;

    if(only_loadPAL)
        loadPAL = true;

    try
    {
        switch(filetype)
        {
            case LST:
                if(read_lst(*fh))
                    return_value = (void*)-1;

                break;

            case BOB:
                if(read_bob(*fh))
                    return_value = (void*)-1;

                break;

            case IDX:
                if(open_idx(filepath))
                    return_value = (void*)-1;

                break;

            case BBM:
                if(read_bbm(*fh))
                    return_value = (void*)-1;

                break;

            case LBM:
                if(read_lbm(*fh, filepath))
                    return_value = (void*)-1;

                break;

            case GOU:
                if(read_gou(*fh))
                    return_value = (void*)-1;

                break;

            case WLD: return_value = read_wld(*fh); break;

            case SWD: return_value = read_swd(*fh); break;

            default: // no valid data type
                break;
        }
    } catch(const std::exception& e)
    {
        std::cerr << "Error while reading " << filepath << ": " << e.what() << std::endl;
    }

    loadPAL = false;

    return return_value;
}

void CFile::setBmpWriteIdx(std::size_t idx)
{
    if(idx > global::bmpArray.size())
        throw std::out_of_range("No more free bmps");
    bmpWriteIdx = idx;
}

void CFile::setShadowWriteIdx(std::size_t idx)
{
    if(idx > global::shadowArray.size())
        throw std::out_of_range("No more free shadow bmps");
    shadowWriteIdx = idx;
}

void CFile::setPalActualIdx(std::size_t idx)
{
    if(idx >= global::palArray.size())
        throw std::out_of_range("Invalid palette idx");
    palActualIdx = idx;
}

void CFile::setPalWriteIdx(std::size_t idx)
{
    if(idx > global::palArray.size())
        throw std::out_of_range("Invalid palette idx for writing");
    palWriteIdx = idx;
}

void CFile::setPalToNextEmpty()
{
    if(palWriteIdx >= global::palArray.size())
        throw std::out_of_range("No palette left");
    setPalActualIdx(palWriteIdx);
}

bool CFile::read_lst(FILE* fp)
{
    // type of entry (used or unused entry)
    Uint16 entrytype;
    // bobtype of the entry
    Uint16 bobtype;

    // skip: id (2x 1 Bytes) + count (1x 4 Bytes) = 6 Bytes
    fseek(fp, 6, SEEK_SET);

    // main loop for reading entries
    while(!feof(fp))
    {
        // entry type (2 Bytes) - unused (=0x0000) or used (=0x0001) -
        if(!libendian::le_read_us(&entrytype, fp))
        {
            if(feof(fp))
                break;
            CHECK_READ(false);
        }

        // if entry is unused, go back to 'while' --- and by the way: after the last entry there are always zeros in the
        // file, so the following case will happen till we have reached the end of the file and the 'while' will break -
        // PERFECT!
        if(entrytype == 0x0000)
            continue;

        // bobtype (2 Bytes)
        CHECK_READ(libendian::le_read_us(&bobtype, fp));

        switch(bobtype)
        {
            case BOBTYPE01:
                if(!read_bob01(fp))
                    return false;
                break;

            case BOBTYPE02:
                if(!read_bob02(fp))
                    return false;
                break;

            case BOBTYPE03:
                if(!skip_bob03(fp))
                    return false;
                break;

            case BOBTYPE04:
                if(!read_bob04(fp, PLAYER_BLUE))
                    return false;
                break;

            case BOBTYPE05:
                if(!read_bob05(fp))
                    return false;
                break;

            case BOBTYPE07:
                if(!read_bob07(fp))
                    return false;
                break;

            case BOBTYPE14:
                if(!read_bob14(fp))
                    return false;
                break;

            default: // Something is wrong? Maybe the last entry was really the LAST, so we should not return false
                break;
        }
    }

    return true;
}

bool CFile::read_bob(FILE*)
{
    return false;
}

bool CFile::open_idx(const boost::filesystem::path& filepath)
{
    // starting adress of data in the corresponding '******.DAT'-File
    Uint32 offset;
    // bobtype of the entry
    Uint16 bobtype;
    // bobtype is repeated in the corresponding '******.DAT'-File, so we have to check this is correct
    Uint16 bobtype_check;

    // '******.IDX'-File
    const s25util::file_handle fh_idx(boost::nowide::fopen(filepath.string().c_str(), "rb"));
    // corresponding '******.DAT'-File
    auto filename_dat = filepath;
    filename_dat.replace_extension(".DAT");
    const s25util::file_handle fh_dat(boost::nowide::fopen(filename_dat.string().c_str(), "rb"));
    if(!fh_idx || !fh_dat)
        return false;

    // we are finished opening the files now we can handle the content

    // skip: unknown data (1x 4 Bytes) at the beginning of the file
    fseek(*fh_idx, 4, SEEK_SET);

    // main loop for reading entries
    while(!feof(*fh_idx) && !feof(*fh_dat))
    {
        // skip: name (1x 16 Bytes)
        fseek(*fh_idx, 16, SEEK_CUR);
        // offset (4 Bytes)
        if(!libendian::le_read_ui(&offset, *fh_idx))
        {
            if(feof(*fh_idx))
                break;
            CHECK_READ(false);
        }
        // skip unknown data (6x 1 Byte)
        fseek(*fh_idx, 6, SEEK_CUR);
        // bobtype (2 Bytes)
        CHECK_READ(libendian::le_read_us(&bobtype, *fh_idx));
        // set fp_dat to the position in 'offset'
        fseek(*fh_dat, offset, SEEK_SET);
        // read bobtype again, now from 'DAT'-File
        CHECK_READ(libendian::le_read_us(&bobtype_check, *fh_dat));
        // check if data in 'DAT'-File is the data that it should be (bobtypes are equal)
        if(bobtype != bobtype_check)
            return false;

        switch(bobtype)
        {
            case BOBTYPE01:
                if(!read_bob01(*fh_dat))
                    return false;
                break;

            case BOBTYPE02:
                if(!read_bob02(*fh_dat))
                    return false;
                break;

            case BOBTYPE03:
                if(!skip_bob03(*fh_dat))
                    return false;
                break;

            case BOBTYPE04:
                if(!read_bob04(*fh_dat))
                    return false;
                break;

            case BOBTYPE05:
                if(!read_bob05(*fh_dat))
                    return false;
                break;

            case BOBTYPE07:
                if(!read_bob07(*fh_dat))
                    return false;
                break;

            case BOBTYPE14:
                if(!read_bob14(*fh_dat))
                    return false;
                break;

            default: // Something is wrong? Maybe the last entry was really the LAST, so we should not return false
                break;
        }
    }

    return true;
}

static bobPAL readPaletteData(FILE* fp)
{
    bobPAL pal;
    for(auto& color : pal)
    {
        CHECK_READ(libendian::read(&(color.r), 1, fp));
        CHECK_READ(libendian::read(&(color.g), 1, fp));
        CHECK_READ(libendian::read(&(color.b), 1, fp));
        color.a = 255;
    }
    return pal;
}

bool CFile::read_bbm(FILE* fp)
{
    // skip header (48 Bytes)
    fseek(fp, 48, SEEK_CUR);
    global::palArray.at(palWriteIdx++) = readPaletteData(fp);
    return true;
}

bool CFile::read_lbm(FILE* fp, const boost::filesystem::path& filepath)
{
    // IMPORTANT NOTE: LBM (also ILBM) is the Interchange File Format (IFF) and the 4-byte-blocks are originally
    // organized as Big Endian, so a convertion is needed

    // identifier for the kind of data follows (FORM, BMHD, CMAP, BODY)
    std::array<char, 5> chunk_identifier;

    // length of data block
    Uint32 length;
    // color depth of the picture
    Uint16 color_depth;
    // is the picture rle-compressed?
    Uint8 compression_flag;
    // compression type
    Sint8 ctype;
    // color value for read pixel
    Uint8 color_value;
    // the picture read into this entry of the global picture array
    auto& bmp = global::bmpArray.at(bmpWriteIdx);

    // skip File-Identifier "FORM" (1x 4 Bytes) + unknown data (4x 1 Byte) + Header-Identifier "PBM " (1x 4 Bytes) = 12
    // Bytes
    fseek(fp, 12, SEEK_CUR);

    /* READ FIRST CHUNK "BMHD" */

    // chunk-identifier (4 Bytes)
    CHECK_READ(libendian::read(chunk_identifier.data(), 4, fp));
    chunk_identifier[4] = '\0';
    // should be "BMHD" at this time
    if(strcmp(chunk_identifier.data(), "BMHD") != 0)
        return false;
    // length of data block
    CHECK_READ(libendian::be_read_ui(&length, fp));
    // width of picture (2 Bytes)
    CHECK_READ(libendian::be_read_us(&(bmp.w), fp));
    // heigth of picture (2 Bytes)
    CHECK_READ(libendian::be_read_us(&(bmp.h), fp));
    // skip unknown data (4x 1 Bytes)
    fseek(fp, 4, SEEK_CUR);
    // color depth of the picture (1x 2 Bytes)
    CHECK_READ(libendian::be_read_us(&color_depth, fp));
    // compression_flag (1x 1 Bytes)
    CHECK_READ(libendian::read(&compression_flag, 1, fp));
    fseek(fp, 9, SEEK_CUR);
    // skip unknown data (length - 20 x 1 Byte)
    // fseek(fp, length-20, SEEK_CUR);

    /* READ SECOND CHUNK "CMAP" */

    // chunk-identifier (4 Bytes)
    // search for the "CMAP" and skip other chunk-types
    while(!feof(fp))
    {
        CHECK_READ(libendian::read(chunk_identifier.data(), 4, fp));

        if(strcmp(chunk_identifier.data(), "CMAP") == 0)
            break;
        else
        {
            Uint32 chunkLen;
            CHECK_READ(libendian::be_read_ui(&chunkLen, fp));
            if(chunkLen & 1)
                chunkLen++;
            fseek(fp, chunkLen, SEEK_CUR);
        }
    }
    if(feof(fp))
        return false;
    // length of data block
    CHECK_READ(libendian::be_read_ui(&length, fp));
    // must be 768 (RGB = 3 Byte x 256 Colors)
    if(length != 3u * 256u)
        return false;
    const bobPAL colors = readPaletteData(fp);

    /* READ THIRD CHUNK "BODY" */

    // chunk-identifier (4 Bytes)
    // search for the "BODY" and skip other chunk-types
    while(!feof(fp))
    {
        CHECK_READ(libendian::read(chunk_identifier.data(), 4, fp));

        if(strcmp(chunk_identifier.data(), "BODY") == 0)
            break;
        else
        {
            Uint32 chunkLen;
            CHECK_READ(libendian::be_read_ui(&chunkLen, fp));
            if(chunkLen & 1)
                chunkLen++;
            fseek(fp, chunkLen, SEEK_CUR);
        }
    }
    if(feof(fp))
        return false;
    // length of data block
    CHECK_READ(libendian::be_read_ui(&length, fp));

    // now we are ready to read the picture lines and fill the surface, so lets create one
    if(!(bmp.surface = makePalSurface(bmp.w, bmp.h, colors)))
    {
        std::cerr << "Failed to create surface: " << SDL_GetError() << std::endl;
        return false;
    }

    if(compression_flag == 0)
    {
        // picture uncompressed
        // main loop for reading picture lines
        for(Position pos{0, 0}; pos.y < bmp.h; pos.y++)
        {
            // loop for reading pixels of the actual picture line
            for(pos.x = 0; pos.x < bmp.w; pos.x++)
            {
                // read color value (1 Byte)
                CHECK_READ(libendian::read(&color_value, 1, fp));
                // draw
                CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
            }
        }

    } else if(compression_flag == 1)
    {
        // picture compressed

        // main loop for reading picture lines
        for(Position pos{0, 0}; pos.y < bmp.h; pos.y++)
        {
            // loop for reading pixels of the actual picture line
            //(cause of a kind of RLE-Compression we cannot read the pixels sequentially)
            //'x' will be incremented WITHIN the loop
            for(pos.x = 0; pos.x < bmp.w;)
            {
                // read compression type
                CHECK_READ(libendian::read(&ctype, 1, fp));

                if(ctype >= 0)
                {
                    // following 'ctype + 1' pixels are uncompressed
                    for(int k = 0; k < ctype + 1; k++, pos.x++)
                    {
                        // read color value (1 Byte)
                        CHECK_READ(libendian::read(&color_value, 1, fp));
                        // draw
                        CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
                    }
                } else if(ctype >= -127)
                {
                    // draw the following byte '-ctype + 1' times to the surface
                    CHECK_READ(libendian::read(&color_value, 1, fp));

                    for(int k = 0; k < -ctype + 1; k++, pos.x++)
                        CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
                } else // if (ctype == -128)
                {
                    // ignore
                }
            }
        }
    } else
        return false;

    bmpWriteIdx++; // Claim slot after successfull load

    // if this is a texture file, we need a secondary 32-bit surface for SGE and we set a color key at both surfaces
    if(filepath.filename() == "TEX5.LBM" || filepath.filename() == "TEX6.LBM" || filepath.filename() == "TEX7.LBM"
       || filepath.filename() == "TEXTUR_0.LBM" || filepath.filename() == "TEXTUR_3.LBM")
    {
        SDL_SetColorKey(bmp.surface.get(), SDL_TRUE, SDL_MapRGB(bmp.surface->format, 0, 0, 0));

        // the secondary 32-bit surface goes into the NEXT slot of the picture array
        auto& bmp32 = global::bmpArray.at(bmpWriteIdx++);
        if((bmp32.surface = makeRGBSurface(bmp.w, bmp.h)))
        {
            SDL_SetColorKey(bmp32.surface.get(), SDL_TRUE, SDL_MapRGB(bmp32.surface->format, 0, 0, 0));
            CSurface::Draw(*bmp32.surface, bmp.surface);
        } else
            --bmpWriteIdx;
    }

    // we are finished, the surface is filled
    return true;
}

bool CFile::read_gou(FILE* fp)
{
    static int internalArrayCtr = 0; // maximum is two cause there are only 3 GOUx.DAT-Files

    if(internalArrayCtr > 2)
        return false;

    CHECK_READ(libendian::read(gouData[internalArrayCtr][0], sizeof(gouData[internalArrayCtr]), fp));
    internalArrayCtr++;

    return true;
}

bobMAP* CFile::read_wld(FILE* fp)
{
    auto myMap = std::make_unique<bobMAP>();
    std::array<char, 10> map_version;
    // Names that fill the whole field have no terminating NUL in the file, so keep space for one
    std::array<char, bobMAP::MAX_NAME_LENGTH + 1> tmpNameAuthor;

    CHECK_READ(libendian::read(map_version, fp));
    CHECK_READ(std::string(map_version.begin(), map_version.end()) == "WORLD_V1.0");
    tmpNameAuthor.fill('\0');
    CHECK_READ(libendian::read(tmpNameAuthor.data(), bobMAP::MAX_NAME_LENGTH, fp));
    myMap->setName(mapTextToUtf8(tmpNameAuthor.data()));
    CHECK_READ(libendian::le_read_us(&myMap->width_old, fp));
    CHECK_READ(libendian::le_read_us(&myMap->height_old, fp));
    uint8_t mapType;
    CHECK_READ(libendian::read(&mapType, 1, fp));
    CHECK_READ(mapType <= MAP_WINTERLAND);
    myMap->type = MapType(mapType);
    CHECK_READ(libendian::read(&myMap->player, 1, fp));
    tmpNameAuthor.fill('\0');
    CHECK_READ(libendian::read(tmpNameAuthor.data(), bobMAP::MAX_NAME_LENGTH, fp));
    myMap->setAuthor(mapTextToUtf8(tmpNameAuthor.data()));
    for(unsigned short& i : myMap->HQx)
        CHECK_READ(libendian::le_read_us(&i, fp));
    for(unsigned short& i : myMap->HQy)
        CHECK_READ(libendian::le_read_us(&i, fp));

    // go to big map header and read it
    fseek(fp, 92, SEEK_SET);
    for(auto& i : myMap->header)
    {
        CHECK_READ(libendian::read(&i.type, 1, fp));
        CHECK_READ(libendian::le_read_us(&i.x, fp));
        CHECK_READ(libendian::le_read_us(&i.y, fp));
        CHECK_READ(libendian::le_read_ui(&i.area, fp));
    }

    // go to real map height and width
    fseek(fp, 2348, SEEK_SET);
    CHECK_READ(libendian::le_read_us(&myMap->width, fp));
    CHECK_READ(libendian::le_read_us(&myMap->height, fp));
    CHECK_READ(myMap->width >= MINMAPWIDTH && myMap->width <= MAXMAPWIDTH);
    CHECK_READ(myMap->height >= MINMAPHEIGHT && myMap->height <= MAXMAPHEIGHT);
    // Every other row is shifted by half a triangle, so only a map with an even height repeats without a seam
    CHECK_READ(myMap->height % 2 == 0);

    myMap->vertex.resize(myMap->width * myMap->height);

    // go to altitude information (we skip the 16 bytes long map data header that each block has)
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
        {
            Uint8 heightFactor;
            CHECK_READ(libendian::read(&heightFactor, 1, fp));
            myMap->getVertex(i, j).h = heightFactor; //-V807
        }
    }
    myMap->initVertexCoords();

    // go to texture information for RightSideUp-Triangles
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).rsuTexture, 1, fp));
    }

    // go to texture information for UpSideDown-Triangles
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).usdTexture, 1, fp));
    }

    // go to road data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).road, 1, fp));
    }

    // go to object type data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).objectType, 1, fp));
    }

    // go to object info data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).objectInfo, 1, fp));
    }

    // go to animal data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).animal, 1, fp));
    }

    // go to unknown1 data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).unknown1, 1, fp));
    }

    // go to build data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).build, 1, fp));
    }

    // go to unknown2 data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).unknown2, 1, fp));
    }

    // go to unknown3 data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).unknown3, 1, fp));
    }

    // go to resource data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).resource, 1, fp));
    }

    // go to shading data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).shading, 1, fp));
    }

    // go to unknown5 data
    fseek(fp, 16, SEEK_CUR);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            CHECK_READ(libendian::read(&myMap->getVertex(i, j).unknown5, 1, fp));
    }

    return myMap.release();
}

bobMAP* CFile::read_swd(FILE* fp)
{
    return read_wld(fp);
}

bool CFile::save_file(const boost::filesystem::path& filepath, char filetype, void* data)
{
    if(filepath.empty() || !data)
        return false;

    s25util::file_handle fh(boost::nowide::fopen(filepath.string().c_str(), "wb"));
    if(!fh)
        return false;

    switch(filetype)
    {
        case LST: return save_lst(*fh, data);
        case BOB: return save_bob(*fh, data);
        case IDX: return save_idx(*fh, data);
        case BBM: return save_bbm(*fh, data);
        case LBM: return save_lbm(*fh, data);
        case WLD: return save_wld(*fh, data);
        case SWD: return save_swd(*fh, data);
        default: // no valid data type
            return false;
    }
}

bool CFile::save_lst(FILE*, void*)
{
    return false;
}

bool CFile::save_bob(FILE*, void*)
{
    return false;
}

bool CFile::save_idx(FILE*, void*)
{
    return false;
}

bool CFile::save_bbm(FILE*, void*)
{
    return false;
}

bool CFile::save_lbm(FILE*, void*)
{
    return false;
}

bool CFile::save_wld(FILE* fp, void* data)
{
    char zero = 0; // to fill bytes
    char temp = 0; // to fill bytes
    auto* myMap = (bobMAP*)data;
    char map_version[11] = "WORLD_V1.0";
    std::array<char, 16> map_data_header;

    // prepare map data header
    map_data_header[0] = 0x10;
    map_data_header[1] = 0x27;
    map_data_header[2] = 0x00;
    map_data_header[3] = 0x00;
    map_data_header[4] = 0x00;
    map_data_header[5] = 0x00;
    *((Uint16*)(&map_data_header[6])) = boost::endian::native_to_little(myMap->width);
    *((Uint16*)(&map_data_header[8])) = boost::endian::native_to_little(myMap->height);
    map_data_header[10] = 0x01;
    map_data_header[11] = 0x00;
    *((Uint32*)(&map_data_header[12])) = boost::endian::native_to_little(myMap->width * myMap->height);

    // begin writing data to file
    // first of all the map header
    // WORLD_V1.0
    libendian::write(map_version, 10, fp);
    auto makeNameArray = [](const std::string& utf8Name) {
        const std::string name = utf8ToMapText(utf8Name);
        std::array<char, bobMAP::MAX_NAME_LENGTH> ar;
        auto size = std::min(name.size(), ar.size());
        ar.fill(0);
        std::copy_n(name.begin(), size, ar.begin());
        return ar;
    };

    // name
    libendian::write(makeNameArray(myMap->getName()), fp);
    // old width
    libendian::le_write_us(myMap->width_old, fp);
    // old height
    libendian::le_write_us(myMap->height_old, fp);
    // type
    auto mapType = uint8_t(myMap->type);
    libendian::write(&mapType, 1, fp);
    // players
    libendian::write(&myMap->player, 1, fp);
    // author
    libendian::write(makeNameArray(myMap->getAuthor()), fp);
    // headquarters x
    for(unsigned short i : myMap->HQx)
        libendian::le_write_us(i, fp);
    // headquarters y
    for(unsigned short i : myMap->HQy)
        libendian::le_write_us(i, fp);
    // unknown data (8 Bytes)
    for(int i = 0; i < 8; i++)
        libendian::write(&zero, 1, fp);
    // big map header with area information
    for(auto& i : myMap->header)
    {
        libendian::write(&i.type, 1, fp);
        libendian::le_write_us(i.x, fp);
        libendian::le_write_us(i.y, fp);
        libendian::le_write_ui(i.area, fp);
    }
    // 0x11 0x27
    temp = 0x11;
    libendian::write(&temp, 1, fp);
    temp = 0x27;
    libendian::write(&temp, 1, fp);
    // unknown data (always null, 4 Bytes)
    for(int i = 0; i < 4; i++)
        libendian::write(&zero, 1, fp);
    // width
    libendian::le_write_us(myMap->width, fp);
    // height
    libendian::le_write_us(myMap->height, fp);

    // now begin writing the real map data

    // altitude information
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
        {
            temp = myMap->getVertex(i, j).h; //-V807
            libendian::write(&temp, 1, fp);
        }
    }

    // texture information for RightSideUp-Triangles
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
        {
            const Uint8 texture = getLandscapeTexture(*myMap, myMap->getVertex(i, j).rsuTexture);
            libendian::write(&texture, 1, fp);
        }
    }

    // go to texture information for UpSideDown-Triangles
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
        {
            const Uint8 texture = getLandscapeTexture(*myMap, myMap->getVertex(i, j).usdTexture);
            libendian::write(&texture, 1, fp);
        }
    }

    // go to road data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).road, 1, fp);
    }

    // go to object type data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).objectType, 1, fp);
    }

    // go to object info data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).objectInfo, 1, fp);
    }

    // go to animal data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).animal, 1, fp);
    }

    // go to unknown1 data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).unknown1, 1, fp);
    }

    // go to build data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).build, 1, fp);
    }

    // go to unknown2 data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).unknown2, 1, fp);
    }

    // go to unknown3 data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).unknown3, 1, fp);
    }

    // go to resource data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).resource, 1, fp);
    }

    // go to shading data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).shading, 1, fp);
    }

    // go to unknown5 data
    libendian::write(map_data_header, fp);

    for(int j = 0; j < myMap->height; j++)
    {
        for(int i = 0; i < myMap->width; i++)
            libendian::write(&myMap->getVertex(i, j).unknown5, 1, fp);
    }

    // The map ends with a list of all animals, which is the only place where S2 reads them from
    for(const MapNode& vertex : myMap->vertex)
    {
        if(vertex.hasAnimal())
        {
            libendian::write(&vertex.animal, 1, fp);
            libendian::le_write_us(vertex.VertexX, fp);
            libendian::le_write_us(vertex.VertexY, fp);
        }
    }

    // 0xFF marks the end of the list of animals
    temp = char(0xFF);
    libendian::write(&temp, 1, fp);

    // Write the buffered data now, so that errors like a full disk are noticed
    return fflush(fp) == 0 && !ferror(fp);
}

bool CFile::save_swd(FILE* fp, void* data)
{
    return save_wld(fp, data);
}

bool CFile::read_bob01(FILE*)
{
    return false;
}

bool CFile::read_bob02(FILE* fp)
{
    // length of data block
    Uint32 length;
    // offset of next entry in file
    Uint32 next_entry;
    // endmark - to test, if a data block has correctly read
    Uint8 endmark;

    // Pic-Data
    // starting point for start adresses (starting_point + starts[i] = beginning of i. picture line)
    Uint32 starting_point;
    // number of following colored pixels in data block
    Uint8 count_color;
    // number of transparent pixels
    Uint8 count_trans;
    // color value for read pixel
    Uint8 color_value;

    // the picture read into this entry of the global picture array
    auto& bmp = global::bmpArray.at(bmpWriteIdx);

    // coordinate for zeropoint x (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.nx), fp));
    // coordinate for zeropoint y (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.ny), fp));
    // skip unknown data (4x 1 Byte)
    fseek(fp, 4, SEEK_CUR);
    // width of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.w), fp));
    // height of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.h), fp));
    // skip unknown data (1x 2 Bytes)
    fseek(fp, 2, SEEK_CUR);
    // length of data block (1x 4 Bytes)
    CHECK_READ(libendian::le_read_ui(&length, fp));
    // fp points now ON the first start adress, so "actual position + length = first offset of next entry in the file"
    starting_point = ftell(fp);
    next_entry = starting_point + length;

    // if we only want to read a palette don't claim slot and set the filepointer to the next entry
    if(loadPAL)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        return true;
    }
    ++bmpWriteIdx;

    // array for start addresses of picture lines
    std::vector<uint16_t> starts(bmp.h);

    // read start addresses
    for(int y = 0; y < bmp.h; y++)
        CHECK_READ(libendian::le_read_us(&starts[y], fp));

    // now we are ready to read the picture lines and fill the surface, so lets create one
    if((bmp.surface = makePalSurface(bmp.w, bmp.h, global::palArray.at(palActualIdx))) == nullptr)
        return false;
    SDL_SetColorKey(bmp.surface.get(), SDL_TRUE, SDL_MapRGB(bmp.surface->format, 0, 0, 0));
    // SDL_setAlpha(bmp.surface, SDL_SRCALPHA, 128);

    // main loop for reading picture lines
    for(Position pos{0, 0}; pos.y < bmp.h; pos.y++)
    {
        // set fp to the needed offset (where the picture line starts)
        fseek(fp, starting_point + (Uint32)starts[pos.y], SEEK_SET);

        // loop for reading pixels of the actual picture line
        //(cause of a kind of RLE-Compression we cannot read the pixels sequentially)
        //'x' will be incremented WITHIN the loop
        for(pos.x = 0; pos.x < bmp.w;)
        {
            // number of following colored pixels (1 Byte)
            CHECK_READ(libendian::read(&count_color, 1, fp));

            // loop for drawing the colored pixels to the surface
            for(int k = 0; k < count_color; k++, pos.x++)
            {
                // read color value (1 Byte)
                CHECK_READ(libendian::read(&color_value, 1, fp));
                // draw
                CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
            }

            // number of transparent pixels to draw now (1 Byte)
            CHECK_READ(libendian::read(&count_trans, 1, fp));

            // loop for drawing the transparent pixels to the surface
            for(int k = 0; k < count_trans; k++, pos.x++)
            {
                CSurface::DrawPixel_RGBA(*bmp.surface, pos, 0, 0, 0, 0);
            }
        }

        // the end of line should be 0xFF, otherwise an error has occurred (1 Byte)
        CHECK_READ(libendian::read(&endmark, 1, fp));
        if(endmark != 0xFF)
            return false;
    }

    // at the end of the block (after the last line) there should be another 0xFF, otherwise an error has occurred (1
    // Byte)
    CHECK_READ(libendian::read(&endmark, 1, fp));
    if(endmark != 0xFF)
        return false;

    // we are finished, the surface is filled
    // fp should now point to the first offset of the next entry, this is the last check if this is REALLY the RIGHT
    // position
    if(ftell(fp) != (long int)next_entry)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        return false;
    }
    return true;
}

bool CFile::skip_bob03(FILE* fp)
{
    // skip x- and y-spacing (2x 1 Byte)
    fseek(fp, 2, SEEK_CUR);

    // one bobtype04 picture for each of the 115 font characters
    for(int i = 1; i <= 115; i++)
    {
        Uint16 bobtype;
        CHECK_READ(libendian::le_read_us(&bobtype, fp));

        // pictures may be separated by zero padding
        while(bobtype == 0)
            CHECK_READ(libendian::le_read_us(&bobtype, fp));
        if(bobtype != BOBTYPE04)
            return false;

        // skip zeropoint, unknown data, width, height and unknown data (14 Bytes) up to the length of the pixel data
        fseek(fp, 14, SEEK_CUR);
        Uint32 length;
        CHECK_READ(libendian::le_read_ui(&length, fp));
        fseek(fp, static_cast<long>(length), SEEK_CUR);
    }

    return true;
}

bool CFile::read_bob04(FILE* fp, int player_color)
{
    // length of data block
    Uint32 length;
    // offset of next entry in file
    Uint32 next_entry;

    // Pic-Data
    //'shift' (1 Byte) --> to decide what pixels and how many we have to draw
    Uint8 shift;
    // starting point for start adresses (starting_point + starts[i] = beginning of i. picture line)
    Uint32 starting_point;
    // color value for read pixel
    Uint8 color_value;

    // the picture read into this entry of the global picture array
    auto& bmp = global::bmpArray.at(bmpWriteIdx);

    // coordinate for zeropoint x (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.nx), fp));
    // coordinate for zeropoint y (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.ny), fp));
    // skip unknown data (4x 1 Byte)
    fseek(fp, 4, SEEK_CUR);
    // width of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.w), fp));
    // heigth of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.h), fp));
    // skip unknown data (1x 2 Bytes)
    fseek(fp, 2, SEEK_CUR);
    // length of datablock (1x 4 Bytes)
    CHECK_READ(libendian::le_read_ui(&length, fp));
    // fp points now ON the first start adress, so "actual position + length = first offset of next entry in the file"
    starting_point = ftell(fp);
    next_entry = starting_point + length;

    // if we only want to read a palette don't claim slot and set the filepointer to the next entry
    if(loadPAL)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        return true;
    }
    ++bmpWriteIdx;

    // array for start addresses of picture lines
    std::vector<uint16_t> starts(bmp.h);

    // read start addresses
    for(int y = 0; y < bmp.h; y++)
        CHECK_READ(libendian::le_read_us(&starts[y], fp));

    // now we are ready to read the picture lines and fill the surface, so lets create one
    if((bmp.surface = makePalSurface(bmp.w, bmp.h, global::palArray.at(palActualIdx))) == nullptr)
        return false;

    SDL_SetColorKey(bmp.surface.get(), SDL_TRUE, SDL_MapRGB(bmp.surface->format, 0, 0, 0));

    // main loop for reading picture lines
    for(Position pos{0, 0}; pos.y < bmp.h; pos.y++)
    {
        // set fp to the needed offset (where the picture line starts)
        fseek(fp, starting_point + (Uint32)starts[pos.y], SEEK_SET);

        // loop for reading pixels of the actual picture line
        //(cause of a kind of RLE-Compression we cannot read the pixels sequentially)
        //'x' will be incremented WITHIN the loop
        for(pos.x = 0; pos.x < bmp.w;)
        {
            // read our 'shift' (1 Byte)
            CHECK_READ(libendian::read(&shift, 1, fp));

            if(shift < 0x41)
            {
                for(int i = 1; i <= shift; i++, pos.x++)
                {
                    CSurface::DrawPixel_RGBA(*bmp.surface, pos, 0, 0, 0, 0);
                }
            } else if(shift < 0x81)
            {
                CHECK_READ(libendian::read(&color_value, 1, fp));

                for(int i = 1; i <= shift - 0x40; i++, pos.x++)
                {
                    CSurface::DrawPixel_Color(*bmp.surface, pos, /*0x80 - 0x40*/ +(Uint32)color_value);
                }
            } else if(shift < 0xC1)
            {
                CHECK_READ(libendian::read(&color_value, 1, fp));

                for(int i = 1; i <= shift - 0x80; i++, pos.x++)
                {
                    CSurface::DrawPixel_Color(*bmp.surface, pos, player_color + (Uint32)color_value);
                }
            } else // if (shift > 0xC0)
            {
                CHECK_READ(libendian::read(&color_value, 1, fp));

                for(int i = 1; i <= shift - 0xC0; i++, pos.x++)
                {
                    CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
                }
            }
        }
    }

    // we are finished, the surface is filled
    // fp should now point to the first offset of the next entry, this is the last check if this is REALLY the RIGHT
    // position
    if(ftell(fp) != (long int)next_entry)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        // return false;
    }

    return true;
}

bool CFile::read_bob05(FILE* fp)
{
    // skip: unknown data (1x 2 Bytes)
    fseek(fp, 2, SEEK_CUR);
    global::palArray.at(palWriteIdx++) = readPaletteData(fp);
    return true;
}

bool CFile::read_bob07(FILE* fp)
{
    // length of data block
    Uint32 length;
    // endmark - to test, if a data block has correctly read
    Uint8 endmark;

    // Pic-Data
    // number of half-transparent black pixels in data block
    Uint8 count_black;
    // number of transparent pixels
    Uint8 count_trans;

    // the shadow read into this entry of the global shadow array
    auto& shadow = global::shadowArray.at(shadowWriteIdx);

    // coordinate for zeropoint x (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(shadow.nx), fp));
    // coordinate for zeropoint y (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(shadow.ny), fp));
    // skip unknown data (4x 1 Byte)
    fseek(fp, 4, SEEK_CUR);
    // width of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(shadow.w), fp));
    // heigth of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(shadow.h), fp));
    // skip unknown data (1x 2 Bytes)
    fseek(fp, 2, SEEK_CUR);
    // length of datablock (1x 4 Bytes)
    CHECK_READ(libendian::le_read_ui(&length, fp));
    // fp points now ON the first start adress, so "actual position + length = first offset of next entry in the file"
    // starting point for start adresses (starting_point + starts[i] = beginning of i. picture line)
    Uint32 starting_point = ftell(fp);
    // offset of next entry in file
    Uint32 next_entry = starting_point + length;

    // if we only want to read a palette don't claim entry and set the filepointer to the next entry
    if(loadPAL)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        return true;
    }
    ++shadowWriteIdx;

    // start adresses of picture lines in the file (offsets)
    std::vector<uint16_t> starts(shadow.h);

    // read start addresses
    for(int y = 0; y < shadow.h; y++)
        CHECK_READ(libendian::le_read_us(&starts[y], fp));

    // now we are ready to read the picture lines and fill the surface, so lets create one
    // Use an RGBA surface so alpha values (0x40 shadow, 0x00 transparent) are preserved for blending
    if((shadow.surface = makeRGBSurface(shadow.w, shadow.h, true)) == nullptr)
        return false;

    // main loop for reading picture lines
    for(Position pos{0, 0}; pos.y < shadow.h; pos.y++)
    {
        // set fp to the needed offset (where the picture line starts)
        fseek(fp, starting_point + (Uint32)starts[pos.y], SEEK_SET);

        // loop for reading pixels of the actual picture line
        //(cause of a kind of RLE-Compression we cannot read the pixels sequentially)
        //'x' will be incremented WITHIN the loop
        for(pos.x = 0; pos.x < shadow.w;)
        {
            // number of half-transparent black (alpha value = 0x40) pixels (1 Byte)
            CHECK_READ(libendian::read(&count_black, 1, fp));

            // loop for drawing the black pixels to the surface
            for(int k = 0; k < count_black; k++, pos.x++)
            {
                // draw
                CSurface::DrawPixel_RGBA(*shadow.surface, pos, 0, 0, 0, 0x40);
            }

            // number of transparent pixels to skip (surface is zero-initialized / transparent)
            CHECK_READ(libendian::read(&count_trans, 1, fp));
            pos.x += count_trans;
        }

        // the end of line should be 0xFF, otherwise an error has occurred (1 Byte)
        CHECK_READ(libendian::read(&endmark, 1, fp));
        if(endmark != 0xFF)
            return false;
    }

    // at the end of the block (after the last line) there should be another 0xFF, otherwise an error has occurred (1
    // Byte)
    CHECK_READ(libendian::read(&endmark, 1, fp));
    if(endmark != 0xFF)
        return false;

    // we are finished, the surface is filled
    // fp should now point to the first offset of the next entry, this is the last check if this is REALLY the RIGHT
    // position
    if(ftell(fp) != (long int)next_entry)
    {
        fseek(fp, (long int)next_entry, SEEK_SET);
        return false;
    }

    return true;
}

bool CFile::read_bob14(FILE* fp)
{
    // length of data block
    Uint32 length;
    // offset of next entry in file
    long int next_entry;

    // Pic-Data
    // offset for the first byte of the data block
    long int data_start;
    // color value for read pixel
    Uint8 color_value;

    // the picture read into this entry of the global picture array
    auto& bmp = global::bmpArray.at(bmpWriteIdx);

    // skip unknown data (1x 2 Bytes)
    fseek(fp, 2, SEEK_CUR);
    // length of datablock (1x 4 Bytes)
    CHECK_READ(libendian::le_read_ui(&length, fp));
    // start offset of data block
    data_start = ftell(fp);
    // jump to first offset after data block
    fseek(fp, length, SEEK_CUR);
    // coordinate for zero point x (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.nx), fp));
    // coordinate for zero point y (2 Bytes)
    CHECK_READ(libendian::le_read_s(&(bmp.ny), fp));
    // width of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.w), fp));
    // heigth of picture (2 Bytes)
    CHECK_READ(libendian::le_read_us(&(bmp.h), fp));
    // skip unknown data (8x 1 Byte)
    fseek(fp, 8, SEEK_CUR);

    // fp points now ON the first adress of the next entry in the file
    next_entry = ftell(fp);

    // if we only want to read a palette don't claim slot and leave the filepointer at the next entry
    if(loadPAL)
        return true;
    ++bmpWriteIdx;

    // now we are ready to read the picture lines and fill the surface, so lets create one
    if((bmp.surface = makePalSurface(bmp.w, bmp.h, global::palArray.at(palActualIdx))) == nullptr)
        return false;

    // set fp to back to the first offset of data block
    fseek(fp, data_start, SEEK_SET);

    // main loop for reading picture lines
    for(Position pos{0, 0}; pos.y < bmp.h; pos.y++)
    {
        // loop for reading pixels of the actual picture line
        for(pos.x = 0; pos.x < bmp.w; pos.x++)
        {
            // read color value (1 Byte)
            CHECK_READ(libendian::read(&color_value, 1, fp));
            // draw
            CSurface::DrawPixel_Color(*bmp.surface, pos, (Uint32)color_value);
        }
    }

    // we are finished, the surface is filled
    // fp should now point to nx again, so set it to the next entry in the file
    fseek(fp, (long int)next_entry, SEEK_SET);

    return true;
}
