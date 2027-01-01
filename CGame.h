// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SdlSurface.h"
#include "Texture.h"
#include <boost/filesystem/path.hpp>
#include <Point.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CWindow;
class CMap;
class CMenu;
struct bobMAP;

namespace boost::program_options {
class variables_map;
}

class CGame
{
    friend class CDebug;

public:
    /// Scroll the map by dragging it with the cursor instead of keeping the cursor in place
    bool dragScrolling = false;

    bool Running;
    bool showLoadScreen;
    SDL_GLContext glContext_ = nullptr;
    SdlWindow window_;

private:
#ifdef _ADMINMODE
    // some debugging variables
    unsigned long int FrameCounter = 0;
#endif
    // milliseconds for SDL_Delay()
    Uint32 msWait = 0;
    Uint32 framesPassedSinceLastFps = 0;
    Uint32 lastFpsTick = 0;
    std::string lastFps;

    Uint32 lastFrameTime = 0;
    /// Size of the view in which everything is drawn: drawable size in pixels divided by the effective GUI scale
    Extent viewSize_;
    /// Size of the window in points while it is neither maximized nor fullscreen
    Extent normalWindowSize_;
    bool maximized_ = false;
    bool fullscreen_;
    /// Unset = desktop resolution
    std::optional<Extent> fullscreenResolution_;
    /// GUI scale in percent, unset = Auto (use the display scaling)
    std::optional<unsigned> guiScalePercent_;
    Extent windowSize_;                  ///< Current size of the window in points
    Extent drawableSize_ = Extent{0, 0}; ///< Current size of the GL drawable in pixels
    static constexpr unsigned minGuiScalePercent = 100;

    // Textures for splash screen and cursor
    Texture splashBg_;
    Texture cursor_;
    Texture cursorClicked_;
    Texture cross_;
    Texture mapTex_; ///< Texture for the map/terrain (Surf_Map may be 8-bit)

    // structure for mouse cursor
    struct
    {
        Position pos = {0, 0};
        bool clicked = false;
        struct
        {
            bool left = false;
            bool right = false;
        } button;
    } Cursor;

    // Object for Menu Screens
    std::vector<std::unique_ptr<CMenu>> Menus;
    // Object for Windows
    std::vector<std::unique_ptr<CWindow>> Windows;
    // Object for Callbacks
    std::vector<void (*)(int)> Callbacks;
    // Object for the Map
    std::unique_ptr<CMap> MapObj;
    /// Fractional mouse motion (in view units) carried over to the next motion event
    PointF mouseMotionRemainder_ = PointF(0, 0);

    void SetAppIcon();
    void setGLViewport();
    /// Apply the window/fullscreen mode and fullscreen resolution, then sync the window state
    void applyDisplayMode();
    /// Read window size and state from SDL and update the view, cursor and tool windows
    void syncWindowState();
    /// Convert the mouse position and motion of the event from points to view units
    void scaleMouseEvent(SDL_Event& event);
    bool CreateWindowAndGLContext();
    bool isMapCursorFrozen() const;
    /// The position of button events may differ slightly from the frozen cursor
    void useFrozenCursorPos(SDL_MouseButtonEvent& button) const;
    /// Return the topmost window if it is marked and one of its text fields is active, or nullptr
    CWindow* getWindowWithActiveTextfield() const;

public:
    Extent getViewSize() const { return viewSize_; }
    bool isFullscreen() const { return fullscreen_; }
    std::optional<Extent> getFullscreenResolution() const { return fullscreenResolution_; }
    std::optional<unsigned> getGuiScalePercent() const { return guiScalePercent_; }
    /// Update and apply the display options (unset resolution = desktop, unset GUI scale = Auto)
    void setDisplayOptions(bool fullscreen, std::optional<Extent> fullscreenResolution,
                           std::optional<unsigned> guiScalePercent);
    /// Resolutions supported by the window's display that are large enough for the menus
    std::vector<Extent> getSupportedFullscreenResolutions() const;

    void LoadSettings();
    /// Replace the loaded settings by the options given on the command line
    void overrideSettings(const boost::program_options::variables_map& programOptions);
    void SaveSettings() const;

    CGame(Extent normalWindowSize, bool fullscreen);
    ~CGame();

    int Execute();

    bool Init();

    void EventHandling(SDL_Event* Event);

    void GameLoop();

    void Render();

    void RenderPresent();

    CMenu* RegisterMenu(std::unique_ptr<CMenu> Menu);
    bool UnregisterMenu(CMenu* Menu);
    CWindow* RegisterWindow(std::unique_ptr<CWindow> Window);
    bool UnregisterWindow(CWindow* Window);
    void RegisterCallback(void (*callback)(int));
    bool UnregisterCallback(void (*callback)(int));
    void setMapObj(std::unique_ptr<CMap> MapObj);
    CMap* getMapObj();
    void delMapObj();
    void enterEditor(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath = {});

    /// Convert window coordinates (points) to view coordinates
    Position windowToView(Position pos) const;
    /// Convert view coordinates to window coordinates (points), clamped to the window
    Position viewToWindow(Position pos) const;
    /// Convert an area of the view to pixels of the GL drawable, rounded outward.
    /// OpenGL counts from the bottom, so top is the lower edge.
    Rect viewToGL(const Rect& rect) const;
};
