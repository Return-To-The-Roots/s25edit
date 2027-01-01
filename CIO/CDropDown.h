// Copyright (C) 2026 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "defines.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class CButton;
class CSelectBox;

/// Drop-down control: a field showing the selected item and an arrow button.
/// Clicking either opens or closes the list of items.
class CDropDown
{
public:
    /// The callback is called with the index of the item selected by the user
    CDropDown(Position pos, Extent size, std::vector<std::string> items, unsigned selectedIndex,
              std::function<void(unsigned)> callback);
    ~CDropDown();

    void onMouseMotion(const SDL_MouseMotionEvent& motion);
    /// Return true if the event was handled by the open list and must not be passed to controls below it
    bool onMouseButton(const SDL_MouseButtonEvent& button);
    void onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos);
    void draw(Position parentOrigin) const;

private:
    Position pos_;
    Extent size_;
    std::vector<std::string> items_;
    unsigned selectedIndex_;
    std::function<void(unsigned)> callback_;
    bool open_ = false;
    std::unique_ptr<CButton> arrowButton_;
    std::unique_ptr<CSelectBox> list_;
};
