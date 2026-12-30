// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "defines.h"
#include <SDL.h>
#include <memory>
#include <string>

class CFont;

class CTextfield
{
    friend class CDebug;

private:
    std::unique_ptr<CFont> textObj;
    Extent size_;
    unsigned maxChars_;
    int pic_background;
    int pic_foreground;
    /// Entered text as UTF-8
    std::string text_;
    // if active, keyboard data will be delivered and the cursor is blinking
    bool active;
    // if true, the textfield looks like a button
    bool button_style;
    // Cursor blink state
    bool blinking_chiffre = false;

public:
    // Constructor - Destructor
    CTextfield(Position pos = {0, 0}, unsigned maxChars = 10, FontSize fontsize = FontSize::Large,
               FontColor text_color = FontColor::Yellow, int bg_color = -1, bool button_style = false);
    /// Return the pixel width of a text field with the given character limit and font size
    static unsigned calcWidth(unsigned maxChars, FontSize fontsize);
    // Access
    Position getPos() const;
    void setPos(Position pos);
    Extent getSize() const { return size_; };
    /// Set the text, truncated to the maximum number of characters
    void setText(const std::string& text);
    void setActive() { active = true; }
    void setInactive() { active = false; }
    bool isActive() const { return active; }
    void onMouseButton(const SDL_MouseButtonEvent& button);
    void onKey(const SDL_KeyboardEvent& key);
    void onTextInput(const SDL_TextInputEvent& input);
    void draw(Position parentOrigin);
    void setColor(int color);
    void setTextColor(FontColor color);
    const std::string& getText() const { return text_; }
};
