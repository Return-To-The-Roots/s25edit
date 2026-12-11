// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CFont.h"
#include "../CSurface.h"
#include "../Texture.h"
#include "../globals.h"
#include "CollisionDetection.h"
#include "RttrConfig.h"
#include "files.h"
#include "s25util/utf8.h"
#include <libsiedler2/Archiv.h>
#include <libsiedler2/ArchivItem_Bitmap_Player.h>
#include <libsiedler2/ArchivItem_Font.h>
#include <libsiedler2/ArchivItem_Palette.h>
#include <libsiedler2/libsiedler2.h>
#include <array>
#include <iostream>
#include <map>
#include <stdexcept>
#include <tuple>

CFont::CFont(std::string text, Position pos, FontSize fontsize, FontColor color)
    : pos_(pos), string_(std::move(text)), fontsize_(fontsize), color_(color), initialColor_(color), clickedParam(0)
{
    size_ = Extent(getTextWidth(string_, fontsize_), getLineHeight(fontsize_));
}

void CFont::setPos(Position pos)
{
    pos_ = pos;
}

void CFont::setFontsize(FontSize fontsize)
{
    fontsize_ = fontsize;
    size_ = Extent(getTextWidth(string_, fontsize_), getLineHeight(fontsize_));
}

void CFont::setColor(FontColor color)
{
    initialColor_ = color_ = color;
}

void CFont::setText(std::string text)
{
    if(text == string_)
        return;
    this->string_ = std::move(text);
    size_ = Extent(getTextWidth(string_, fontsize_), getLineHeight(fontsize_));
}

void CFont::setMouseData(SDL_MouseButtonEvent button, const Rect& clickArea)
{
    if(!callback)
        return;
    // left button is pressed
    if(button.button == SDL_BUTTON_LEFT)
    {
        if(isPointInRect(button.x, button.y, clickArea))
        {
            if(button.state == SDL_PRESSED && getColor() == initialColor_)
            {
                const auto tmpInitialColor = initialColor_;
                setColor(FontColor::Orange);
                initialColor_ = tmpInitialColor;
            } else if(button.state == SDL_RELEASED && getColor() == FontColor::Orange)
            {
                callback(clickedParam);
            }
        } else if(getColor() != initialColor_)
            setColor(initialColor_);
    }
}

namespace {
/// Cached glyph surface and GL texture for one font color
struct Glyph
{
    SdlSurface surface;
    Texture texture;
};

/// Base player-color palette index per FontColor
constexpr std::array<uint8_t, NUM_FONT_COLORS> FONT_PLAYER_COLORS{
  PLAYER_BLUE, PLAYER_RED, PLAYER_ORANGE, PLAYER_GREEN, PLAYER_MINTGREEN, PLAYER_YELLOW, PLAYER_RED_BRIGHT,
};

/// RTTR Unicode fonts (Small, Medium, Large) from fonts.lst
libsiedler2::Archiv unicodeFonts;
/// Palette used to load fonts.lst
libsiedler2::Archiv fontLoadPalette;
std::map<std::tuple<FontSize, FontColor, char32_t>, Glyph> glyphCache;

const libsiedler2::ArchivItem_Font& getUnicodeFont(FontSize fontsize)
{
    return static_cast<const libsiedler2::ArchivItem_Font&>(*unicodeFonts[static_cast<unsigned>(fontsize)]);
}

/// Return the glyph bitmap for c, falling back to U+FFFD or '?'
const libsiedler2::ArchivItem_Bitmap_Player& getCharBitmap(const libsiedler2::ArchivItem_Font& font, char32_t c)
{
    for(const char32_t candidate : {c, U'\uFFFD', U'?'})
    {
        if(const auto* bmp = dynamic_cast<const libsiedler2::ArchivItem_Bitmap_Player*>(font[candidate]))
            return *bmp;
    }
    throw std::runtime_error("Font has no glyph for '?'");
}

Glyph& getGlyph(char32_t c, FontSize fontsize, FontColor color)
{
    const auto key = std::make_tuple(fontsize, color, c);
    const auto it = glyphCache.find(key);
    if(it != glyphCache.end())
        return it->second;

    const auto& bmp = getCharBitmap(getUnicodeFont(fontsize), c);
    Glyph glyph;
    // The S2 editor palette keeps the original editor text colors
    glyph.surface = makePalSurface(bmp.getWidth(), bmp.getHeight(), global::palArray[PAL_RESOURCE]);
    if(!glyph.surface)
        throw std::runtime_error("Could not create a glyph surface");
    // Index 255 is unused by glyphs and serves as the transparent colorkey
    constexpr Uint8 transparentIdx = 255;
    SDL_FillRect(glyph.surface.get(), nullptr, transparentIdx);
    SDL_SetColorKey(glyph.surface.get(), SDL_TRUE, transparentIdx);
    SDL_LockSurface(glyph.surface.get());
    bmp.print(static_cast<uint8_t*>(glyph.surface->pixels), static_cast<uint16_t>(glyph.surface->pitch),
              static_cast<uint16_t>(glyph.surface->h), libsiedler2::TextureFormat::Paletted,
              dynamic_cast<const libsiedler2::ArchivItem_Palette*>(fontLoadPalette[0]),
              FONT_PLAYER_COLORS[static_cast<unsigned>(color)]);
    SDL_UnlockSurface(glyph.surface.get());
    return glyphCache.emplace(key, std::move(glyph)).first->second;
}

const Texture& getGlyphTexture(char32_t c, FontSize fontsize, FontColor color)
{
    Glyph& glyph = getGlyph(c, fontsize, color);
    if(!glyph.texture.isValid())
        glyph.texture.load(glyph.surface.get());
    return glyph.texture;
}

unsigned getCharWidth(char32_t c, FontSize fontsize)
{
    return getCharBitmap(getUnicodeFont(fontsize), c).getWidth();
}

/// Decode UTF-8 (or Windows-1252 fallback for invalid UTF-8) to UTF-32
std::u32string toUtf32(const std::string& text)
{
    return s25util::utf8to32(s25util::ansiToUTF8(text));
}
} // namespace

unsigned getFontHeight(FontSize size)
{
    // Latin letters all have the height of 'A'
    return getCharBitmap(getUnicodeFont(size), U'A').getHeight();
}

bool CFont::loadFonts()
{
    const auto palettePath = global::gameDataFilePath / "GFX/PALETTE/PAL5.BBM";
    if(libsiedler2::load(palettePath, fontLoadPalette) != 0)
    {
        std::cerr << "\nFailed to load font palette: " << palettePath << std::endl;
        return false;
    }
    const auto* palette = dynamic_cast<const libsiedler2::ArchivItem_Palette*>(fontLoadPalette[0]);
    if(!palette)
    {
        std::cerr << "\nInvalid font palette: " << palettePath << std::endl;
        return false;
    }
    const auto fontsPath = RTTRCONFIG.expandPath(s25::folders::assetsBase) / "fonts.lst";
    if(libsiedler2::load(fontsPath, unicodeFonts, palette) != 0)
    {
        std::cerr << "\nFailed to load RTTR fonts: " << fontsPath << std::endl;
        return false;
    }
    for(const FontSize fontsize : {FontSize::Small, FontSize::Medium, FontSize::Large})
    {
        if(!dynamic_cast<const libsiedler2::ArchivItem_Font*>(unicodeFonts[static_cast<unsigned>(fontsize)]))
        {
            std::cerr << "\nMissing font entry " << static_cast<unsigned>(fontsize) << " in " << fontsPath << std::endl;
            return false;
        }
    }
    return true;
}

void CFont::draw(Position parentOrigin) const
{
    if(string_.empty())
        return;
    draw(string_, parentOrigin + pos_, fontsize_, color_, FontAlign::Left);
}

void CFont::draw(const std::string& string, Position pos, FontSize fontsize, FontColor color, FontAlign align)
{
    if(string.empty())
        return;

    // Measure text width for alignment
    const std::u32string text = toUtf32(string);
    unsigned totalWidth = 0;
    for(const char32_t c : text)
        totalWidth += getCharWidth(c, fontsize);

    // Apply alignment
    switch(align)
    {
        case FontAlign::Middle: pos.x -= static_cast<int>(totalWidth / 2); break;
        case FontAlign::Right: pos.x -= static_cast<int>(totalWidth); break;
        case FontAlign::Left: break; // no adjustment
    }

    // Draw each character as a textured quad
    Position curPos = pos;
    for(const char32_t c : text)
    {
        const auto& tex = getGlyphTexture(c, fontsize, color);
        tex.draw(Rect(curPos, tex.getSize()));
        curPos.x += tex.getSize().x;
    }
}

bool CFont::writeText(SDL_Surface& Surf_Dest, const std::string& string, unsigned x, unsigned y, FontSize fontsize,
                      FontColor color, FontAlign align)
{
    // data for necessary counting pixels depending on alignment
    unsigned pixel_ctr_w = 0;
    // counter for the drawed pixels (cause we dont want to draw outside of the surface)
    unsigned pos_x = x;
    unsigned pos_y = y;

    if(string.empty())
        return false;

    // are there enough vertical pixels to draw the chiffres?
    if(Surf_Dest.h < static_cast<int>(y + getFontHeight(fontsize)))
        return false;

    // in case of right or middle alignment we must count the pixels first
    auto pixel_count_loop = (align == FontAlign::Middle) || (align == FontAlign::Right);

    // now lets draw the chiffres
    const std::u32string text = toUtf32(string);
    auto chiffre = text.begin();
    while(chiffre != text.end())
    {
        const auto charW = getCharWidth(*chiffre, fontsize);
        // if we only count pixels in this round
        if(pixel_count_loop)
        {
            pixel_ctr_w += charW;

            // if text is to long to go further left, stop loop and begin writing at x=0
            if((align == FontAlign::Middle && pixel_ctr_w / 2 > x) || static_cast<int>(pixel_ctr_w) >= Surf_Dest.w)
            {
                pos_x = 0;
                chiffre = text.begin();
                pixel_count_loop = false;
                continue;
            }

            ++chiffre;

            // if this was the last chiffre go in normal mode and write the text to the specified position
            if(chiffre == text.end())
            {
                chiffre = text.begin();

                if(align == FontAlign::Middle)
                    pos_x = x - pixel_ctr_w / 2;
                else if(align == FontAlign::Right)
                    pos_x = Surf_Dest.w - pixel_ctr_w;

                pixel_count_loop = false;
            }
            continue;
        }

        // if right end of surface is reached, stop drawing chiffres
        if(Surf_Dest.w < static_cast<int>(pos_x + charW))
            break;

        // draw the chiffre to the destination
        CSurface::Draw(Surf_Dest, getGlyph(*chiffre, fontsize, color).surface, pos_x, pos_y);

        // set position for next chiffre
        pos_x += charW;

        // go to next chiffre
        ++chiffre;
    }

    return true;
}

unsigned CFont::getTextWidth(const std::string& string, FontSize fontsize)
{
    unsigned w = 0;
    for(const char32_t c : toUtf32(string))
        w += getCharWidth(c, fontsize);

    return w;
}
