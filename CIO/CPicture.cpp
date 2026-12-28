// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CPicture.h"
#include "../Texture.h"
#include "../globals.h"
#include "CollisionDetection.h"

CPicture::CPicture(void callback(int), int clickedParam, Position pos, int picture, Extent maxSize) : pos_(pos)
{
    marked = false;
    clicked = false;
    if(picture >= 0)
        this->picture_ = picture;
    else
        this->picture_ = 0;
    this->size_.x = global::bmpArray[picture].w;
    this->size_.y = global::bmpArray[picture].h;
    if(maxSize.x > 0)
    {
        const Extent originalSize = size_;
        if(size_.x > maxSize.x)
            size_ = Extent(maxSize.x, originalSize.y * maxSize.x / originalSize.x);
        if(size_.y > maxSize.y)
            size_ = Extent(originalSize.x * maxSize.y / originalSize.y, maxSize.y);
        pos_ += Position(maxSize - size_) / 2;
    }
    mouseArea_ = Rect(pos_, size_);
    this->callback = callback;
    this->clickedParam = clickedParam;
    motionEntryParam = -1;
    motionLeaveParam = -1;
}

void CPicture::onMouseMotion(const SDL_MouseMotionEvent& motion)
{
    // cursor is on the picture
    if(isPointInRect(motion.x, motion.y, mouseArea_))
    {
        if(motion.state == SDL_RELEASED)
        {
            marked = true;
            if(motionEntryParam >= 0 && callback)
                callback(motionEntryParam);
        }
    } else
    {
        // picture was marked before and mouse cursor is on the picture now, so do the callback
        if(motionLeaveParam >= 0 && callback && marked)
            callback(motionLeaveParam);
        marked = false;
    }
}

bool CPicture::onMouseButton(const SDL_MouseButtonEvent& button)
{
    // left button is pressed
    if(button.button == SDL_BUTTON_LEFT)
    {
        // if mouse button is pressed ON the button, set marked=true
        if(button.state == SDL_PRESSED && isPointInRect(button.x, button.y, mouseArea_))
        {
            marked = true;
            clicked = true;
        } else if(button.state == SDL_RELEASED)
        {
            const bool pressedHere = clicked;
            clicked = false;
            // Click only if the button was pressed and released over the picture
            if(marked && pressedHere && callback)
            {
                callback(clickedParam);
                return true;
            }
        }
    }
    return false;
}

void CPicture::draw(Position parentOrigin) const
{
    const bool isShrunk = size_.x != global::bmpArray[picture_].w;
    getBmpTexture(picture_, isShrunk).draw(Rect(parentOrigin + pos_, size_));
}
