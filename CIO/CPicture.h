// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "defines.h"

class CPicture
{
    friend class CDebug;

private:
    Position pos_;
    Extent size_;
    /// Area in which the picture reacts to the mouse, can be larger than the picture
    Rect mouseArea_;
    int picture_;
    bool marked;
    bool clicked;
    void (*callback)(int);
    int clickedParam;
    int motionEntryParam;
    int motionLeaveParam;

public:
    /// If maxSize is given, the picture is centered in that area and shrunk if it is too large
    CPicture(void callback(int), int clickedParam, Position pos = {0, 0}, int picture = -1, Extent maxSize = {0, 0});
    // Access
    int getClickedParam() const { return clickedParam; }
    int getX() const { return pos_.x; };
    int getY() const { return pos_.y; };
    Position getPos() const { return pos_; }
    Extent getSize() const { return size_; };
    const Rect& getMouseArea() const { return mouseArea_; }
    void setMouseArea(const Rect& area) { mouseArea_ = area; }
    void onMouseMotion(const SDL_MouseMotionEvent& motion);
    /// Return true if the picture was clicked
    bool onMouseButton(const SDL_MouseButtonEvent& button);
    /// Forget a press on the picture, so that a later release over it is no click
    void cancelPress() { clicked = false; }
    void draw(Position parentOrigin) const;
    void setMotionParams(int entry, int leave)
    {
        motionEntryParam = entry;
        motionLeaveParam = leave;
    };
};
