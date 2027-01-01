// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CGame.h"
#include "CIO/CFile.h"
#include "CIO/CFont.h"
#include "CIO/CMenu.h"
#include "CIO/CWindow.h"
#include "CMap.h"
#include "RttrConfig.h"
#include "callbacks.h"
#include "globals.h"
#include "helpers/containerUtils.h"
#include "helpers/mathFuncs.h"
#include "lua/GameDataLoader.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#ifdef _WIN32
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>
#endif

namespace {
/// Smallest window (in points) or fullscreen resolution in which all buttons of the menus are reachable
constexpr Extent minWindowSize{640, 480};
/// Share of the usable display size for windows that would be too large, leaving room for title bar and borders
constexpr unsigned reducedWindowPercent = 80;
/// A GUI scale above 100% is reduced until the view has at least this size, so there is enough space for the menus
constexpr Extent minScaledViewSize{800, 600};
} // namespace

bool CGame::CreateWindowAndGLContext()
{
    if(window_)
        return false;

    Extent minSize = minWindowSize;
    SDL_Rect usableArea;
    if(SDL_GetDisplayUsableBounds(0, &usableArea) == 0)
    {
        const Extent usableSize(usableArea.w, usableArea.h);
        const Extent reducedSize = usableSize * reducedWindowPercent / 100u;
        // The usual minimum may be too large for a small display
        minSize = elMin(minSize, reducedSize);
        // A window that doesn't fit the display opens maximized and can be restored to a size that fits
        if(normalWindowSize_.x > usableSize.x || normalWindowSize_.y > usableSize.y)
        {
            maximized_ = true;
            normalWindowSize_ = elMin(normalWindowSize_, reducedSize);
        }
    }
    normalWindowSize_ = elMax(normalWindowSize_, minSize);

    window_.reset(SDL_CreateWindow(
      "Return to the Roots Map editor [BETA]", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, normalWindowSize_.x,
      normalWindowSize_.y, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI));
    if(!window_)
        return false;
    SDL_SetWindowMinimumSize(window_.get(), minSize.x, minSize.y);

    glContext_ = SDL_GL_CreateContext(window_.get());
    if(!glContext_ || !gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress))
        return false;

    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0, 0, 0, 1);

    SDL_ShowWindow(window_.get());
    if(maximized_)
        SDL_MaximizeWindow(window_.get());

    applyDisplayMode();

    SetAppIcon();

    return true;
}

void CGame::setDisplayOptions(bool fullscreen, std::optional<Extent> fullscreenResolution,
                              std::optional<unsigned> guiScalePercent)
{
    // Only switch the display mode when it actually changes, to avoid display flicker
    const bool displayModeChanged =
      fullscreen != fullscreen_ || (fullscreen && fullscreenResolution != fullscreenResolution_);
    fullscreen_ = fullscreen;
    fullscreenResolution_ = fullscreenResolution;
    guiScalePercent_ = guiScalePercent;
    if(displayModeChanged)
        applyDisplayMode();
    else
        syncWindowState();
}

void CGame::applyDisplayMode()
{
    // SDL 2 may keep the old window size if the resolution changes in fullscreen, so leave fullscreen first,
    // see https://github.com/libsdl-org/SDL/issues/8544
    const Uint32 oldFullscreenFlag = SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if(oldFullscreenFlag != 0)
        SDL_SetWindowFullscreen(window_.get(), 0);

    Uint32 fullscreenFlag = fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
    // The display may not support the stored resolution, e.g. after connecting another one
    if(fullscreen_ && fullscreenResolution_
       && helpers::contains(getSupportedFullscreenResolutions(), *fullscreenResolution_))
    {
        SDL_DisplayMode wantedMode{}, mode;
        wantedMode.w = static_cast<int>(fullscreenResolution_->x);
        wantedMode.h = static_cast<int>(fullscreenResolution_->y);
        if(SDL_GetClosestDisplayMode(SDL_GetWindowDisplayIndex(window_.get()), &wantedMode, &mode)
           && SDL_SetWindowDisplayMode(window_.get(), &mode) == 0)
        {
            fullscreenFlag = SDL_WINDOW_FULLSCREEN;
#ifdef _WIN32
            // A maximized window would lose its normal size, so it is only maximized again after leaving fullscreen.
            // Fixed in SDL 3: https://github.com/libsdl-org/SDL/issues/12006
            SDL_RestoreWindow(window_.get());
#endif
        }
    }
#ifdef _WIN32
    // SDL 2 sometimes mistakes the fullscreen resolution for the one of the desktop and doesn't restore the display.
    // Restoring it right before changing to another resolution would only cause this mistake.
    // Fixed in SDL 3: https://github.com/libsdl-org/SDL/issues/12441
    if(oldFullscreenFlag == SDL_WINDOW_FULLSCREEN && fullscreenFlag != SDL_WINDOW_FULLSCREEN)
    {
        // Windows may move the window when the display is restored, which only happens while handling its messages
        Position windowPos;
        SDL_GetWindowPosition(window_.get(), &windowPos.x, &windowPos.y);
        ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr);
        SDL_PumpEvents();
        SDL_SetWindowPosition(window_.get(), windowPos.x, windowPos.y);
    }
#endif
    if(SDL_SetWindowFullscreen(window_.get(), fullscreenFlag) != 0)
        std::cerr << "SDL_SetWindowFullscreen failed: " << SDL_GetError() << std::endl;
    if(!fullscreen_)
    {
        // On X11, the size of the window may get lost if the resolution was changed in fullscreen
        if(!maximized_)
            SDL_SetWindowSize(window_.get(), normalWindowSize_.x, normalWindowSize_.y);
        else
            SDL_MaximizeWindow(window_.get());
    }
    syncWindowState();
}

std::vector<Extent> CGame::getSupportedFullscreenResolutions() const
{
    std::vector<Extent> resolutions;
    const int displayIndex = SDL_GetWindowDisplayIndex(window_.get());
    const int numModes = SDL_GetNumDisplayModes(displayIndex);
    for(int i = 0; i < numModes; i++)
    {
        SDL_DisplayMode mode;
        if(SDL_GetDisplayMode(displayIndex, i, &mode) != 0)
            continue;
        const Extent resolution(mode.w, mode.h);
        // Skip modes that differ only in refresh rate or pixel format
        if(resolution.x >= minWindowSize.x && resolution.y >= minWindowSize.y
           && !helpers::contains(resolutions, resolution))
            resolutions.push_back(resolution);
    }
    return resolutions;
}

void CGame::setGLViewport() // NOLINT(readability-make-member-function-const)
{
    glViewport(0, 0, drawableSize_.x, drawableSize_.y);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, viewSize_.x, viewSize_.y, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

Position CGame::windowToView(Position pos) const
{
    const auto viewPos = Point<double>(pos) * viewSize_ / windowSize_;
    return Position(static_cast<int>(std::floor(viewPos.x)), static_cast<int>(std::floor(viewPos.y)));
}

Position CGame::viewToWindow(Position pos) const
{
    // Round up, so converting a position from windowToView to window coordinates and back doesn't change it
    const auto windowPos = Point<double>(pos) * windowSize_ / viewSize_;
    const Position roundedPos(static_cast<int>(std::ceil(windowPos.x)), static_cast<int>(std::ceil(windowPos.y)));
    // The position may be outside of the window, e.g. if the window became smaller after storing it
    return elMin(elMax(roundedPos, Position(0, 0)), Position(windowSize_) - Position(1, 1));
}

Rect CGame::viewToGL(const Rect& rect) const
{
    const auto topLeft = Point<double>(rect.getOrigin()) * drawableSize_ / viewSize_;
    const auto bottomRight = Point<double>(rect.getEndPt()) * drawableSize_ / viewSize_;
    const auto left = static_cast<int>(std::floor(topLeft.x));
    const auto top = static_cast<int>(std::floor(topLeft.y));
    const auto right = static_cast<int>(std::ceil(bottomRight.x));
    const auto bottom = static_cast<int>(std::ceil(bottomRight.y));
    // OpenGL counts from the bottom
    return Rect(Position(left, static_cast<int>(drawableSize_.y) - bottom), Extent(right - left, bottom - top));
}

void CGame::syncWindowState()
{
    int width = 0, height = 0;
    SDL_GetWindowSize(window_.get(), &width, &height);
    int pixelWidth = 0, pixelHeight = 0;
    SDL_GL_GetDrawableSize(window_.get(), &pixelWidth, &pixelHeight);
    // The size can be 0 while the window is minimized
    if(width <= 0 || height <= 0 || pixelWidth <= 0 || pixelHeight <= 0)
        return;
    drawableSize_ = Extent(pixelWidth, pixelHeight);
    windowSize_ = Extent(width, height);

    const auto windowFlags = SDL_GetWindowFlags(window_.get());
    // The system can also toggle fullscreen, e.g. with a desktop shortcut
    fullscreen_ = (windowFlags & SDL_WINDOW_FULLSCREEN) != 0;
    if(!fullscreen_)
    {
        // Remember the size and maximized state for the next start
        maximized_ = (windowFlags & SDL_WINDOW_MAXIMIZED) != 0;
        if(!maximized_)
            normalWindowSize_ = windowSize_;
    }

    const Extent maxScalePercentPerAxis = drawableSize_ * 100u / minScaledViewSize;
    const auto maxScalePercent =
      std::max(minGuiScalePercent, std::min(maxScalePercentPerAxis.x, maxScalePercentPerAxis.y));
    const auto displayScalePercent = helpers::iround<unsigned>(pixelWidth * 100.f / width);
    const auto wantedScalePercent = guiScalePercent_.value_or(displayScalePercent);
    const auto scalePercent = std::clamp(wantedScalePercent, minGuiScalePercent, maxScalePercent);
    viewSize_ = Extent(drawableSize_ * 100.f / scalePercent);
    // The view position of the cursor can change with the window or the scale, even if the mouse doesn't move
    if(!isMapCursorFrozen())
    {
        Position mousePos;
        SDL_GetMouseState(&mousePos.x, &mousePos.y);
        Cursor.pos = windowToView(mousePos);
    }

    setGLViewport();
    for(const auto& window : Windows)
        window->moveIntoView();
}

bool CGame::Init()
{
    std::cout << "Return to the Roots Map editor\n";

    SDL_ShowCursor(SDL_DISABLE);
    // Scrolling the map uses the relative mouse mode. With this hint SDL moves the cursor back after every movement.
    // Without it, SDL reads the raw mouse input on Windows and X11, which ignores the mouse speed set in the system, so
    // the map scrolls too slowly.
    // On Wayland, SDL can't move the cursor, so scrolling would stop at the edge of the window.
    if(SDL_GetCurrentVideoDriver() != std::string_view("wayland"))
        SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, "1");

    std::cout << "Create Window...";
    if(!CreateWindowAndGLContext())
    {
        std::cout << "failure";
        return false;
    }
    CFile::init();

    /*NOTE: its important to load a palette at first,
     *      otherwise all images will be black (in exception of the LBM-Files, they have their own palette).
     *      if its necessary to load pictures from a
     *      specified file with a special palette, so
     *      load this palette from a file and set
     *      CFile::setPalToLastLoaded()
     *      and after loading the images set
     *      CFile::setPalToNextEmpty() (--> palette loaded next)
     */

    // load some pictures (after all the splash-screens)
    // at first GFX/PICS/SETUP997.LBM, cause this is the S2-loading picture
    std::cout << "\nLoading file: GFX/PICS/SETUP997.LBM...";
    if(!CFile::open_file(global::gameDataFilePath / "GFX/PICS/SETUP997.LBM", LBM))
    {
        std::cout << "failure";
        // if SETUP997.LBM doesn't exist, it's probably settlers2+mission cd and there we have SETUP998.LBM instead
        std::cout << "\nTry to load file: GFX/PICS/SETUP998.LBM instead...";
        if(!CFile::open_file(global::gameDataFilePath / "GFX/PICS/SETUP998.LBM", LBM))
        {
            std::cout << "failure";
            return false;
        }
    }

    // Create texture for splash background
    splashBg_.load(global::bmpArray[SPLASHSCREEN_LOADING_S2SCREEN].surface.get(), true);

    // std::cout << "\nShow loading screen...";
    showLoadScreen = true;
    glClear(GL_COLOR_BUFFER_BIT);
    splashBg_.draw(Rect(0, 0, viewSize_.x, viewSize_.y));
    SDL_GL_SwapWindow(window_.get());

    GameDataLoader gdLoader(global::worldDesc);
    if(!gdLoader.load())
    {
        std::cerr << "Failed to load game data!" << std::endl;
        return false;
    }

    // continue loading pictures
    for(const std::string file :
        {"GFX/PICS/SETUP000.LBM", "GFX/PICS/SETUP010.LBM", "GFX/PICS/SETUP011.LBM", "GFX/PICS/SETUP012.LBM",
         "GFX/PICS/SETUP013.LBM", "GFX/PICS/SETUP014.LBM", "GFX/PICS/SETUP015.LBM"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LBM))
        {
            std::cout << "failure";
            // if it doesn't exist, it's probably settlers2+missioncd and we simply load SETUP010.LBM instead
            std::cout << "\nLoading file: GFX/PICS/SETUP010.LBM instead...";
            if(!CFile::open_file(global::gameDataFilePath / "GFX/PICS/SETUP010.LBM", LBM))
            {
                std::cout << "failure";
                return false;
            }
        }
    }

    for(const std::string file :
        {"GFX/PICS/SETUP666.LBM", "GFX/PICS/SETUP667.LBM", "GFX/PICS/SETUP801.LBM", "GFX/PICS/SETUP802.LBM",
         "GFX/PICS/SETUP803.LBM", "GFX/PICS/SETUP804.LBM", "GFX/PICS/SETUP805.LBM", "GFX/PICS/SETUP806.LBM",
         "GFX/PICS/SETUP810.LBM", "GFX/PICS/SETUP811.LBM", "GFX/PICS/SETUP895.LBM", "GFX/PICS/SETUP896.LBM"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LBM))
        {
            std::cout << "failure";
            return false;
        }
    }

    for(const std::string file : {"GFX/PICS/SETUP897.LBM", "GFX/PICS/SETUP898.LBM"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LBM))
        {
            std::cout << "failure";
            // if it doesn't exist, it's probably settlers2+missioncd and we simply load SETUP896.LBM instead
            std::cout << "\nLoading file: GFX/PICS/SETUP896.LBM instead...";
            if(!CFile::open_file(global::gameDataFilePath / "GFX/PICS/SETUP896.LBM", LBM))
            {
                std::cout << "failure";
                return false;
            }
        }
    }

    for(const std::string file :
        {"GFX/PICS/SETUP899.LBM", "GFX/PICS/SETUP990.LBM", "GFX/PICS/WORLD.LBM", "GFX/PICS/WORLDMSK.LBM"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LBM))
        {
            std::cout << "failure";
            return false;
        }
    }

    // load gouraud data
    for(const std::string file : {"DATA/TEXTURES/GOU5.DAT", "DATA/TEXTURES/GOU6.DAT", "DATA/TEXTURES/GOU7.DAT"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, GOU))
        {
            std::cout << "failure";
            return false;
        }
    }

    // load only the palette at this time from editres.idx
    std::cout << "\nLoading palette from file: DATA/EDITRES.IDX...";
    if(!CFile::open_file(global::gameDataFilePath / "DATA/EDITRES.IDX", IDX, true))
    {
        std::cout << "failure";
        return false;
    }
    // set the right palette
    CFile::setPalToLastLoaded();
    std::cout << "\nLoading file: DATA/EDITRES.IDX...";
    if(!CFile::open_file(global::gameDataFilePath / "DATA/EDITRES.IDX", IDX))
    {
        std::cout << "failure";
        return false;
    }
    // set back palette
    CFile::setPalToNextEmpty();
    std::cout << "\nLoading RTTR fonts...";
    if(!CFont::loadFonts())
    {
        std::cout << "failure";
        return false;
    }
    // load only the palette at this time from editio.idx
    std::cout << "\nLoading palette from file: DATA/IO/EDITIO.IDX...";
    if(!CFile::open_file(global::gameDataFilePath / "DATA/IO/EDITIO.IDX", IDX, true))
    {
        std::cout << "failure";
        return false;
    }
    // set the right palette
    CFile::setPalToLastLoaded();
    std::cout << "\nLoading file: DATA/IO/EDITIO.IDX...";
    if(!CFile::open_file(global::gameDataFilePath / "DATA/IO/EDITIO.IDX", IDX))
    {
        std::cout << "failure";
        return false;
    }
    // set back palette
    CFile::setPalToNextEmpty();
    std::cout << "\nLoading file: DATA/EDITBOB.LST...";
    if(!CFile::open_file(global::gameDataFilePath / "DATA/EDITBOB.LST", LST))
    {
        std::cout << "failure";
        return false;
    }

    // texture tilesets
    for(const std::string file : {"GFX/TEXTURES/TEX5.LBM", "GFX/TEXTURES/TEX6.LBM", "GFX/TEXTURES/TEX7.LBM"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LBM))
        {
            std::cout << "failure";
            return false;
        }
    }

    /*
    std::cout << "\nLoading palette from file: GFX/PALETTE/PAL5.BBM...";
    if ( !CFile::open_file(global::gameDataFilePath / "GFX/PALETTE/PAL5.BBM", BBM, true) )
    {
        std::cout << "failure";
        return false;
    }
    */

    // EVERY MISSION-FILE SHOULD BE LOADED SEPARATLY IF THE SPECIFIED MISSION GOES ON -- SO THIS IS TEMPORARY
    for(const std::string file : {"DATA/MIS0BOBS.LST", "DATA/MIS1BOBS.LST", "DATA/MIS2BOBS.LST", "DATA/MIS3BOBS.LST",
                                  "DATA/MIS4BOBS.LST", "DATA/MIS5BOBS.LST"})
    {
        std::cout << "\nLoading file: " << file << "...";
        if(!CFile::open_file(global::gameDataFilePath / file, LST))
        {
            std::cout << "failure";
            return false;
        }
    }

    // Load the "not removable" icon
    const boost::filesystem::path notRemovableFile = RTTRCONFIG.expandPath("<RTTR_RTTR>/editor/not_removable.bmp");
    std::cout << "\nLoading file: " << notRemovableFile.string() << "...";
    bobBMP& notRemovable = global::bmpArray[PICTURE_NOT_REMOVABLE];
    notRemovable.surface.reset(SDL_LoadBMP(notRemovableFile.string().c_str()));
    if(notRemovable.surface)
    {
        // Color 0 is transparent
        SDL_SetColorKey(notRemovable.surface.get(), SDL_TRUE, 0);
        notRemovable.w = notRemovable.surface->w;
        notRemovable.h = notRemovable.surface->h;
    } else
        std::cout << "failure";

    // create the mainmenu
    callback::mainmenu(INITIALIZING_CALL);

    // Create textures for cursor
    cursor_.load(global::bmpArray[CURSOR].surface.get());
    cursorClicked_.load(global::bmpArray[CURSOR_CLICKED].surface.get());
    cross_.load(global::bmpArray[CROSS].surface.get());

    return true;
}
