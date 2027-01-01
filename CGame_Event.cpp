// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CGame.h"
#include "CIO/CMenu.h"
#include "CIO/CWindow.h"
#include "CMap.h"
#include "CSurface.h"
#include "CollisionDetection.h"
#include "callbacks.h"
#include "globals.h"

void CGame::scaleMouseEvent(SDL_Event& event)
{
    if(windowSize_ == viewSize_)
        return;
    switch(event.type)
    {
        case SDL_MOUSEMOTION:
        {
            const Position pos = windowToView(Position(event.motion.x, event.motion.y));
            // Scale the motion itself, as the position stays the same while scrolling with a fixed cursor.
            // Keep the part smaller than a view unit for the next event, so slow movements aren't lost.
            mouseMotionRemainder_ += PointF(Position(event.motion.xrel, event.motion.yrel)) * viewSize_ / windowSize_;
            const Position movement(Position::Truncate, mouseMotionRemainder_);
            mouseMotionRemainder_ -= PointF(movement);
            event.motion.xrel = movement.x;
            event.motion.yrel = movement.y;
            event.motion.x = pos.x;
            event.motion.y = pos.y;
            break;
        }
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        {
            const Position pos = windowToView(Position(event.button.x, event.button.y));
            event.button.x = pos.x;
            event.button.y = pos.y;
            break;
        }
        default: break;
    }
}

namespace {
enum class ZoomDirection
{
    In,
    Out
};

/// Set the zoom and keep the map point under the cursor in place
void setZoom(CMap& mapObj, Position cursorPos, int width, int height, int increase)
{
    const Position vertex(mapObj.getVertexX(), mapObj.getVertexY());
    const PointF mousePos(cursorPos);
    const PointF oldVertexPos(mapObj.vertexScreenPos(vertex));
    const PointF oldTriSize(triangleWidth, triangleHeight);

    callback::PleaseWait(INITIALIZING_CALL);
    triangleWidth = width;
    triangleHeight = height;
    triangleIncrease = increase;
    bobMAP* myMap = mapObj.getMap();
    myMap->updateVertexCoords();
    CSurface::get_nodeVectors(*myMap);
    callback::PleaseWait(WINDOW_QUIT_MESSAGE);

    // The vertex under the cursor moves with the zoomed terrain height,
    // the distance from the cursor to that vertex grows or shrinks with the triangles.
    const PointF ratio = PointF(triangleWidth, triangleHeight) / oldTriSize;
    const PointF newPointPos = PointF(mapObj.vertexScreenPos(vertex)) + (mousePos - oldVertexPos) * ratio;
    DisplayRectangle dr = mapObj.getDisplayRect();
    dr.setOrigin(dr.getOrigin() + Position(newPointPos - mousePos));
    mapObj.setDisplayRect(dr);
}

/// Zoom one step in the given direction around the cursor, unless the zoom limit is reached
void tryZoom(ZoomDirection zoomDirection, CMap* mapObj, Position cursorPos)
{
    if(!mapObj || !mapObj->getMap())
        return;
    const int direction = (zoomDirection == ZoomDirection::In) ? 1 : -1;
    const int newInc = triangleIncrease + direction * ZOOM_STEP_INCREASE;
    if(newInc < ZOOM_INCREASE_MIN || newInc > ZOOM_INCREASE_MAX)
        return;
    setZoom(*mapObj, cursorPos, triangleWidth + direction * ZOOM_STEP_WIDTH,
            triangleHeight + direction * ZOOM_STEP_HEIGHT, newInc);
}

/// Go back to the default zoom around the cursor
void resetZoom(CMap* mapObj, Position cursorPos)
{
    if(!mapObj || !mapObj->getMap())
        return;
    setZoom(*mapObj, cursorPos, TRIANGLE_WIDTH_DEFAULT, TRIANGLE_HEIGHT_DEFAULT, TRIANGLE_INCREASE_DEFAULT);
}
} // namespace

bool CGame::isMapCursorFrozen() const
{
    return MapObj && MapObj->isActive() && MapObj->isCursorFrozen();
}

void CGame::useFrozenCursorPos(SDL_MouseButtonEvent& button) const
{
    if(isMapCursorFrozen())
    {
        button.x = Cursor.pos.x;
        button.y = Cursor.pos.y;
    }
}

CWindow* CGame::getWindowWithActiveTextfield() const
{
    CWindow* topmostWindow = nullptr;
    for(const auto& Window : Windows)
    {
        if(!Window->isWaste() && (!topmostWindow || Window->getPriority() > topmostWindow->getPriority()))
            topmostWindow = Window.get();
    }
    if(topmostWindow && topmostWindow->isMarked() && topmostWindow->hasActiveInputElement())
        return topmostWindow;
    return nullptr;
}

void CGame::EventHandling(SDL_Event* Event)
{
    scaleMouseEvent(*Event);

    switch(Event->type)
    {
        case SDL_KEYDOWN:
        {
            if(CWindow* window = getWindowWithActiveTextfield())
                window->onKey(Event->key);
            else
            {
                if(MapObj && MapObj->isActive())
                    MapObj->onKey(Event->key);

                for(auto& Menu : Menus)
                {
                    if(Menu->isActive() && !Menu->isWaste())
                        Menu->onKey(Event->key);
                }
            }

            switch(Event->key.keysym.sym)
            {
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    if(Event->key.keysym.mod & KMOD_ALT)
                    {
                        fullscreen_ = !fullscreen_;
                        applyDisplayMode();
                        SaveSettings();
                    }
                    break;

#ifdef _ADMINMODE
                case SDLK_F3: callback::debugger(INITIALIZING_CALL); break;
                case SDLK_F4: callback::viewer(INITIALIZING_CALL); break;
#endif
                // F5 - F7 is ZOOM, F5 = zoom in, F6 = normal view, F7 = zoom out
                case SDLK_F5: tryZoom(ZoomDirection::In, MapObj.get(), Cursor.pos); break;
                case SDLK_F6: resetZoom(MapObj.get(), Cursor.pos); break;
                case SDLK_F7: tryZoom(ZoomDirection::Out, MapObj.get(), Cursor.pos); break;

                default: break;
            }

            break;
        }

        case SDL_KEYUP:
        {
            // deliver keyboard data to map
            if(MapObj)
                MapObj->onKey(Event->key);

            break;
        }

        case SDL_TEXTINPUT:
        {
            if(CWindow* window = getWindowWithActiveTextfield())
                window->onTextInput(Event->text);
            else
            {
                for(auto& Menu : Menus)
                {
                    if(Menu->isActive() && !Menu->isWaste())
                        Menu->onTextInput(Event->text);
                }
            }

            break;
        }

        case SDL_MOUSEMOTION:
        {
            if(MapObj)
                MapObj->stopActionsOfReleasedButtons(Event->motion.state);
            // setup mouse cursor data (it stays at the start position while scrolling the map)
            if(!isMapCursorFrozen())
                Cursor.pos = Position(Event->motion.x, Event->motion.y);

            // Keep scrolling the map when the cursor moves over a window.
            if(MapObj && MapObj->isActive() && MapObj->isScrolling())
            {
                MapObj->onMouseMotion(Event->motion);
                break;
            }

            // NOTE: we will now deliver the data to menus, windows, map etc., sometimes we have to break the switch and
            // stop
            //      delivering earlier, for doing this we make use of a variable showing us the deliver status
            bool delivered = false;
            // now we walk through the windows and find out, if cursor is on one of these (ordered by priority)
            // we have to change the prioritys of the windows (for rendering), so find the highest one
            int highestPriority = 0;
            for(auto& Window : Windows)
            {
                if(Window->getPriority() > highestPriority)
                    highestPriority = Window->getPriority();
            }

            for(int actualPriority = highestPriority; actualPriority >= 0; actualPriority--)
            {
                for(auto& Window : Windows)
                {
                    if(!Window->isWaste() && Window->getPriority() == actualPriority)
                    {
                        // is the cursor INSIDE the window or does the user move or resize the window?
                        if(isPointInRect(Event->motion.x, Event->motion.y, Rect(Window->getPos(), Window->getSize()))
                           || Window->isMoving() || Window->isResizing())
                        {
                            Window->onMouseMotion(Event->motion);
                            delivered = true;
                            break;
                        }
                    }
                }
                if(delivered)
                    break;
            }
            // if mouse data has been delivered, stop delivering anymore
            if(delivered)
                break;

            // deliver mouse motion data to map if active
            if(MapObj && MapObj->isActive())
            {
                MapObj->onMouseMotion(Event->motion);
                // data has been delivered to map, so no menu is in the foreground --> stop delivering
                break;
            }

            // deliver mouse motion data to active menus
            for(auto& Menu : Menus)
            {
                if(Menu->isActive() && !Menu->isWaste())
                {
                    Menu->onMouseMotion(Event->motion);
                    break;
                }
            }

            break;
        }

        case SDL_MOUSEBUTTONDOWN:
        {
            useFrozenCursorPos(Event->button);
            // setup mouse cursor data
            Cursor.clicked = true;
            Cursor.button.left = false;
            Cursor.button.right = false;
            if(Event->button.button == SDL_BUTTON_LEFT)
                Cursor.button.left = true;
            else if(Event->button.button == SDL_BUTTON_RIGHT)
                Cursor.button.right = true;

            // clicking a mouse button will close the S2 loading screen if it is shown
            if(showLoadScreen)
            {
                showLoadScreen = false;
                // prevent pressing another object "behind" the loading screen
                break;
            }

            // NOTE: we will now deliver the data to menus, windows, map etc., sometimes we have to break the switch and
            // stop
            //      delivering earlier, for doing this we make use of a variable showing us the deliver status
            bool delivered = false;
            // now we walk through the windows and find out, if cursor is on one of these (ordered by priority)
            // we have to change the prioritys of the windows (for rendering), so find the highest one
            int highestPriority = 0;
            for(auto& Window : Windows)
            {
                if(Window->getPriority() > highestPriority)
                    highestPriority = Window->getPriority();
            }

            for(int actualPriority = highestPriority; actualPriority >= 0; actualPriority--)
            {
                for(auto& Window : Windows)
                {
                    if(!Window->isWaste() && Window->getPriority() == actualPriority)
                    {
                        // is the cursor INSIDE the window?
                        if(isPointInRect(Event->button.x, Event->button.y, Rect(Window->getPos(), Window->getSize())))
                        {
                            Window->setActive();
                            Window->setPriority(highestPriority + 1);
                            Window->onMouseButton(Event->button);
                            delivered = true;
                            break;
                        } else if(Window->isActive())
                            Window->setInactive();
                    }
                }
                if(delivered)
                    break;
            }
            // if mouse data has been deliverd, stop delivering anymore
            if(delivered)
                break;

            // deliver mouse button data to map if active
            if(MapObj && MapObj->isActive())
            {
                MapObj->onMouseButton(Event->button);
                // data has been delivered to map, so no menu is in the foreground --> stop delivering
                break;
            }

            // deliver mouse button data to active menus
            for(auto& Menu : Menus)
            {
                if(Menu->isActive() && !Menu->isWaste())
                    Menu->onMouseButton(Event->button);
            }

            break;
        }

        case SDL_MOUSEBUTTONUP:
        {
            useFrozenCursorPos(Event->button);
            // setup mouse cursor data
            Cursor.clicked = false;

            // NOTE: we will now deliver the data to menus, windows, map etc., sometimes we have to break the switch and
            // stop
            //      delivering earlier, for doing this we make use of a variable showing us the deliver status
            bool delivered = false;
            // now we walk through the windows and find out, if cursor is on one of these (ordered by priority)
            // we have to change the prioritys of the windows (for rendering), so find the highest one
            int highestPriority = 0;
            for(auto& Window : Windows)
            {
                if(Window->getPriority() > highestPriority)
                    highestPriority = Window->getPriority();
            }

            for(int actualPriority = highestPriority; actualPriority >= 0; actualPriority--)
            {
                for(auto& Window : Windows)
                {
                    if(!Window->isWaste() && Window->getPriority() == actualPriority)
                    {
                        // is the cursor INSIDE the window?
                        if(isPointInRect(Event->button.x, Event->button.y, Rect(Window->getPos(), Window->getSize())))
                        {
                            Window->onMouseButton(Event->button);
                            delivered = true;
                            break;
                        }
                    }
                }
                if(delivered)
                    break;
            }
            // The map needs the release even over a window, otherwise it would keep scrolling or modifying the vertices
            if(MapObj && MapObj->isActive())
            {
                MapObj->onMouseButton(Event->button);
                // data has been delivered to map, so no menu is in the foreground --> stop delivering
                break;
            }

            if(delivered)
                break;

            // deliver mouse button data to active menus
            for(auto& Menu : Menus)
            {
                if(Menu->isActive() && !Menu->isWaste())
                    Menu->onMouseButton(Event->button);
            }
            break;
        }

        case SDL_MOUSEWHEEL:
        {
            CWindow* wndAtCursor = nullptr;
            for(auto& Window : Windows)
            {
                if(!Window->isWaste() && isPointInRect(Cursor.pos, Window->getRect())
                   && (!wndAtCursor || Window->getPriority() > wndAtCursor->getPriority()))
                    wndAtCursor = Window.get();
            }
            if(wndAtCursor)
            {
                // Positions of the controls are relative to the window
                wndAtCursor->onMouseWheel(Event->wheel, Cursor.pos - wndAtCursor->getPos());
                break;
            }
            // Zoom the map if active
            if(MapObj && MapObj->isActive())
            {
                int y = Event->wheel.y;
                if(Event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                    y = -y;
                if(y == 0)
                    break;

                tryZoom((y > 0) ? ZoomDirection::In : ZoomDirection::Out, MapObj.get(), Cursor.pos);
                break;
            }
            for(auto& Menu : Menus)
            {
                if(Menu->isActive() && !Menu->isWaste())
                    Menu->onMouseWheel(Event->wheel, Cursor.pos);
            }
            break;
        }

        case SDL_WINDOWEVENT:
        {
            switch(Event->window.event)
            {
                // Stop scrolling/modifying, since the buttons may be released in another window (e.g. after Alt+Tab)
                case SDL_WINDOWEVENT_FOCUS_LOST:
                    Cursor.clicked = false;
                    if(MapObj)
                    {
                        MapObj->stopScrolling();
                        MapObj->stopModifying();
                    }
                    break;
                case SDL_WINDOWEVENT_SIZE_CHANGED: // Also sent if only the display scaling changed
                // The maximized state may change without a new size
                case SDL_WINDOWEVENT_MAXIMIZED:
                case SDL_WINDOWEVENT_RESTORED:
                // When a minimized window is restored on Windows, the size in pixels may only be correct at this event
                case SDL_WINDOWEVENT_EXPOSED: syncWindowState(); break;
                default: break;
            }
            break;
        }

        case SDL_QUIT: Running = false; break;

        default: break;
    }
}
