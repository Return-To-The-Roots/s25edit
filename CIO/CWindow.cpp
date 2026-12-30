// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CWindow.h"
#include "../CGame.h"
#include "../CMap.h"
#include "../Texture.h"
#include "../globals.h"
#include "CButton.h"
#include "CFont.h"
#include "CPicture.h"
#include "CSelectBox.h"
#include "CTextfield.h"
#include "CollisionDetection.h"
#include "helpers/containerUtils.h"
#include <glad/glad.h>
#include <cassert>

CWindow::CWindow(void callback(int), int callbackQuitMessage, Position pos, Extent size, const char* title, int color,
                 Uint8 flags)
    : CControlContainer(color, getFrameSizes()), pos_(pos), size_(size), title(title), callback_(callback),
      callbackQuitMessage(callbackQuitMessage)
{
    assert(callback);
    canMove = (flags & WINDOW_MOVE) != 0;
    canClose = (flags & WINDOW_CLOSE) != 0;
    canMinimize = (flags & WINDOW_MINIMIZE) != 0;
    canResize = (flags & WINDOW_RESIZE) != 0;
}

static Position makePos(WindowPos pos, Extent size)
{
    if(pos == WindowPos::Center)
        return (global::s2->viewSize - size) / 2;
    else
        return {};
}

CWindow::CWindow(void callback(int), int callbackQuitMessage, WindowPos pos, Extent size,
                 const char* title /*= nullptr*/, int color /*= WINDOW_GREEN1*/, Uint8 flags /*= 0*/)
    : CWindow(callback, callbackQuitMessage, makePos(pos, size), size, title, color, flags)
{}

BorderSizes CWindow::getFrameSizes()
{
    return {global::bmpArray[WINDOW_LEFT_FRAME].w, global::bmpArray[WINDOW_UPPER_FRAME].h,
            global::bmpArray[WINDOW_RIGHT_FRAME].w, global::bmpArray[WINDOW_LOWER_FRAME].h};
}

void CWindow::setTitle(const char* title)
{
    this->title = title;
}

void CWindow::setColor(int color)
{
    setBackgroundPicture(color);
}

CFont* CWindow::addCenteredText(std::string text, int y, FontSize fontsize, FontColor color)
{
    const auto innerWidth = static_cast<int>(size_.x - getBorderSize().x);
    return addText(std::move(text), Position(innerWidth / 2, y), fontsize, color, FontAlign::Middle);
}

bool CWindow::hasActiveInputElement()
{
    return helpers::containsIf(getTextFields(), [](const auto& text) { return text->isActive(); });
}

void CWindow::onMouseMotion(const SDL_MouseMotionEvent& motion)
{
    // cursor is on the title frame (+/-2 and +/-4 are only for a good optic)
    const Position titleFrameLT = pos_ + Position(global::bmpArray[WINDOW_LEFT_UPPER_CORNER].w + 2, 4);
    const Position titleFrameRB =
      Position(pos_.x + static_cast<int>(size_.x) - global::bmpArray[WINDOW_RIGHT_UPPER_CORNER].w - 2,
               pos_.y + global::bmpArray[WINDOW_UPPER_FRAME].h - 4);
    if(isPointInRect(motion.x, motion.y, Rect(titleFrameLT, Extent(titleFrameRB - titleFrameLT))))
    {
        // left button was pressed while moving
        if(clicked)
            moving = true;
    } else if(!moving)
        clicked = false;

    if(!(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)))
        moving = false;
    if(moving && canMove)
    {
        pos_ += Position(motion.xrel, motion.yrel);
        // Clamp window position so it stays on screen
        const auto& viewSize = global::s2->viewSize;
        const auto maxPos = viewSize - elMin(size_, viewSize);
        pos_ = elMin(elMax(pos_, Position(0, 0)), Position(maxPos));
    }

    // check whats happen to the close button
    if(canClose)
    {
        // cursor is on the button (+/-2 is only for the optic)
        canClose_marked = (motion.x >= pos_.x + 2) && (motion.x < pos_.x + global::bmpArray[WINDOW_BUTTON_CLOSE].w - 2)
                          && (motion.y >= pos_.y + 2)
                          && (motion.y < pos_.y + global::bmpArray[WINDOW_BUTTON_CLOSE].h - 2);
    }
    // check whats happen to the minimize button
    if(canMinimize)
    {
        // cursor is on the button (+/-2 is only for the optic)
        canMinimize_marked =
          (motion.x >= pos_.x + static_cast<int>(size_.x) - global::bmpArray[WINDOW_BUTTON_MINIMIZE].w + 2)
          && (motion.x < pos_.x + static_cast<int>(size_.x) - 2) && (motion.y >= pos_.y + 2)
          && (motion.y < pos_.y + global::bmpArray[WINDOW_BUTTON_MINIMIZE].h - 2);
    }
    // check whats happen to the resize button
    if(canResize)
    {
        // cursor is on the button (+/-2 is only for the optic)
        if((motion.x >= pos_.x + static_cast<int>(size_.x) - global::bmpArray[WINDOW_BUTTON_RESIZE].w + 2)
           && (motion.x < pos_.x + static_cast<int>(size_.x) - 2)
           && (motion.y >= pos_.y + static_cast<int>(size_.y) - global::bmpArray[WINDOW_BUTTON_RESIZE].h + 2)
           && (motion.y < pos_.y + static_cast<int>(size_.y) - 2))
        {
            // left button was pressed while moving
            if(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT))
                resizing = true;
            canResize_marked = true;
        } else if(!resizing)
            canResize_marked = false;

        if(!(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)))
            resizing = false;
        if(resizing)
        {
            // only resize if not minimized
            if(!minimized)
            {
                size_ = Extent(static_cast<int>(size_.x) + motion.xrel, static_cast<int>(size_.y) + motion.yrel);
                const auto& viewSize = global::s2->viewSize;
                const auto maxSize = Extent(elMax(Position(viewSize) - pos_, Position(1, 1)));
                size_ = elMin(elMax(size_, Extent::all(1u)), maxSize);
                callback_(WINDOW_RESIZED_CALL);
            }
        }
    }

    // deliver mouse data to the content objects of the window (if mouse cursor is inside the window)
    if(isPointInRect(motion.x, motion.y, Rect(getPos(), getSize())))
    {
        // IMPORTANT: we use the left upper corner of the window as (x,y)=(0,0), so we have to manipulate
        //           the motion-structure before give it to buttons, pictures....: x_absolute - x_window, y_absolute -
        //           y_window
        SDL_MouseMotionEvent relativeMotion = motion;
        relativeMotion.x -= pos_.x;
        relativeMotion.y -= pos_.y;
        CControlContainer::onMouseMotion(relativeMotion);
    }
}

void CWindow::onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos)
{
    if(!minimized)
        CControlContainer::onMouseWheel(wheel, mousePos);
}

void CWindow::onMouseButton(const SDL_MouseButtonEvent& button)
{
    // at first check if the right mouse button was pressed, cause in this case we will close the window
    if(button.button == SDL_BUTTON_RIGHT && button.state == SDL_PRESSED)
    {
        callback_(callbackQuitMessage);
        return;
    }

    // save width and height in case we minimize the window (the initializing values are for preventing any mistakes and
    // compilerwarning --- in fact: uninitialized values are only a problem if the window is created minimized, but this
    // will not happen)
    static int maximized_h = global::bmpArray[WINDOW_UPPER_FRAME].h + global::bmpArray[WINDOW_CORNER_RECTANGLE].h;
    if(!minimized)
        maximized_h = static_cast<int>(size_.y);

    // left button is pressed
    if(button.button == SDL_BUTTON_LEFT)
    {
        // cursor is on the title frame (+/-2 and +/-4 are only for a good optic)
        if((button.x >= pos_.x + global::bmpArray[WINDOW_LEFT_UPPER_CORNER].w + 2)
           && (button.x < pos_.x + static_cast<int>(size_.x) - global::bmpArray[WINDOW_RIGHT_UPPER_CORNER].w - 2)
           && (button.y >= pos_.y + 4)
           && (button.y < pos_.y + static_cast<int>(global::bmpArray[WINDOW_UPPER_FRAME].h) - 4))
        {
            marked = true;
            clicked = true;
        }
        // pressed inside the window
        if(button.state == SDL_PRESSED && isPointInRect(button.x, button.y, Rect(pos_, size_)))
            marked = true;
        // else pressed outside of the window
        else if(button.state == SDL_PRESSED)
            marked = false;

        // check whats happen to the close button
        // only set 'clicked' if pressed AND cursor is ON the button (marked == true)
        if(button.state == SDL_PRESSED && canClose_marked)
            canClose_clicked = true;
        else if(button.state == SDL_RELEASED)
        {
            canClose_clicked = false;
            // if mouse button is released ON the close button (marked = true), then send the quit message to the
            // callback
            if(canClose_marked)
            {
                callback_(callbackQuitMessage);
                return;
            }
        }
        // check whats happen to the minimize button
        // only set 'clicked' if pressed AND cursor is ON the button (marked == true)
        if(button.state == SDL_PRESSED && canMinimize_marked)
            canMinimize_clicked = true;
        else if(button.state == SDL_RELEASED)
        {
            canMinimize_clicked = false;
            // if mouse button is released ON the BUTTON (marked = true), then minimize or maximize the window
            if(canMinimize_marked)
            {
                if(minimized) // maximize now
                {
                    size_.y = static_cast<unsigned>(maximized_h);
                    minimized = false;
                } else // minimize now
                {
                    size_.y = global::bmpArray[WINDOW_UPPER_FRAME].h + global::bmpArray[WINDOW_CORNER_RECTANGLE].h;
                    minimized = true;
                }
            }
        }
        // check whats happen to the resize button
        // only set 'clicked' if pressed AND cursor is ON the button (marked == true)
        if(button.state == SDL_PRESSED && canResize_marked)
            canResize_clicked = true;
        else if(button.state == SDL_RELEASED)
            canResize_clicked = false;
    }

    // deliver mouse data to the content objects of the window (if mouse cursor is inside the window)
    if(!minimized && isPointInRect(button.x, button.y, Rect(getPos(), getSize())))
    {
        // IMPORTANT: we use the left upper corner of the window as (x,y)=(0,0), so we have to manipulate
        //           the motion-structure before give it to buttons, pictures....: x_absolute - x_window, y_absolute -
        //           y_window
        SDL_MouseButtonEvent relativeButton = button;
        relativeButton.x -= pos_.x;
        relativeButton.y -= pos_.y;
        CControlContainer::onMouseButton(relativeButton);
    }

    // A picture is only selected when the mouse button is released over it. Activating the tool of the window when the
    // button is pressed would show the frame around the previously selected picture until then.
    if(selectedPicture_ && button.state == SDL_PRESSED)
        return;

    // at least call the callback
    callback_(WINDOW_CLICKED_CALL);
    // Remember the tool that the callback activated, to know when the selected picture is framed
    if(const CMap* map = global::s2->getMapObj())
        selectedTool_ = getActiveTool(*map);
}

CWindow::ToolId CWindow::getActiveTool(const CMap& map)
{
    const int mode = map.getMode();
    const int toolMode = (mode == EDITOR_MODE_RESOURCE_REDUCE) ? EDITOR_MODE_RESOURCE_RAISE : mode;
    const bool usesContent2 = (mode == EDITOR_MODE_TREE || mode == EDITOR_MODE_LANDSCAPE);
    return {toolMode, map.getModeContent(), usesContent2 ? map.getModeContent2() : 0};
}

void CWindow::initToolPictures(int selectedParam, Extent cellSize)
{
    // Leave space for the frame around the selected picture
    const Position origin(getBorderSizes().left + 1, getBorderSizes().top + 1);
    for(const auto& picture : getPictures())
    {
        const Position center = picture->getPos() + picture->getSize() / 2;
        picture->setMouseArea(Rect(origin + (center - origin) / cellSize * cellSize, cellSize));
        if(picture->getClickedParam() == selectedParam)
            selectedPicture_ = picture.get();
    }
    selectedTool_ = getActiveTool(*global::s2->getMapObj());
}

void CWindow::drawSelection() const
{
    const CMap* map = global::s2->getMapObj();
    if(!selectedPicture_ || !map || getActiveTool(*map) != selectedTool_)
        return;

    // Thin frame around the area of the picture with the same colors as in the original editor
    constexpr unsigned colorLeftTop = 0xFFFFFF00;
    constexpr unsigned colorRightBottom = 0xFFFFDB14;
    const Rect& area = selectedPicture_->getMouseArea();
    const Rect frame(pos_ + area.getOrigin() - Position(1, 1), area.getSize() + Extent(2, 2));
    const Extent size = frame.getSize();
    drawRect(Rect(frame.left, frame.top, 1, size.y), colorLeftTop);
    drawRect(Rect(frame.right - 1, frame.top, 1, size.y), colorRightBottom);
    drawRect(Rect(frame.left, frame.top, size.x, 1), colorLeftTop);
    drawRect(Rect(frame.left, frame.bottom - 1, size.x, 1), colorRightBottom);
}

void CWindow::draw(Position /*parentOrigin*/)
{
    // 1. Background fill (tiled)
    if(getBackground() != WINDOW_NOTHING)
        getBmpTexture(getBackground()).drawTiled(getRect());

    // 2. Content (if not minimized) — clipped to the area inside frames
    if(!minimized)
    {
        const auto viewH = global::s2->viewSize.y;
        const auto& b = getBorderSizes();
        const auto contentOrigin = pos_ + Position(b.left, b.top);
        const auto contentSize = getSize() - getBorderSize();
        if(static_cast<int>(contentSize.x) > 0 && static_cast<int>(contentSize.y) > 0)
        {
            glEnable(GL_SCISSOR_TEST);
            glScissor(contentOrigin.x, viewH - (contentOrigin.y + static_cast<int>(contentSize.y)),
                      static_cast<int>(contentSize.x), static_cast<int>(contentSize.y));
            drawChildren(pos_);
            drawSelection();
            glDisable(GL_SCISSOR_TEST);
        }
    }

    // 3. Upper frame
    int upperframe;
    if(clicked)
        upperframe = WINDOW_UPPER_FRAME_CLICKED;
    else if(marked)
        upperframe = WINDOW_UPPER_FRAME_MARKED;
    else
        upperframe = WINDOW_UPPER_FRAME;

    // Draw upper frame tile across the top of the window
    {
        const Rect upperFrameRect(pos_, Extent(size_.x, getBmpTexture(upperframe).getSize().y));
        getBmpTexture(upperframe).drawTiled(upperFrameRect);
    }

    // 4. Title text
    if(title)
    {
        const int titleY = pos_.y
                           + (static_cast<int>(getBmpTexture(WINDOW_UPPER_FRAME).getSize().y)
                              - static_cast<int>(getFontHeight(FontSize::Small)))
                               / 2;
        CFont::draw(title, Position(pos_.x + static_cast<int>(size_.x) / 2, titleY), FontSize::Small, FontColor::Yellow,
                    FontAlign::Middle);
    }

    // 5. Lower frame (tiled across bottom)
    {
        const int lowerH = getBmpTexture(WINDOW_LOWER_FRAME).getSize().y;
        const Rect lowerFrameRect(Position(pos_.x, pos_.y + static_cast<int>(size_.y) - lowerH),
                                  Extent(size_.x, lowerH));
        getBmpTexture(WINDOW_LOWER_FRAME).drawTiled(lowerFrameRect);
    }

    // 6. Left frame (tiled down left side)
    {
        const Rect leftFrameRect(pos_, Extent(getBmpTexture(WINDOW_LEFT_FRAME).getSize().x, size_.y));
        getBmpTexture(WINDOW_LEFT_FRAME).drawTiled(leftFrameRect);
    }

    // 7. Right frame (tiled down right side)
    {
        const int rightW = getBmpTexture(WINDOW_RIGHT_FRAME).getSize().x;
        const Rect rightFrameRect(Position(pos_.x + static_cast<int>(size_.x) - rightW, pos_.y),
                                  Extent(rightW, size_.y));
        getBmpTexture(WINDOW_RIGHT_FRAME).drawTiled(rightFrameRect);
    }

    // 8. Corners
    {
        getBmpTexture(WINDOW_LEFT_UPPER_CORNER).draw(pos_);

        const int ruW = getBmpTexture(WINDOW_RIGHT_UPPER_CORNER).getSize().x;
        getBmpTexture(WINDOW_RIGHT_UPPER_CORNER).draw(pos_ + Position(static_cast<int>(size_.x) - ruW, 0));

        const int crW = getBmpTexture(WINDOW_CORNER_RECTANGLE).getSize().x;
        const int crH = getBmpTexture(WINDOW_CORNER_RECTANGLE).getSize().y;
        getBmpTexture(WINDOW_CORNER_RECTANGLE).draw(pos_ + Position(0, static_cast<int>(size_.y) - crH));
        getBmpTexture(WINDOW_CORNER_RECTANGLE).draw(pos_ + size_ - Position(crW, crH));
    }

    // 9. Close button
    if(canClose)
    {
        int closebutton;
        if(canClose_clicked)
            closebutton = WINDOW_BUTTON_CLOSE_CLICKED;
        else if(canClose_marked)
            closebutton = WINDOW_BUTTON_CLOSE_MARKED;
        else
            closebutton = WINDOW_BUTTON_CLOSE;
        getBmpTexture(closebutton).draw(pos_);
    }

    // 10. Minimize button
    if(canMinimize)
    {
        int minimizebutton;
        if(canMinimize_clicked)
            minimizebutton = WINDOW_BUTTON_MINIMIZE_CLICKED;
        else if(canMinimize_marked)
            minimizebutton = WINDOW_BUTTON_MINIMIZE_MARKED;
        else
            minimizebutton = WINDOW_BUTTON_MINIMIZE;
        getBmpTexture(minimizebutton)
          .draw(pos_ + Position(static_cast<int>(size_.x) - getBmpTexture(minimizebutton).getSize().x, 0));
    }

    // 11. Resize button
    if(canResize)
    {
        int resizebutton;
        if(canResize_clicked)
            resizebutton = WINDOW_BUTTON_RESIZE_CLICKED;
        else if(canResize_marked)
            resizebutton = WINDOW_BUTTON_RESIZE_MARKED;
        else
            resizebutton = WINDOW_BUTTON_RESIZE;
        getBmpTexture(resizebutton).draw(pos_ + size_ - getBmpTexture(resizebutton).getSize());
    }
}

void CWindow::setInactive()
{
    active = false;
    clicked = false;
    marked = false;

    for(auto& textfield : getTextFields())
    {
        textfield->setInactive();
    }
    // A release outside the window never reaches its pictures
    for(const auto& picture : getPictures())
        picture->cancelPress();
}
