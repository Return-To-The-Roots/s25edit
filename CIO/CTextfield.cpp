// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CTextfield.h"
#include "../Texture.h"
#include "CFont.h"
#include "CollisionDetection.h"
#include "s25util/utf8.h"

namespace {
constexpr auto cursorText = ">";
/// Space on each side between the text and the field edge
constexpr int horizontalPadding = 2;
} // namespace

CTextfield::CTextfield(Position pos, unsigned maxChars, FontSize fontsize, FontColor text_color, int bg_color,
                       bool button_style)
    : maxChars_(maxChars)
{
    active = false;
    this->size_.x = calcWidth(maxChars_, fontsize);
    // Height for one line + border padding
    this->size_.y = getLineHeight(fontsize) + 4;
    setColor(bg_color);

    this->button_style = button_style;
    textObj = std::make_unique<CFont>("", pos, fontsize, text_color);
}

unsigned CTextfield::calcWidth(unsigned maxChars, FontSize fontsize)
{
    const unsigned widestCharWidth = CFont::getTextWidth("W", fontsize);
    return maxChars * widestCharWidth + CFont::getTextWidth(cursorText, fontsize) + 2 * horizontalPadding;
}

Position CTextfield::getPos() const
{
    return textObj->getPos();
}

void CTextfield::setPos(Position pos)
{
    textObj->setPos(pos);
}

void CTextfield::setColor(int color)
{
    switch(color)
    {
        case BUTTON_GREY:
            pic_foreground = BUTTON_GREY_DARK;
            pic_background = BUTTON_GREY_BACKGROUND;
            break;

        case BUTTON_RED1:
            pic_foreground = BUTTON_RED1_DARK;
            pic_background = BUTTON_RED1_BACKGROUND;
            break;

        case BUTTON_GREEN1:
            pic_foreground = BUTTON_GREEN1_DARK;
            pic_background = BUTTON_GREEN1_BACKGROUND;
            break;

        case BUTTON_GREEN2:
            pic_foreground = BUTTON_GREEN2_DARK;
            pic_background = BUTTON_GREEN2_BACKGROUND;
            break;

        case BUTTON_RED2:
            pic_foreground = BUTTON_RED2_DARK;
            pic_background = BUTTON_RED2_BACKGROUND;
            break;

        case BUTTON_STONE:
            pic_foreground = BUTTON_STONE_DARK;
            pic_background = BUTTON_STONE_BACKGROUND;
            break;

        default:
            pic_foreground = -1;
            pic_background = -1;
            break;
    }
}

void CTextfield::setTextColor(FontColor color)
{
    textObj->setColor(color);
}

void CTextfield::setText(const std::string& text)
{
    std::u32string chars = s25util::utf8to32(text);
    if(chars.size() > maxChars_)
        chars.resize(maxChars_);
    text_ = s25util::utf32to8(chars);
}

void CTextfield::onMouseButton(const SDL_MouseButtonEvent& button)
{
    // left button is pressed
    if(button.button == SDL_BUTTON_LEFT)
    {
        // if mouse button is pressed ON the textfield, set active=true
        if(button.state == SDL_PRESSED)
        {
            active = isPointInRect(button.x, button.y, Rect(getPos(), size_));
        }
    }
}

void CTextfield::onKey(const SDL_KeyboardEvent& key)
{
    // Typed characters arrive as text input, so only Backspace is left to handle here
    if(active && key.keysym.sym == SDLK_BACKSPACE)
    {
        std::u32string chars = s25util::utf8to32(text_);
        if(!chars.empty())
            chars.pop_back();
        text_ = s25util::utf32to8(chars);
    }
}

void CTextfield::onTextInput(const SDL_TextInputEvent& input)
{
    if(active)
        setText(text_ + input.text);
}

void CTextfield::draw(Position parentOrigin)
{
    const Position absPos = parentOrigin + getPos();
    const Rect area(absPos, size_);

    // Update cursor blink state
    static Uint32 lastTime = 0; // Shared timer is OK here
    if(active)
    {
        const Uint32 currentTime = SDL_GetTicks();
        if(lastTime == 0)
            lastTime = currentTime;
        if(currentTime - lastTime > 500)
        {
            lastTime = currentTime;
            blinking_chiffre = !blinking_chiffre;
        }
    } else
    {
        blinking_chiffre = false;
    }

    // Draw the background / foreground
    if(pic_background >= 0 && pic_foreground >= 0)
    {
        if(button_style)
            drawButtonBox(area, active, pic_background, pic_foreground);
        else
            getBmpTexture(pic_foreground).drawTiled(area);
    } else
    {
        // Fill with black
        drawRect(area, 0xFF000000);
    }

    // Prepare text with cursor
    std::string displayText = getText();

    // Add blinking cursor if active
    if(blinking_chiffre && active)
    {
        displayText += cursorText;
    }

    // Draw the text
    if(!displayText.empty())
    {
        textObj->setText(displayText);
        textObj->draw(Position(parentOrigin.x + horizontalPadding, parentOrigin.y + 4));
    }
}
