// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CControlContainer.h"
#include <array>
#include <string>

class CMap;

enum class WindowPos
{
    Center
};

class CWindow : public CControlContainer
{
    friend class CDebug;

    // if active is false, the window will be render behind the active windows within the game loop
    bool active = true;

protected:
    Position pos_;
    Extent size_;

private:
    const char* title;
    bool marked = true;
    bool clicked = false;
    bool canMove;
    bool canClose;
    bool canClose_marked = false;
    bool canClose_clicked = false;
    bool canMinimize;
    bool canMinimize_marked = false;
    bool canMinimize_clicked = false;
    bool canResize;
    bool canResize_marked = false;
    bool canResize_clicked = false;
    bool minimized = false;
    bool moving = false;
    bool resizing = false;
    int priority = 0; // for register, blit, event
    void (*callback_)(int);
    int callbackQuitMessage;
    /// Mode and contents of the map editor that tell the tools of the menus apart. They do not exactly describe what a
    /// click on the map does: raising and reducing a resource give the same value, because Shift only switches the
    /// direction. The second content is only kept for trees and landscape objects, because the other modes ignore it.
    using ToolId = std::array<int, 3>;
    /// Tool of the map editor that belongs to the selected picture
    ToolId selectedTool_{};

    /// Return the tool that is currently active in the map editor
    static ToolId getActiveTool(const CMap& map);

    /// Draw a frame around the selected picture if its tool is currently used
    void drawSelection() const;

public:
    /// Draw the window (frame and children).
    void draw(Position parentOrigin) override;

    CWindow(void callback(int), int callbackQuitMessage, Position pos, Extent size, const char* title = nullptr,
            int color = WINDOW_GREEN1, Uint8 flags = 0);
    CWindow(void callback(int), int callbackQuitMessage, WindowPos pos, Extent size, const char* title = nullptr,
            int color = WINDOW_GREEN1, Uint8 flags = 0);
    static constexpr Extent defaultCellSize{34, 34};
    /// Let each picture react to the mouse in the whole cell of the tool menu grid that contains its center. This
    /// avoids gaps between small pictures. Each cell must contain only one picture.
    /// Also select the picture with the given parameter. Its tool must already be active.
    void initToolPictures(int selectedParam, Extent cellSize = defaultCellSize);
    // Access
    Position getPos() const { return pos_; }
    Extent getSize() const { return size_; }
    Rect getRect() const { return Rect(pos_, size_); }
    int getPriority() const { return priority; }
    void setPriority(int priority) { this->priority = priority; }
    void setTitle(const char* title);
    /// Return the thickness of the window frame on each edge
    static BorderSizes getFrameSizes();
    /// Move the window into the view, aligning it to the left/top edge on any axis where it is too large
    void moveIntoView();
    void onMouseMotion(const SDL_MouseMotionEvent& motion) final;
    void onMouseButton(const SDL_MouseButtonEvent& button) final;
    void onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos) final;
    void setActive()
    {
        active = true;
        marked = true;
    }
    void setInactive();
    bool isActive() const { return active; }
    bool isMoving() const { return moving; }
    bool isResizing() const { return resizing; }
    bool isMarked() const { return marked; }
    void setDirty() {}
    // we can not trust this information, cause if minimized is false, it is possible, that we still have the old
    // minimized surface bool isMinimized() { return minimized; }; we need an information if a input-element (textfield
    // etc.) is active to not deliver the input to other gui-element in the event system
    bool hasActiveInputElement();
    void setColor(int color);
    /// Add text centered horizontally in the window
    CFont* addCenteredText(std::string text, int y, FontSize fontsize, FontColor color = FontColor::Yellow);
};
