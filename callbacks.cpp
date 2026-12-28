// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "callbacks.h"
#include "CDebug.h"
#include "CGame.h"
#include "CIO/CButton.h"
#include "CIO/CFile.h"
#include "CIO/CFont.h"
#include "CIO/CMenu.h"
#include "CIO/CMinimapWindow.h"
#include "CIO/CPicture.h"
#include "CIO/CSelectBox.h"
#include "CIO/CTextfield.h"
#include "CIO/CWindow.h"
#include "CMap.h"
#include "CSurface.h"
#include "CollisionDetection.h"
#include "globals.h"
#include "helpers/MaxEnumValue.h"
#include "helpers/format.hpp"
#include "s25util/fileFuncs.h"
#include "s25util/strAlgos.h"
#include "s25util/utf8.h"
#include <glad/glad.h>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <cctype>
#include <map>
#include <numeric>
#include <set>

namespace bfs = boost::filesystem;

/// Base for the parameters of clicks on the picture of a tool: The id of the tool (its number in its menu or its
/// object type in the map format) plus this base is sent to the menu callback. This keeps the parameters of the
/// pictures apart from the fixed window parameters
constexpr int PIC_TOOL_BASE = 0x100;

// Convert a real ID to a ID/param of a tool icon
static constexpr int pictureId(unsigned realIdx)
{
    return PIC_TOOL_BASE + realIdx;
}
// Convert a real ID to a ID/param of a tool icon
static constexpr int pictureId(LandscapeObject object)
{
    return pictureId(static_cast<int>(object));
}

/// Convert a picture ID back to its real ID,
/// purposely yielding a large value for values outside the range
static constexpr unsigned pictureIdToId(int picId)
{
    return static_cast<unsigned>(picId >= PIC_TOOL_BASE ? picId - PIC_TOOL_BASE : -1);
}

void callback::PleaseWait(int Param)
{
    // NOTE: This "Please wait"-window is shown until the PleaseWait-callback is called with 'WINDOW_QUIT_MESSAGE'.
    //      The window will be registered by the game. To do it the other way (create and then let it automatically
    //      destroy by the gameloop), you don't need to register the window, but register the callback.

    static CWindow* WNDWait;

    enum
    {
        WINDOWQUIT
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDWait)
                break;
            WNDWait = global::s2->RegisterWindow(
              std::make_unique<CWindow>(PleaseWait, WINDOWQUIT, WindowPos::Center, Extent(212, 70), "Please wait"));
            // we don't register this window cause we will destroy it manually if we need
            // global::s2->RegisterCallback(PleaseWait);

            WNDWait->addText("Please wait ...", Position(10, 10), FontSize::Large);
            // we need to render this window NOW, cause the render loop will do it too late (when the operation
            // is done and we don't need the "Please wait"-window anymore)
            glClear(GL_COLOR_BUFFER_BIT);
            WNDWait->draw(Position(0, 0));
            global::s2->RenderPresent();
            break;

        case CALL_FROM_GAMELOOP: // This window gives a "Please Wait"-string, so it is shown while there is an intensive
                                 // operation
            // during ONE gameloop. Therefore it is only shown DURING this ONE operation. If the next gameloop
            // appears, the operation MUST have been finished and we can destroy this window.
            if(WNDWait)
            {
                global::s2->UnregisterCallback(PleaseWait);
                WNDWait->setWaste();
                WNDWait = nullptr;
            }
            break;

        case WINDOW_QUIT_MESSAGE: // this is the global window quit message, callback is explicit called with this
                                  // value, so destroy the window
            if(WNDWait)
            {
                WNDWait->setWaste();
                WNDWait = nullptr;
            }
            break;

        default: break;
    }
}

void callback::ShowStatus(int Param)
{
    static CWindow* WND = nullptr;

    enum
    {
        WINDOWQUIT
    };

    // Show the message in a new dialog, because an older one could be hidden behind other windows
    const auto openDialog = [](const std::string& text, FontColor color) {
        if(WND)
            WND->setWaste();
        WND = global::s2->RegisterWindow(std::make_unique<CWindow>(ShowStatus, WINDOWQUIT, WindowPos::Center,
                                                                   Extent(250, 110), "Status", WINDOW_GREEN1,
                                                                   WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
        const int innerWidth = static_cast<int>(WND->getSize().x - WND->getBorderSize().x);
        const int textWidth = static_cast<int>(CFont::getTextWidth(text, FontSize::Large));
        WND->addText(text, Position((innerWidth - textWidth) / 2, 20), FontSize::Large, color);
        const Extent buttonSize(90, 20);
        WND->addButton(ShowStatus, WINDOWQUIT, Position((innerWidth - static_cast<int>(buttonSize.x)) / 2, 50),
                       buttonSize, BUTTON_GREY, "OK");
    };

    switch(Param)
    {
        case SHOW_SAVED: openDialog("Map saved!", FontColor::Green); break;
        case SHOW_SAVING_FAILED: openDialog("Saving failed!", FontColor::BrightRed); break;
        case SHOW_LOADING_FAILED: openDialog("Loading failed!", FontColor::BrightRed); break;
        case SHOW_INVALID_FILENAME: openDialog("Invalid filename!", FontColor::BrightRed); break;

        case WINDOWQUIT:
        case MAP_QUIT:
            if(WND)
            {
                WND->setWaste();
                WND = nullptr;
            }
            break;

        default: break;
    }
}

void callback::mainmenu(int Param)
{
    static CMenu* MainMenu = nullptr;

    enum
    {
        ENDGAME = 1,
        STARTEDITOR,
        LOADMAP,
        OPTIONS
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            MainMenu = global::s2->RegisterMenu(std::make_unique<CMenu>(SPLASHSCREEN_MAINMENU));
            MainMenu->addButton(mainmenu, ENDGAME, Position(50, 400), Extent(200, 20), BUTTON_RED1, "Quit program");
            MainMenu->addButton(mainmenu, STARTEDITOR, Position(50, 160), Extent(200, 20), BUTTON_RED1, "Start editor");
            MainMenu->addButton(mainmenu, LOADMAP, Position(50, 200), Extent(200, 20), BUTTON_GREEN2, "Load map");
#ifdef _ADMINMODE
            MainMenu->addButton(submenu1, INITIALIZING_CALL, Position(50, 240), Extent(200, 20), BUTTON_GREY,
                                "Submenu_1");
#endif
            MainMenu->addButton(mainmenu, OPTIONS, Position(50, 370), Extent(200, 20), BUTTON_GREEN2, "Options");
            break;

        case CALL_FROM_GAMELOOP: break;

        case ENDGAME:
            assert(MainMenu);
            MainMenu->setWaste();
            MainMenu = nullptr;
            global::s2->Running = false;
            break;

        case STARTEDITOR: global::s2->enterEditor(CMap::generateMap()); break;

        case LOADMAP: EditorLoadMenu(INITIALIZING_CALL); break;

        case OPTIONS:
            assert(MainMenu);
            MainMenu->setWaste();
            MainMenu = nullptr;
            submenuOptions(INITIALIZING_CALL);

        default: break;
    }
}

void callback::submenuOptions(int Param)
{
    static CMenu* SubMenu = nullptr;
    static CFont* TextResolution = nullptr;
    static CButton* ButtonFullscreen = nullptr;
    static CButton* ButtonDragScrolling = nullptr;
    static CSelectBox* SelectBoxRes = nullptr;

    enum
    {
        MAINMENU = 1,
        FULLSCREEN,
        DRAG_SCROLLING,
        GRAPHICS_CHANGE
    };
    const auto dragScrollingText = [] {
        return global::s2->dragScrolling ? "Scrolling: Drag map" : "Scrolling: Fixed cursor";
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            SubMenu = global::s2->RegisterMenu(std::make_unique<CMenu>(SPLASHSCREEN_SUBMENU3));
            // add button for "back to main menu"
            SubMenu->addButton(submenuOptions, MAINMENU, Position(global::s2->GameResolution.x / 2 - 100, 440),
                               Extent(200, 20), BUTTON_RED1, "back");
            // add menu title
            SubMenu->addText("Options", Position(global::s2->GameResolution.x / 2 - 20, 10), FontSize::Large);
            // add screen resolution
            if(TextResolution)
                SubMenu->delText(TextResolution);
            TextResolution = SubMenu->addText(
              // Avoid locale-dependent thousands separators from helpers::format
              "Game Resolution: " + std::to_string(global::s2->GameResolution.x) + "*"
                + std::to_string(global::s2->GameResolution.y) + " / "
                + (global::s2->fullscreen ? "Fullscreen" : "Window"),
              Position(global::s2->GameResolution.x / 2 - 110, 50), FontSize::Medium);
            if(ButtonFullscreen)
                SubMenu->delButton(ButtonFullscreen);
            ButtonFullscreen =
              SubMenu->addButton(submenuOptions, FULLSCREEN, Position(global::s2->GameResolution.x / 2 - 100, 380),
                                 Extent(200, 20), BUTTON_RED1, (global::s2->fullscreen ? "WINDOW" : "FULLSCREEN"));
            if(ButtonDragScrolling)
                SubMenu->delButton(ButtonDragScrolling);
            ButtonDragScrolling =
              SubMenu->addButton(submenuOptions, DRAG_SCROLLING, ButtonFullscreen->getPos() + Position(0, 30),
                                 Extent(200, 20), BUTTON_RED1, dragScrollingText());
            SelectBoxRes = SubMenu->addSelectBox(ButtonFullscreen->getPos() - Position(0, 310), Extent(200, 300),
                                                 FontSize::Medium, FontColor::Yellow, BUTTON_GREY);
            // Query supported display resolutions from SDL and format like s25client
            {
                auto getAspectRatio = [](int w, int h) -> std::pair<int, int> {
                    // Some resolutions have conventional aspect ratios
                    if(w == 1360 && h == 1024)
                        return {4, 3};
                    if((w == 1360 && h == 768) || (w == 1366 && h == 768))
                        return {16, 9};
                    int divisor = std::gcd(w, h);
                    std::pair<int, int> ratio = {w / divisor, h / divisor};
                    if(ratio == std::pair<int, int>(8, 5))
                        return {16, 10};
                    if(ratio == std::pair<int, int>(5, 3))
                        return {15, 9};
                    return ratio;
                };

                std::set<std::pair<int, int>> resolutions;
                int numDisplays = SDL_GetNumVideoDisplays();
                for(int d = 0; d < numDisplays; ++d)
                {
                    int numModes = SDL_GetNumDisplayModes(d);
                    for(int m = 0; m < numModes; ++m)
                    {
                        SDL_DisplayMode mode;
                        if(SDL_GetDisplayMode(d, m, &mode) == 0)
                            resolutions.insert({mode.w, mode.h});
                    }
                }
                for(const auto& res : resolutions)
                {
                    // Skip resolutions smaller than 800x600 (like s25client's MinWindowSize)
                    if(res.first < 800 && res.second < 600)
                        continue;
                    auto ratio = getAspectRatio(res.first, res.second);
                    // Avoid locale-dependent thousands separators from helpers::format
                    std::string label = std::to_string(res.first) + "x" + std::to_string(res.second);
                    // Pad to 9 chars (4+1+4 = "1234x5678") for alignment
                    int padding = 9 - static_cast<int>(label.size());
                    if(padding > 0)
                        label.append(padding, ' ');
                    label += " (" + std::to_string(ratio.first) + ":" + std::to_string(ratio.second) + ")";
                    SelectBoxRes->addOption(label, [res](int) {
                        global::s2->GameResolution.x = res.first;
                        global::s2->GameResolution.y = res.second;
                        submenuOptions(GRAPHICS_CHANGE);
                    });
                }
            }
            break;

        case MAINMENU:
            assert(SubMenu);
            SubMenu->setWaste();
            TextResolution = nullptr;
            ButtonFullscreen = nullptr;
            ButtonDragScrolling = nullptr;
            SelectBoxRes = nullptr;
            SubMenu = nullptr;
            mainmenu(INITIALIZING_CALL);
            break;

        case FULLSCREEN:
            global::s2->fullscreen = !global::s2->fullscreen;

            submenuOptions(GRAPHICS_CHANGE);
            break;

        case DRAG_SCROLLING:
            assert(ButtonDragScrolling);
            global::s2->dragScrolling = !global::s2->dragScrolling;
            ButtonDragScrolling->setButtonText(dragScrollingText());
            global::s2->SaveSettings();
            break;

        case GRAPHICS_CHANGE:
            assert(SubMenu);
            global::s2->ApplyWindowChanges();
            global::s2->SaveSettings();
            SubMenu->setWaste();
            TextResolution = nullptr;
            ButtonFullscreen = nullptr;
            ButtonDragScrolling = nullptr;
            SelectBoxRes = nullptr;
            SubMenu = nullptr;
            submenuOptions(INITIALIZING_CALL);
            break;

        default: break;
    }
}

// now the editor callbacks will follow

void callback::EditorHelpMenu(int Param)
{
    static CWindow* WNDHelp;

    enum
    {
        WINDOWQUIT
    };

    CSelectBox* SelectBoxHelp;
    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDHelp)
                break;
            // Wide enough for the longest help line, but never wider than the screen
            WNDHelp = global::s2->RegisterWindow(std::make_unique<CWindow>(
              EditorHelpMenu, WINDOWQUIT, WindowPos::Center, Extent(std::min(760u, global::s2->getRes().x), 380),
              "Hilfe", WINDOW_GREEN2, WINDOW_CLOSE | WINDOW_MOVE | WINDOW_RESIZE | WINDOW_MINIMIZE));

            SelectBoxHelp = WNDHelp->addSelectBox(Position(0, 0), Extent(WNDHelp->getSize() - WNDHelp->getBorderSize()),
                                                  FontSize::Medium, FontColor::Yellow, BUTTON_GREEN1);
            SelectBoxHelp->addOption("User map path: " + s25util::ansiToUTF8(global::userMapsPath.string()));
            SelectBoxHelp->addOption("");
            SelectBoxHelp->addOption("Help-Menu........................................................................"
                                     "..............................F1");
            SelectBoxHelp->addOption(
              "Window/"
              "Fullscreen...................................................................................Alt+Enter");
            SelectBoxHelp->addOption(
              "Zoom in/normal/out......................................................................F5/F6/"
              "F7");
            SelectBoxHelp->addOption(
              "Scroll..........................................................................................."
              "..................Arrow keys");
            SelectBoxHelp->addOption(
              "Cursor size 1-9 (of "
              "11)....................................................................................1-9");
            SelectBoxHelp->addOption(
              "Make Cursor bigger/smaller........................................................................+/-");
            SelectBoxHelp->addOption("Scissors-Mode...................................................................."
                                     "...........................Ctrl");
            SelectBoxHelp->addOption("Invert "
                                     "mode............................................................................."
                                     ".......................Shift");
            SelectBoxHelp->addOption("(e.g. Lower altitude, remove player, lower resources)");
            SelectBoxHelp->addOption("Plane "
                                     "mode............................................................................."
                                     "........................Alt");
            SelectBoxHelp->addOption(
              "Reduce/default/enlarge maximum height.....................................................Ins/Pos1/"
              "PageUp");
            SelectBoxHelp->addOption("(can't increase beyond this)");
            SelectBoxHelp->addOption("Reduce/default/enlarge minimum "
                                     "height......................................................Del/End/"
                                     "PageDown");
            SelectBoxHelp->addOption("(can't decrease below this)");
            SelectBoxHelp->addOption(
              "Undo............................................................................................."
              ".......................Q");
            SelectBoxHelp->addOption(
              "Redo............................................................................................."
              ".................SHIFT+Q");
            SelectBoxHelp->addOption("(just actions made with the cursor)");
            SelectBoxHelp->addOption(
              "Build help "
              "on/"
              "off.............................................................................................Space");
            SelectBoxHelp->addOption("Castle-Mode......................................................................"
                                     "..............................B");
            SelectBoxHelp->addOption("(planes the surrounding terrain");
            SelectBoxHelp->addOption(" so a castle can be build)");
            SelectBoxHelp->addOption("Harbour-Mode....................................................................."
                                     "...........................H");
            SelectBoxHelp->addOption("(changes the surrounding terrain,");
            SelectBoxHelp->addOption(" so that a harbour can be build)");
            SelectBoxHelp->addOption(
              "Convert map \"on-the-fly\"  (Greenland/Winterworld/Wasteland).................G/W/O");
            SelectBoxHelp->addOption(
              "Mirror left half onto right half.....................................................................Y");
            SelectBoxHelp->addOption(
              "Mirror upper half onto lower half.................................................................X");
            SelectBoxHelp->addOption(
              "New/Original shadows (experimental)..........................................................P");
            SelectBoxHelp->addOption(
              "Lock/Unlock horizontal movement................................................................F9");
            SelectBoxHelp->addOption(
              "Lock/Unlock vertical movement....................................................................F10");
            SelectBoxHelp->addOption(
              "Turn borders "
              "on/off......................................................................................F11");

            break;

        case CALL_FROM_GAMELOOP: break;

        case WINDOW_QUIT_MESSAGE: // this is the global window quit message, callback is explicit called with this
                                  // value, so destroy the window
        case WINDOWQUIT:          // this is the own window quit message of the callback
        case MAP_QUIT: // this is the global window quit message, callback is explicit called with this value, so
                       // destroy the window
            if(WNDHelp)
            {
                WNDHelp->setWaste();
                WNDHelp = nullptr;
                SelectBoxHelp = nullptr;
            }
            break;

        default: break;
    }
}

void callback::EditorMainMenu(int Param)
{
    static CWindow* WNDMain = nullptr;

    enum
    {
        LOADMENU,
        SAVEMENU,
        QUITMENU,
        WINDOWQUIT
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDMain)
                break;
            WNDMain = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorMainMenu, WINDOWQUIT, WindowPos::Center, Extent(220, 320), "Main menu",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MOVE));
            WNDMain->addButton(EditorMainMenu, LOADMENU, Position(8, 100), Extent(190, 20), BUTTON_GREEN2, "Load map");
            WNDMain->addButton(EditorMainMenu, SAVEMENU, Position(8, 125), Extent(190, 20), BUTTON_GREEN2, "Save map");

            WNDMain->addButton(EditorMainMenu, QUITMENU, Position(8, 260), Extent(190, 20), BUTTON_GREEN2,
                               "Leave editor");
            break;

        case WINDOWQUIT:
        case MAP_QUIT:
            if(WNDMain)
            {
                WNDMain->setWaste();
                WNDMain = nullptr;
            }
            break;

        case QUITMENU: EditorQuitMenu(INITIALIZING_CALL); break;

        case LOADMENU: EditorLoadMenu(INITIALIZING_CALL); break;

        case SAVEMENU: EditorSaveMenu(INITIALIZING_CALL); break;

        default: break;
    }
}

void callback::EditorLoadMenu(int Param)
{
    static CWindow* WNDLoad = nullptr;
    static CSelectBox* CB_Filename = nullptr;
    static CButton* BtnLoad = nullptr;
    static CButton* BtnAbort = nullptr;
    static std::string curFilename;

    enum
    {
        LOADMAP,
        WINDOWQUIT
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDLoad)
                break;
            WNDLoad = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorLoadMenu, WINDOWQUIT, WindowPos::Center, Extent(280, 320), "Load",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MOVE | WINDOW_RESIZE));
            CB_Filename = WNDLoad->addSelectBox(Position(10, 5), Extent(160, 280), FontSize::Medium);
            curFilename.clear();
            for(const auto& itFile : bfs::directory_iterator(global::userMapsPath))
            {
                if(is_regular_file(itFile.status()))
                {
                    // filter to supported map file extensions
                    const std::string ext = s25util::toLower(itFile.path().extension().string());
                    if(ext != ".swd" && ext != ".wld")
                        continue;

                    const std::string filename = itFile.path().filename().string();
                    // File names on Linux are not necessarily UTF-8
                    CB_Filename->addOption(s25util::ansiToUTF8(filename), [filename](int) { curFilename = filename; });
                }
            }
            BtnLoad =
              WNDLoad->addButton(EditorLoadMenu, LOADMAP, Position(175, 140), Extent(90, 20), BUTTON_GREY, "Load");
            BtnAbort =
              WNDLoad->addButton(EditorLoadMenu, WINDOWQUIT, Position(175, 165), Extent(90, 20), BUTTON_RED1, "Abort");
            break;
        }
        case WINDOWQUIT:
        case MAP_QUIT:
            if(WNDLoad)
            {
                WNDLoad->setWaste();
                WNDLoad = nullptr;
                CB_Filename = nullptr;
                BtnLoad = nullptr;
                BtnAbort = nullptr;
            }
            break;

        case WINDOW_RESIZED_CALL:
        {
            if(!WNDLoad || !CB_Filename || !BtnLoad || !BtnAbort)
                break;

            int borderL = global::bmpArray[WINDOW_LEFT_FRAME].w;
            int borderR = global::bmpArray[WINDOW_RIGHT_FRAME].w;
            int borderT = global::bmpArray[WINDOW_UPPER_FRAME].h;
            int borderB = global::bmpArray[WINDOW_LOWER_FRAME].h;

            int window_w = static_cast<int>(WNDLoad->getSize().x);
            int window_h = static_cast<int>(WNDLoad->getSize().y);
            int client_w = window_w - borderL - borderR;
            int client_h = window_h - borderT - borderB;

            // minimum size
            if(client_w < 200)
                client_w = 200;
            if(client_h < 150)
                client_h = 150;

            // selectbox: fills most of the client area
            const int btn_w = 90;
            const int margin = 10;
            const int gap = 5;

            int sb_x = borderL + margin;
            int sb_y = borderT + gap;
            int sb_w = client_w - margin - gap - btn_w - margin; // left margin + gap to buttons + button + right margin
            int sb_h = client_h - gap - gap;                     // top gap + bottom gap
            if(sb_w < 50)
                sb_w = 50;
            if(sb_h < 50)
                sb_h = 50;

            CB_Filename->setPos(Position(sb_x, sb_y));
            CB_Filename->setSize(Extent(sb_w, sb_h));

            // buttons: same Y as original (140/165 + borderT),
            // X just right of the selectbox with a gap
            int btn_x = sb_x + sb_w + gap;

            BtnLoad->setX(btn_x);
            BtnAbort->setX(btn_x);

            WNDLoad->setDirty();
            break;
        }

        case LOADMAP:
        {
            if(curFilename.empty())
                return;
            const bfs::path filepath = global::userMapsPath / curFilename;
            auto newMap = CMap::loadMap(filepath);
            if(!newMap)
            {
                ShowStatus(SHOW_LOADING_FAILED);
                break;
            }
            PleaseWait(INITIALIZING_CALL);

            // we have to close the windows and initialize them again to prevent failures
            EditorCursorMenu(MAP_QUIT);
            EditorTextureMenu(MAP_QUIT);
            EditorTreeMenu(MAP_QUIT);
            EditorLandscapeMenu(MAP_QUIT);
            EditorSpecialObjectsMenu(MAP_QUIT);
            MinimapMenu(MAP_QUIT);
            EditorResourceMenu(MAP_QUIT);
            EditorAnimalMenu(MAP_QUIT);
            EditorPlayerMenu(MAP_QUIT);
            EditorSaveMenu(MAP_QUIT);
            EditorCreateMenu(MAP_QUIT);

            global::s2->enterEditor(std::move(newMap), filepath);

            // we need to check which of these windows was active before
            /*
            EditorCursorMenu(INITIALIZING_CALL);
            EditorTextureMenu(INITIALIZING_CALL);
            EditorTreeMenu(INITIALIZING_CALL);
            EditorLandscapeMenu(INITIALIZING_CALL);
            MinimapMenu(INITIALIZING_CALL);
            EditorResourceMenu(INITIALIZING_CALL);
            EditorAnimalMenu(INITIALIZING_CALL);
            EditorPlayerMenu(INITIALIZING_CALL);
            */

            PleaseWait(WINDOW_QUIT_MESSAGE);
            EditorLoadMenu(WINDOWQUIT);
            break;
        }

        default: break;
    }
}

void callback::EditorSaveMenu(int Param)
{
    static CWindow* WNDSave = nullptr;
    static CTextfield* TXTF_Filename = nullptr;
    static CTextfield* TXTF_Mapname = nullptr;
    static CTextfield* TXTF_Author = nullptr;
    static CMap* MapObj = nullptr;
    // Keep loaded filename and displayed text so saving unchanged overwrites the original file even if
    // truncated or converted from non-UTF-8 by the textfield
    static bfs::path initialFilename;
    static std::string initialFilenameText;

    enum
    {
        SAVEMAP,
        WINDOWQUIT
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDSave)
                break;
            {
                WNDSave = global::s2->RegisterWindow(
                  std::make_unique<CWindow>(EditorSaveMenu, WINDOWQUIT, WindowPos::Center, Extent(280, 200), "Save",
                                            WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MOVE));
                MapObj = global::s2->getMapObj();

                WNDSave->addText("Filename", Position(100, 2), FontSize::Small);
                TXTF_Filename = WNDSave->addTextfield(Position(10, 13), 21, 1);
                const bfs::path filePath = MapObj->getFilepath().empty() ? "MyMap" : MapObj->getFilepath();
                initialFilename = filePath.filename();
                TXTF_Filename->setText(s25util::ansiToUTF8(initialFilename.string()));
                initialFilenameText = TXTF_Filename->getText();
                WNDSave->addText("Mapname", Position(100, 38), FontSize::Small);
                TXTF_Mapname = WNDSave->addTextfield(Position(10, 50), 21, 1);
                TXTF_Mapname->setText(MapObj->getMapname());
                WNDSave->addText("Author", Position(100, 75), FontSize::Small);
                TXTF_Author = WNDSave->addTextfield(Position(10, 87), 21, 1);
                TXTF_Author->setText(MapObj->getAuthor());
                WNDSave->addButton(EditorSaveMenu, SAVEMAP, Position(170, 120), Extent(90, 20), BUTTON_GREY, "Save");
                WNDSave->addButton(EditorSaveMenu, WINDOWQUIT, Position(170, 145), Extent(90, 20), BUTTON_RED1,
                                   "Abort");
                break;
            }
        case WINDOWQUIT:
        case MAP_QUIT:
            if(WNDSave)
            {
                WNDSave->setWaste();
                WNDSave = nullptr;
            }
            TXTF_Filename = nullptr;
            TXTF_Mapname = nullptr;
            TXTF_Author = nullptr;
            break;

        case SAVEMAP:
        {
            const std::string filenameText = TXTF_Filename->getText();
            const bool unchangedFilename = filenameText == initialFilenameText;
            // Validate new filenames for cross-platform compatibility; keep unchanged loaded names as-is
            if(!unchangedFilename && !isValidFileName(filenameText))
            {
                ShowStatus(SHOW_INVALID_FILENAME);
                break;
            }
            bfs::path filename = unchangedFilename ? initialFilename : bfs::path(filenameText);
            // Map loaders only recognize .swd and .wld
            const std::string ext = s25util::toLower(filename.extension().string());
            if(ext != ".swd" && ext != ".wld")
                filename += ".SWD";

            PleaseWait(INITIALIZING_CALL);

            MapObj->setMapname(TXTF_Mapname->getText());
            MapObj->setAuthor(TXTF_Author->getText());
            const bfs::path filepath = global::userMapsPath / filename;
            MapObj->setFilepath(filepath);
            bool result = CFile::save_file(filepath, WLD, MapObj->getMap());

            ShowStatus(result ? SHOW_SAVED : SHOW_SAVING_FAILED);

            PleaseWait(WINDOW_QUIT_MESSAGE);
            EditorSaveMenu(WINDOWQUIT);
            break;
        }

        default: break;
    }
}

void callback::EditorQuitMenu(int Param)
{
    static CWindow* WNDBackToMainMenu = nullptr;

    enum
    {
        BACKTOMAIN = 1,
        NOTBACKTOMAIN,
        WINDOWQUIT
    };

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDBackToMainMenu)
                break;
            WNDBackToMainMenu = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorQuitMenu, WINDOWQUIT, WindowPos::Center, Extent(212, 110), "Exit?"));
            WNDBackToMainMenu->addButton(EditorQuitMenu, BACKTOMAIN, Position(0, 0), Extent(100, 80), BUTTON_GREEN2,
                                         nullptr, PICTURE_SMALL_TICK);
            WNDBackToMainMenu->addButton(EditorQuitMenu, NOTBACKTOMAIN, Position(100, 0), Extent(100, 80), BUTTON_RED1,
                                         nullptr, PICTURE_SMALL_CROSS);
            break;

        case BACKTOMAIN:
            if(global::s2->getMapObj())
                global::s2->delMapObj();
            WNDBackToMainMenu->setWaste();
            WNDBackToMainMenu = nullptr;
            // now call all EditorMenu callbacks (from the menubar) with MAP_QUIT
            EditorHelpMenu(MAP_QUIT);
            EditorMainMenu(MAP_QUIT);
            EditorLoadMenu(MAP_QUIT);
            EditorSaveMenu(MAP_QUIT);
            EditorTextureMenu(MAP_QUIT);
            EditorTreeMenu(MAP_QUIT);
            EditorLandscapeMenu(MAP_QUIT);
            EditorSpecialObjectsMenu(MAP_QUIT);
            MinimapMenu(MAP_QUIT);
            EditorCursorMenu(MAP_QUIT);
            EditorResourceMenu(MAP_QUIT);
            EditorAnimalMenu(MAP_QUIT);
            EditorPlayerMenu(MAP_QUIT);
            EditorCreateMenu(MAP_QUIT);
            ShowStatus(MAP_QUIT);
            // go to main menu
            mainmenu(INITIALIZING_CALL);
            break;

        case NOTBACKTOMAIN:
            if(WNDBackToMainMenu)
            {
                WNDBackToMainMenu->setWaste();
                WNDBackToMainMenu = nullptr;
            }
            break;

        default: break;
    }
}

void callback::EditorTextureMenu(int Param)
{
    static CWindow* WNDTexture = nullptr;
    static CMap* MapObj = nullptr;
    static bobMAP* map = nullptr;
    static int lastContent = 0x00;
    static Position Pos{0, 0};

    enum CurWndParam
    {
        WINDOWQUIT,
    };
    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
    {
        assert(MapObj);
        assert(map);
    }

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDTexture) // already open, so only return to its selected tool
                return EditorTextureMenu(WINDOW_CLICKED_CALL);
            WNDTexture = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorTextureMenu, WINDOWQUIT, Pos, Extent(220, 135), "Terrain", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();
            map = MapObj->getMap();
            int iconIndex;
            // Ids of the textures in the map format, do not follow the order of the icons in the menu.
            // Add icons in menu order and define the corresponding texture as param.
            // This allows to unify UI for all map types
            const auto addIcon = [&iconIndex](TriangleTerrainType texture, Position pos) {
                WNDTexture->addPicture(EditorTextureMenu, pictureId(texture), pos, iconIndex++);
            };
            switch(map->type)
            {
                case MAP_GREENLAND: iconIndex = PICTURE_GREENLAND_TEXTURE_SNOW; break;
                case MAP_WASTELAND: iconIndex = PICTURE_WASTELAND_TEXTURE_SNOW; break;
                case MAP_WINTERLAND: iconIndex = PICTURE_WINTERLAND_TEXTURE_SNOW; break;
                default: iconIndex = PICTURE_GREENLAND_TEXTURE_SNOW; break;
            }
            addIcon(TRIANGLE_TEXTURE_SNOW, Position(2, 2));
            addIcon(TRIANGLE_TEXTURE_STEPPE, Position(36, 2));
            addIcon(TRIANGLE_TEXTURE_SWAMP, Position(70, 2));
            addIcon(TRIANGLE_TEXTURE_FLOWER, Position(104, 2));
            addIcon(TRIANGLE_TEXTURE_MINING1, Position(138, 2));
            addIcon(TRIANGLE_TEXTURE_MINING2, Position(172, 2));
            addIcon(TRIANGLE_TEXTURE_MINING3, Position(2, 36));
            addIcon(TRIANGLE_TEXTURE_MINING4, Position(36, 36));
            addIcon(TRIANGLE_TEXTURE_STEPPE_MEADOW1, Position(70, 36));
            addIcon(TRIANGLE_TEXTURE_MEADOW1, Position(104, 36));
            addIcon(TRIANGLE_TEXTURE_MEADOW2, Position(138, 36));
            addIcon(TRIANGLE_TEXTURE_MEADOW3, Position(172, 36));
            addIcon(TRIANGLE_TEXTURE_STEPPE_MEADOW2, Position(2, 70));
            addIcon(TRIANGLE_TEXTURE_MINING_MEADOW, Position(36, 70));
            addIcon(TRIANGLE_TEXTURE_WATER, Position(70, 70));
            addIcon(TRIANGLE_TEXTURE_LAVA, Position(104, 70));
            if(map->type != MAP_WASTELAND)
                addIcon(TRIANGLE_TEXTURE_MEADOW_MIXED, Position(138, 70));
            // Select snow as the default tool
            const auto defaultTool = pictureId(TRIANGLE_TEXTURE_SNOW);
            EditorTextureMenu(defaultTool);
            EditorTextureMenu(WINDOW_CLICKED_CALL);
            WNDTexture->initToolPictures(defaultTool);
            break;
        }

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_TEXTURE);
                MapObj->setModeContent(lastContent);
            }
            break;

        case WINDOWQUIT:
            if(WNDTexture)
            {
                Pos = WNDTexture->getPos();
                WNDTexture->setWaste();
                WNDTexture = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            lastContent = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDTexture)
            {
                Pos = WNDTexture->getPos();
                WNDTexture->setWaste();
                WNDTexture = nullptr;
            }
            lastContent = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        default:
            // Click on the picture of a texture: select it
            if(const auto id = pictureIdToId(Param); id < TRIANGLE_TEXTURE_COUNT)
                MapObj->setModeContent(id);
            break;
    }
    if(MapObj)
        lastContent = MapObj->getModeContent();
}

void callback::EditorTreeMenu(int Param)
{
    static CWindow* WNDTree = nullptr;
    static CMap* MapObj = nullptr;
    static bobMAP* map = nullptr;
    static int lastContent = 0x00;
    static int lastContent2 = 0x00;
    static Position Pos{230, 0};

    enum CurWndParam
    {
        WINDOWQUIT,
    };
    /// Params for the trees
    struct TreeTool
    {
        int content;  // object type written to the map
        int content2; // object info written to the map
    };
    /// The trees of the menu, keyed by the icon ID
    static const std::map<int, TreeTool> TREES = {
      // clang-format off
      {PICTURE_TREE_PINE, TreeTool{0x30, 0xC4}},
      {PICTURE_TREE_BIRCH, TreeTool{0x70, 0xC4}},
      {PICTURE_TREE_OAK, TreeTool{0xB0, 0xC4}},
      {PICTURE_TREE_PALM1, TreeTool{0xF0, 0xC4}},
      {PICTURE_TREE_PALM2, TreeTool{0x30, 0xC5}},
      {PICTURE_TREE_PINEAPPLE, TreeTool{0x70, 0xC5}},
      {PICTURE_TREE_CYPRESS, TreeTool{0xB0, 0xC5}},
      {PICTURE_TREE_CHERRY, TreeTool{0xF0, 0xC5}},
      {PICTURE_TREE_FIR, TreeTool{0x30, 0xC6}},
      {PICTURE_TREE_SPIDER, TreeTool{0x30, 0xC4}},
      {PICTURE_TREE_FLAPHAT, TreeTool{0x70, 0xC4}},
      {PICTURE_TREE_WOOD_MIXED, TreeTool{0xFF, 0xC4}},
      {PICTURE_TREE_PALM_MIXED, TreeTool{0xFF, 0xC5}},
      // clang-format on
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDTree && MapObj && map);

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDTree) // already open, so only return to its selected tool
                return EditorTreeMenu(WINDOW_CLICKED_CALL);
            WNDTree = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorTreeMenu, WINDOWQUIT, Pos, Extent(150, 140), "Trees", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();
            map = MapObj->getMap();

            const auto addIcon = [](int picture, Position pos) {
                WNDTree->addPicture(EditorTreeMenu, pictureId(picture), pos, picture);
            };
            switch(map->type)
            {
                case MAP_GREENLAND:
                    addIcon(PICTURE_TREE_PINE, Position(2, 2));
                    addIcon(PICTURE_TREE_BIRCH, Position(36, 2));
                    addIcon(PICTURE_TREE_OAK, Position(70, 2));
                    addIcon(PICTURE_TREE_PALM1, Position(104, 2));
                    addIcon(PICTURE_TREE_PALM2, Position(2, 36));
                    addIcon(PICTURE_TREE_PINEAPPLE, Position(36, 36));
                    addIcon(PICTURE_TREE_CYPRESS, Position(70, 36));
                    addIcon(PICTURE_TREE_CHERRY, Position(104, 36));
                    addIcon(PICTURE_TREE_FIR, Position(2, 72));
                    addIcon(PICTURE_TREE_WOOD_MIXED, Position(36, 70));
                    addIcon(PICTURE_TREE_PALM_MIXED, Position(70, 70));
                    break;
                case MAP_WASTELAND:
                    addIcon(PICTURE_TREE_FLAPHAT, Position(2, 2));
                    addIcon(PICTURE_TREE_SPIDER, Position(36, 2));
                    addIcon(PICTURE_TREE_PINEAPPLE, Position(70, 2));
                    addIcon(PICTURE_TREE_CHERRY, Position(104, 2));
                    break;
                case MAP_WINTERLAND:
                    addIcon(PICTURE_TREE_PINE, Position(2, 2));
                    addIcon(PICTURE_TREE_BIRCH, Position(36, 2));
                    addIcon(PICTURE_TREE_CYPRESS, Position(70, 2));
                    addIcon(PICTURE_TREE_FIR, Position(104, 2));
                    addIcon(PICTURE_TREE_WOOD_MIXED, Position(2, 36));
                    break;
            }
            const auto defaultTool = pictureId(map->type == MAP_WASTELAND ? PICTURE_TREE_FLAPHAT : PICTURE_TREE_PINE);
            EditorTreeMenu(defaultTool);
            EditorTreeMenu(WINDOW_CLICKED_CALL);
            WNDTree->initToolPictures(defaultTool);
            break;
        }

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_TREE);
                MapObj->setModeContent(lastContent);
                MapObj->setModeContent2(lastContent2);
            }
            break;

        case WINDOWQUIT:
            if(WNDTree)
            {
                Pos = WNDTree->getPos();
                WNDTree->setWaste();
                WNDTree = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            MapObj->setModeContent2(0x00);
            lastContent = 0x00;
            lastContent2 = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDTree)
            {
                Pos = WNDTree->getPos();
                WNDTree->setWaste();
                WNDTree = nullptr;
            }
            lastContent = 0x00;
            lastContent2 = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        default:
            // Click on the picture of a tree: select it
            if(const auto it = TREES.find(pictureIdToId(Param)); it != TREES.end())
            {
                lastContent = it->second.content;
                lastContent2 = it->second.content2;
                MapObj->setModeContent(lastContent);
                MapObj->setModeContent2(lastContent2);
            }
            break;
    }
}

void callback::EditorResourceMenu(int Param)
{
    static CWindow* WNDResource = nullptr;
    static CMap* MapObj = nullptr;
    static int lastContent = 0x00;
    static Position Pos{0, 140};

    enum CurWndParam
    {
        WINDOWQUIT,
    };
    /// A resource of the resource menu as written to the map
    using ResourceTool = int;
    /// The resources keyed by icon id
    static const std::map<int, ResourceTool> RESOURCES = {
      {PICTURE_RESOURCE_GOLD, 0x51},
      {PICTURE_RESOURCE_ORE, 0x49},
      {PICTURE_RESOURCE_COAL, 0x41},
      {PICTURE_RESOURCE_GRANITE, 0x59},
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDResource && MapObj);

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDResource) // already open, so only return to its selected tool
                return EditorResourceMenu(WINDOW_CLICKED_CALL);
            WNDResource = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorResourceMenu, WINDOWQUIT, Pos, Extent(150, 67), "Resources",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();

            const auto addIcon = [](int icon, Position pos) {
                WNDResource->addPicture(EditorResourceMenu, pictureId(icon), pos, icon);
            };
            addIcon(PICTURE_RESOURCE_GOLD, Position(2, 2));
            addIcon(PICTURE_RESOURCE_ORE, Position(36, 2));
            addIcon(PICTURE_RESOURCE_COAL, Position(70, 2));
            addIcon(PICTURE_RESOURCE_GRANITE, Position(104, 2));
            const auto defaultTool = pictureId(PICTURE_RESOURCE_GOLD);
            EditorResourceMenu(defaultTool);
            EditorResourceMenu(WINDOW_CLICKED_CALL);
            WNDResource->initToolPictures(defaultTool);
            break;
        }

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_RESOURCE_RAISE);
                MapObj->setModeContent(lastContent);
            }
            break;

        case WINDOWQUIT:
            if(WNDResource)
            {
                Pos = WNDResource->getPos();
                WNDResource->setWaste();
                WNDResource = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            lastContent = 0x00;
            MapObj = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDResource)
            {
                Pos = WNDResource->getPos();
                WNDResource->setWaste();
                WNDResource = nullptr;
            }
            lastContent = 0x00;
            MapObj = nullptr;
            break;

        default:
            // Click on the picture of a resource: select it
            if(const auto it = RESOURCES.find(pictureIdToId(Param)); it != RESOURCES.end())
            {
                lastContent = it->second;
                MapObj->setModeContent(lastContent);
            }
            break;
    }
}

static void addNotRemovablePicture(CWindow& window, Position pos, Extent size)
{
    // Don't show the icon if its file doesn't exist
    if(!global::bmpArray[PICTURE_NOT_REMOVABLE].surface)
        return;
    // Keep a small distance to the right, as the frame of the landscape window covers the edge of its last column
    const int distance = global::bmpArray[PICTURE_NOT_REMOVABLE].w + 3;
    window.addStaticPicture(pos + Position(static_cast<int>(size.x) - distance, 0), PICTURE_NOT_REMOVABLE);
}

/// Add a picture control of a landscape object to a tool menu. Clicking it selects the object for the map.
/// Objects that prevent building are marked with the not-removable picture.
/// The icon defaults to the texture also used on the map.
static void addLandscapeObjectPicture(CWindow& window, void menuCallback(int), LandscapeObject object, Position pos,
                                      Extent maxSize, int picture = -1)
{
    if(picture < 0)
    {
        picture = getLandscapeObjectPicture(object);
        if(picture < 0)
            throw std::logic_error("Unknown object: " + std::to_string(static_cast<int>(object)));
    }
    window.addPicture(menuCallback, pictureId(object), pos, picture, maxSize);
    if(isBlockingLandscapeObject(object))
        addNotRemovablePicture(window, pos, maxSize);
}

void callback::EditorLandscapeMenu(int Param)
{
    static CWindow* WNDLandscape = nullptr;
    static CMap* MapObj = nullptr;
    static bobMAP* map = nullptr;
    static int lastContent = 0x00;
    static int lastContent2 = 0x00;
    static Position Pos{390, 0};

    enum CurWndParam
    {
        WINDOWQUIT,
        PICGRANITE,
    };
    constexpr Extent iconSize = CWindow::defaultCellSize - Extent(2, 2);

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDLandscape && MapObj && map);

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDLandscape) // already open, so only return to its selected tool
                return EditorLandscapeMenu(WINDOW_CLICKED_CALL);
            WNDLandscape = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorLandscapeMenu, WINDOWQUIT, Pos, Extent(116, 242), "Landscape",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();
            map = MapObj->getMap();
            // Most objects have dedicated icons, possibly differing on map type
            Position curGridPos(1, 0);
            const auto addIcon = [iconSize, &curGridPos](LandscapeObject object, int icon = -1) {
                Position curPos = curGridPos * Offset::all(34) + Offset::all(2);
                addLandscapeObjectPicture(*WNDLandscape, EditorLandscapeMenu, object, curPos, iconSize, icon);
                if(++curGridPos.x >= 3)
                {
                    curGridPos.x = 0;
                    ++curGridPos.y;
                }
            };
            switch(map->type)
            {
                case MAP_GREENLAND:
                case MAP_WASTELAND:
                    WNDLandscape->addPicture(EditorLandscapeMenu, PICGRANITE, Position(2, 2),
                                             PICTURE_LANDSCAPE_GRANITE);
                    addIcon(LandscapeObject::DeadTreeTrunk, PICTURE_LANDSCAPE_TREE_DEAD);
                    addIcon(LandscapeObject::Stone1, PICTURE_LANDSCAPE_STONE);
                    if(map->type == MAP_GREENLAND)
                        addIcon(LandscapeObject::Cactus1, PICTURE_LANDSCAPE_CACTUS);
                    else
                        addIcon(LandscapeObject::Stalagmite1, PICTURE_LANDSCAPE_STALAGMITE);
                    addIcon(LandscapeObject::Pebble1, PICTURE_LANDSCAPE_PEBBLE);
                    addIcon(LandscapeObject::Bush1, PICTURE_LANDSCAPE_BUSH);
                    addIcon(LandscapeObject::Shrub1, PICTURE_LANDSCAPE_SHRUB);
                    addIcon(LandscapeObject::Bone1, PICTURE_LANDSCAPE_BONE);
                    addIcon(LandscapeObject::Mushroom1, PICTURE_LANDSCAPE_MUSHROOM);
                    break;
                case MAP_WINTERLAND:
                    WNDLandscape->addPicture(EditorLandscapeMenu, PICGRANITE, Position(2, 2),
                                             PICTURE_LANDSCAPE_GRANITE_WINTER);
                    addIcon(LandscapeObject::DeadTreeTrunk, PICTURE_LANDSCAPE_TREE_DEAD_WINTER);
                    addIcon(LandscapeObject::Stone1, PICTURE_LANDSCAPE_STONE_WINTER);
                    addIcon(LandscapeObject::Pebble1, PICTURE_LANDSCAPE_PEBBLE_WINTER);
                    addIcon(LandscapeObject::Bone1, PICTURE_LANDSCAPE_BONE_WINTER);
                    addIcon(LandscapeObject::Mushroom1, PICTURE_LANDSCAPE_MUSHROOM_WINTER);
                    break;
            }
            addIcon(LandscapeObject::Flowers, MAPPIC_FLOWERS);
            addIcon(LandscapeObject::BigRock);
            // The icons of these two tools show the second variant of the object, which a click may place
            addIcon(LandscapeObject::BigDeadTree1, MIS1BOBS_TREE2);
            addIcon(LandscapeObject::Stone4, MAPPIC_STONE5);
            addIcon(LandscapeObject::RibCage);
            addIcon(LandscapeObject::BigGrass);
            addIcon(LandscapeObject::Snowman);
            // Select granite, the default tool
            EditorLandscapeMenu(PICGRANITE);
            EditorLandscapeMenu(WINDOW_CLICKED_CALL);
            WNDLandscape->initToolPictures(PICGRANITE);
            break;
        }
        // The WINDOW_CLICKED_CALL that follows each click selects the object for the map
        case PICGRANITE:
            lastContent = 0x01;
            lastContent2 = 0xCC;
            break;

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_LANDSCAPE);
                MapObj->setModeContent(lastContent);
                MapObj->setModeContent2(lastContent2);
            }
            break;

        case WINDOWQUIT:
            if(WNDLandscape)
            {
                Pos = WNDLandscape->getPos();
                WNDLandscape->setWaste();
                WNDLandscape = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            MapObj->setModeContent2(0x00);
            lastContent = 0x00;
            lastContent2 = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDLandscape)
            {
                Pos = WNDLandscape->getPos();
                WNDLandscape->setWaste();
                WNDLandscape = nullptr;
            }
            lastContent = 0x00;
            lastContent2 = 0x00;
            MapObj = nullptr;
            map = nullptr;
            break;

        default:
            // Click on the picture of a landscape object: select it
            if(const auto id = pictureIdToId(Param); id < helpers::NumEnumValues_v<LandscapeObject>)
            {
                lastContent = id;
                lastContent2 = 0xC8;
            }
            break;
    }
}

void callback::EditorSpecialObjectsMenu(int Param)
{
    static CWindow* WNDSpecialObjects = nullptr;
    static LandscapeObject lastObject = LandscapeObject::GuardhouseRuin;
    static Position Pos{480, 245};

    enum
    {
        WINDOWQUIT,
    };
    constexpr Extent cellSize(64, 58);
    constexpr Extent iconSize = cellSize - Extent(2, 2);
    CMap* MapObj = global::s2->getMapObj();

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDSpecialObjects) // already open, so only return to its selected tool
                return EditorSpecialObjectsMenu(WINDOW_CLICKED_CALL);
            WNDSpecialObjects = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorSpecialObjectsMenu, WINDOWQUIT, Pos, Extent(280, 210), "Special objects",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            const auto addIcon = [iconSize](LandscapeObject obj, Position pos) {
                addLandscapeObjectPicture(*WNDSpecialObjects, EditorSpecialObjectsMenu, obj, pos, iconSize);
            };
            addIcon(LandscapeObject::GuardhouseRuin, Position(2, 2));
            addIcon(LandscapeObject::GuardTowerRuin, Position(66, 2));
            addIcon(LandscapeObject::CastleRuin, Position(130, 2));
            addIcon(LandscapeObject::Tent, Position(194, 2));
            addIcon(LandscapeObject::Gate, Position(2, 60));
            addIcon(LandscapeObject::OpenGate, Position(66, 60));
            addIcon(LandscapeObject::Cave, Position(130, 60));
            addIcon(LandscapeObject::StrandedShip, Position(194, 60));
            addIcon(LandscapeObject::VikingWithBoat, Position(2, 118));
            addIcon(LandscapeObject::WhaleSkeleton1, Position(66, 118));
            addIcon(LandscapeObject::Doll, Position(130, 118));
            addIcon(LandscapeObject::Scrolls, Position(194, 118));
            const auto defaultTool = pictureId(LandscapeObject::GuardhouseRuin);
            EditorSpecialObjectsMenu(defaultTool);
            EditorSpecialObjectsMenu(WINDOW_CLICKED_CALL);
            WNDSpecialObjects->initToolPictures(defaultTool, cellSize);
            break;
        }
        case WINDOW_CLICKED_CALL:
            MapObj->setMode(EDITOR_MODE_LANDSCAPE);
            MapObj->setModeContent(lastObject);
            MapObj->setModeContent2(0xC8);
            break;

        case WINDOWQUIT:
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            MapObj->setModeContent2(0x00);
            [[fallthrough]];

        case MAP_QUIT:
            if(WNDSpecialObjects)
            {
                Pos = WNDSpecialObjects->getPos();
                WNDSpecialObjects->setWaste();
                WNDSpecialObjects = nullptr;
            }
            break;

        default:
            // Click on the picture of a landscape object: select it
            if(const auto id = pictureIdToId(Param); id < helpers::NumEnumValues_v<LandscapeObject>)
                lastObject = static_cast<LandscapeObject>(id);
            break;
    }
}

void callback::EditorAnimalMenu(int Param)
{
    static CWindow* WNDAnimal = nullptr;
    static CMap* MapObj = nullptr;
    static int lastContent = 0x00;
    static Position Pos{510, 0};

    enum CurWndParam
    {
        WINDOWQUIT,
        // Those follow the order of the corresponding icons
        // The offset matches the map ID
        PIC_FIRST_ANIMAL = pictureId(PICTURE_ANIMAL_BEAR),
        // Bear not placable, map ID 1 is rabbit
        PICRABBIT,
        PICFOX,
        PICSTAG,
        PICROE,
        PICDUCK,
        PICSHEEP,
        PIC_LAST_ANIMAL = PICSHEEP
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDAnimal && MapObj);

    switch(Param)
    {
        case INITIALIZING_CALL:
        {
            if(WNDAnimal) // already open, so only return to its selected tool
                return EditorAnimalMenu(WINDOW_CLICKED_CALL);
            WNDAnimal = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorAnimalMenu, WINDOWQUIT, Pos, Extent(116, 106), "Animals", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));

            // The pictures of the animals follow each other in the same order as the animals
            const auto addIcon = [](int iconId, Position pos) {
                WNDAnimal->addPicture(EditorAnimalMenu, iconId, pos, pictureIdToId(iconId));
            };
            addIcon(PICRABBIT, Position(2, 2));
            addIcon(PICFOX, Position(36, 2));
            addIcon(PICSTAG, Position(70, 2));
            addIcon(PICROE, Position(2, 36));
            addIcon(PICDUCK, Position(36, 36));
            addIcon(PICSHEEP, Position(70, 36));

            MapObj = global::s2->getMapObj();
            // Select the rabbit, the default tool
            EditorAnimalMenu(PICRABBIT);
            EditorAnimalMenu(WINDOW_CLICKED_CALL);
            WNDAnimal->initToolPictures(PICRABBIT);
            break;
        }

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_ANIMAL);
                MapObj->setModeContent(lastContent);
            }
            break;

        case WINDOWQUIT:
            if(WNDAnimal)
            {
                Pos = WNDAnimal->getPos();
                WNDAnimal->setWaste();
                WNDAnimal = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            lastContent = 0x00;
            MapObj = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDAnimal)
            {
                Pos = WNDAnimal->getPos();
                WNDAnimal->setWaste();
                WNDAnimal = nullptr;
            }
            lastContent = 0x00;
            MapObj = nullptr;
            break;

        default:
            // Click on the picture of an animal: select it.
            if(Param >= PIC_FIRST_ANIMAL && Param <= PIC_LAST_ANIMAL)
            {
                lastContent = Param - PIC_FIRST_ANIMAL;
                MapObj->setModeContent(lastContent);
            }
            break;
    }
}

void callback::EditorPlayerMenu(int Param)
{
    static CWindow* WNDPlayer = nullptr;
    static CMap* MapObj = nullptr;
    static int PlayerIdx = 0x00;
    static CFont* PlayerNumberText = nullptr;
    static DisplayRectangle tempRect;
    static Uint16* PlayerHQx = nullptr;
    static Uint16* PlayerHQy = nullptr;
    static Position Pos{0, 210};

    enum
    {
        PLAYER_REDUCE = 0,
        PLAYER_RAISE,
        GOTO_PLAYER,
        WINDOWQUIT
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDPlayer && MapObj);

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDPlayer) // already open, so only return to its selected tool
                return EditorPlayerMenu(WINDOW_CLICKED_CALL);
            WNDPlayer = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorPlayerMenu, WINDOWQUIT, Pos, Extent(100, 80), "Players", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();
            tempRect = MapObj->getDisplayRect();
            PlayerHQx = MapObj->getPlayerHQx().data();
            PlayerHQy = MapObj->getPlayerHQy().data();

            MapObj->setMode(EDITOR_MODE_FLAG);
            MapObj->setModeContent(PlayerIdx);

            WNDPlayer->addButton(EditorPlayerMenu, PLAYER_REDUCE, Position(0, 0), Extent(20, 20), BUTTON_GREY, "-");
            PlayerNumberText =
              WNDPlayer->addText(std::to_string(PlayerIdx + 1), Position(26, 4), FontSize::Large, FontColor::Orange);
            WNDPlayer->addButton(EditorPlayerMenu, PLAYER_RAISE, Position(40, 0), Extent(20, 20), BUTTON_GREY, "+");
            WNDPlayer->addButton(EditorPlayerMenu, GOTO_PLAYER, Position(0, 20), Extent(60, 20), BUTTON_GREY, "Go to");
            break;

        case PLAYER_REDUCE:
            if(PlayerIdx > 0)
            {
                PlayerIdx--;
                MapObj->setModeContent(PlayerIdx);
                WNDPlayer->delText(PlayerNumberText);
                PlayerNumberText = WNDPlayer->addText(std::to_string(PlayerIdx + 1), Position(26, 4), FontSize::Large,
                                                      FontColor::Orange);
            }
            break;

        case PLAYER_RAISE:
            if(PlayerIdx < MAXPLAYERS - 1)
            {
                PlayerIdx++;
                MapObj->setModeContent(PlayerIdx);
                WNDPlayer->delText(PlayerNumberText);
                PlayerNumberText = WNDPlayer->addText(std::to_string(PlayerIdx + 1), Position(26, 4), FontSize::Large,
                                                      FontColor::Orange);
            }
            break;

        case GOTO_PLAYER: // test if player exists on map
            if(PlayerHQx[PlayerIdx] != 0xFFFF && PlayerHQy[PlayerIdx] != 0xFFFF)
            {
                tempRect = MapObj->getDisplayRect();
                tempRect.setOrigin(Position(PlayerHQx[PlayerIdx], PlayerHQy[PlayerIdx])
                                     * Position(triangleWidth, triangleHeight)
                                   - tempRect.getSize() / 2);
                MapObj->setDisplayRect(tempRect);
            }
            break;

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                MapObj->setMode(EDITOR_MODE_FLAG);
                MapObj->setModeContent(PlayerIdx);
            }
            break;

        case WINDOWQUIT:
            if(WNDPlayer)
            {
                Pos = WNDPlayer->getPos();
                WNDPlayer->setWaste();
                WNDPlayer = nullptr;
            }
            MapObj->setMode(EDITOR_MODE_HEIGHT_RAISE);
            MapObj->setModeContent(0x00);
            MapObj->setModeContent2(0x00);
            MapObj = nullptr;
            PlayerIdx = 0x01;
            PlayerNumberText = nullptr;
            PlayerHQx = nullptr;
            PlayerHQy = nullptr;
            break;

        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT, but we won't setMode(EDITOR_MODE_HEIGHT_RAISE), cause map is dead
            if(WNDPlayer)
            {
                Pos = WNDPlayer->getPos();
                WNDPlayer->setWaste();
                WNDPlayer = nullptr;
            }
            MapObj = nullptr;
            PlayerIdx = 0x01;
            PlayerNumberText = nullptr;
            PlayerHQx = nullptr;
            PlayerHQy = nullptr;
            break;

        default: break;
    }
}

void callback::EditorCursorMenu(int Param)
{
    static CWindow* WNDCursor = nullptr;
    static CMap* MapObj = nullptr;
    static int trianglePictureArrowUp = -1;
    static int trianglePictureArrowDown = -1;
    static bool triangleRandom = false;
    static CButton* TriangleButton = nullptr;
    static CButton* CursorModeButton = nullptr;
    static CButton* CursorRandomButton = nullptr;
    static Position Pos{0, 0};

    enum
    {
        WINDOWQUIT,
        TRIANGLE,
        CURSORMODE,
        CURSORRANDOM
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDCursor && MapObj);

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDCursor)
                break;
            WNDCursor = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorCursorMenu, WINDOWQUIT, Pos, Extent(210, 130), "Cursor", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MINIMIZE | WINDOW_MOVE));
            MapObj = global::s2->getMapObj();

            CursorModeButton = WNDCursor->addButton(EditorCursorMenu, CURSORMODE, Position(2, 2), Extent(96, 32),
                                                    BUTTON_GREY, "Hexagon");
            CursorRandomButton = WNDCursor->addButton(EditorCursorMenu, CURSORRANDOM, Position(2, 34), Extent(196, 32),
                                                      BUTTON_GREY, "Cursor-Activity: static");
            TriangleButton =
              WNDCursor->addButton(EditorCursorMenu, TRIANGLE, Position(2, 66), Extent(32, 32), BUTTON_GREY, nullptr);
            trianglePictureArrowUp = WNDCursor->addStaticPicture(Position(8, 74), CURSOR_SYMBOL_ARROW_UP);
            trianglePictureArrowDown = WNDCursor->addStaticPicture(Position(17, 77), CURSOR_SYMBOL_ARROW_DOWN);
            if(MapObj)
            {
                MapObj->setVertexFillRSU(true);
                MapObj->setVertexFillUSD(true);
                MapObj->setVertexFillRandom(false);
                MapObj->setHexagonMode(true);
                MapObj->setVertexActivityRandom(false);
            }
            break;

        case TRIANGLE:
            if(trianglePictureArrowUp != -1 && trianglePictureArrowDown != -1)
            {
                // both arrows are shown, so set to random
                // delete arrow up
                WNDCursor->delStaticPicture(trianglePictureArrowUp);
                trianglePictureArrowUp = -1;
                // delete arrow down
                WNDCursor->delStaticPicture(trianglePictureArrowDown);
                trianglePictureArrowDown = -1;
                // add random if necessary
                if(!triangleRandom)
                {
                    TriangleButton->setButtonText("?");
                    triangleRandom = true;
                }
                MapObj->setVertexFillRSU(false);
                MapObj->setVertexFillUSD(false);
                MapObj->setVertexFillRandom(true);
            } else if(trianglePictureArrowUp == -1 && !triangleRandom)
            {
                // only arrow down is shown, so upgrade to both arrows
                // add arrow up
                trianglePictureArrowUp = WNDCursor->addStaticPicture(Position(8, 74), CURSOR_SYMBOL_ARROW_UP);
                // add arrow down if necessary
                if(trianglePictureArrowDown == -1)
                    trianglePictureArrowDown = WNDCursor->addStaticPicture(Position(17, 77), CURSOR_SYMBOL_ARROW_DOWN);
                MapObj->setVertexFillRSU(true);
                MapObj->setVertexFillUSD(true);
                MapObj->setVertexFillRandom(false);
            } else if(trianglePictureArrowDown == -1 && !triangleRandom)
            {
                // only arrow up is shown, so delete arrow up and add arrow down
                // delete arrow up if necessary
                if(trianglePictureArrowUp != -1)
                {
                    WNDCursor->delStaticPicture(trianglePictureArrowUp);
                    trianglePictureArrowUp = -1;
                }
                trianglePictureArrowDown = WNDCursor->addStaticPicture(Position(17, 77), CURSOR_SYMBOL_ARROW_DOWN);
                MapObj->setVertexFillRSU(false);
                MapObj->setVertexFillUSD(true);
                MapObj->setVertexFillRandom(false);
            } else
            {
                // the interrogation point is shown, so set to arrow up
                TriangleButton->setButtonText(nullptr);
                triangleRandom = false;
                // add arrow up if necessary
                if(trianglePictureArrowUp == -1)
                    trianglePictureArrowUp = WNDCursor->addStaticPicture(Position(8, 74), CURSOR_SYMBOL_ARROW_UP);
                // delete arrow down if necessary
                if(trianglePictureArrowDown != -1)
                {
                    WNDCursor->delStaticPicture(trianglePictureArrowDown);
                    trianglePictureArrowDown = -1;
                }
                MapObj->setVertexFillRSU(true);
                MapObj->setVertexFillUSD(false);
                MapObj->setVertexFillRandom(false);
            }
            break;

        case CURSORMODE:
            if(CursorModeButton)
            {
                WNDCursor->delButton(CursorModeButton);
                CursorModeButton = nullptr;
            }
            if(MapObj->getHexagonMode())
            {
                CursorModeButton = WNDCursor->addButton(EditorCursorMenu, CURSORMODE, Position(2, 2), Extent(96, 32),
                                                        BUTTON_GREY, "Square");
                MapObj->setHexagonMode(false);
            } else
            {
                CursorModeButton = WNDCursor->addButton(EditorCursorMenu, CURSORMODE, Position(2, 2), Extent(96, 32),
                                                        BUTTON_GREY, "Hexagon");
                MapObj->setHexagonMode(true);
            }
            break;
        case CURSORRANDOM:
            if(CursorRandomButton)
            {
                WNDCursor->delButton(CursorRandomButton);
                CursorRandomButton = nullptr;
            }
            if(MapObj->getVertexActivityRandom())
            {
                CursorRandomButton = WNDCursor->addButton(EditorCursorMenu, CURSORRANDOM, Position(2, 34),
                                                          Extent(196, 32), BUTTON_GREY, "Cursor-Activity: static");
                MapObj->setVertexActivityRandom(false);
            } else
            {
                CursorRandomButton = WNDCursor->addButton(EditorCursorMenu, CURSORRANDOM, Position(2, 34),
                                                          Extent(196, 32), BUTTON_GREY, "Cursor-Activity: random");
                MapObj->setVertexActivityRandom(true);
            }
            break;

        case WINDOW_CLICKED_CALL: break;

        case WINDOWQUIT:
        case MAP_QUIT:
            // we do the same like in case WINDOWQUIT
            if(WNDCursor)
            {
                Pos = WNDCursor->getPos();
                WNDCursor->setWaste();
                WNDCursor = nullptr;
            }
            MapObj = nullptr;
            trianglePictureArrowUp = -1;
            trianglePictureArrowDown = -1;
            triangleRandom = false;
            TriangleButton = nullptr;
            CursorModeButton = nullptr;
            CursorRandomButton = nullptr;
            break;

        default: break;
    }
}

//"create world" menu
void callback::EditorCreateMenu(int Param)
{
    static CWindow* WNDCreate = nullptr;
    static CMap* MapObj = nullptr;
    static CFont* TextWidth = nullptr;
    static int width = 32;
    static CFont* TextHeight = nullptr;
    static int height = 32;
    static CButton* ButtonLandscape = nullptr;
    static int LandscapeType = 0; // 0 = Greenland, 1 = Wasteland, 2 = Winterland
    static int PicTextureIndex = -1;
    static int PicTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
    static int texture = TRIANGLE_TEXTURE_SNOW;
    static int PicBorderTextureIndex = -1;
    static int PicBorderTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
    static CFont* TextBorder = nullptr;
    static int border = 0;
    static int border_texture = TRIANGLE_TEXTURE_SNOW;
    static Position Pos(global::s2->GameResolution.x / 2 - 125, global::s2->GameResolution.y / 2 - 175);

    enum
    {
        REDUCE_WIDTH_128,
        REDUCE_WIDTH_16,
        REDUCE_WIDTH_2,
        RAISE_WIDTH_2,
        RAISE_WIDTH_16,
        RAISE_WIDTH_128,
        REDUCE_HEIGHT_128,
        REDUCE_HEIGHT_16,
        REDUCE_HEIGHT_2,
        RAISE_HEIGHT_2,
        RAISE_HEIGHT_16,
        RAISE_HEIGHT_128,
        CHANGE_LANDSCAPE,
        TEXTURE_PREVIOUS,
        TEXTURE_NEXT,
        BORDER_TEXTURE_PREVIOUS,
        BORDER_TEXTURE_NEXT,
        REDUCE_BORDER,
        RAISE_BORDER,
        CREATE_WORLD,
        WINDOWQUIT
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
    {
        assert(WNDCreate);
        assert(MapObj);
    }

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDCreate)
                break;
            WNDCreate = global::s2->RegisterWindow(
              std::make_unique<CWindow>(EditorCreateMenu, WINDOWQUIT, Pos, Extent(250, 350), "Create world",
                                        WINDOW_GREEN1, WINDOW_CLOSE | WINDOW_MOVE | WINDOW_MINIMIZE));
            MapObj = global::s2->getMapObj();

            WNDCreate->addText("Width", Position(95, 4), FontSize::Small, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, REDUCE_WIDTH_128, Position(0, 15), Extent(35, 20), BUTTON_GREY,
                                 "128<-");
            WNDCreate->addButton(EditorCreateMenu, REDUCE_WIDTH_16, Position(35, 15), Extent(35, 20), BUTTON_GREY,
                                 "16<-");
            WNDCreate->addButton(EditorCreateMenu, REDUCE_WIDTH_2, Position(70, 15), Extent(25, 20), BUTTON_GREY,
                                 "2<-");
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, RAISE_WIDTH_2, Position(143, 15), Extent(25, 20), BUTTON_GREY,
                                 "->2");
            WNDCreate->addButton(EditorCreateMenu, RAISE_WIDTH_16, Position(168, 15), Extent(35, 20), BUTTON_GREY,
                                 "->16");
            WNDCreate->addButton(EditorCreateMenu, RAISE_WIDTH_128, Position(203, 15), Extent(35, 20), BUTTON_GREY,
                                 "->128");

            WNDCreate->addText("Height", Position(100, 40), FontSize::Small, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, REDUCE_HEIGHT_128, Position(0, 49), Extent(35, 20), BUTTON_GREY,
                                 "128<-");
            WNDCreate->addButton(EditorCreateMenu, REDUCE_HEIGHT_16, Position(35, 49), Extent(35, 20), BUTTON_GREY,
                                 "16<-");
            WNDCreate->addButton(EditorCreateMenu, REDUCE_HEIGHT_2, Position(70, 49), Extent(25, 20), BUTTON_GREY,
                                 "2<-");
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, RAISE_HEIGHT_2, Position(143, 49), Extent(25, 20), BUTTON_GREY,
                                 "->2");
            WNDCreate->addButton(EditorCreateMenu, RAISE_HEIGHT_16, Position(168, 49), Extent(35, 20), BUTTON_GREY,
                                 "->16");
            WNDCreate->addButton(EditorCreateMenu, RAISE_HEIGHT_128, Position(203, 49), Extent(35, 20), BUTTON_GREY,
                                 "->128");

            WNDCreate->addText("Landscape", Position(85, 80), FontSize::Small, FontColor::Yellow);
            ButtonLandscape = WNDCreate->addButton(
              EditorCreateMenu, CHANGE_LANDSCAPE, Position(64, 93), Extent(110, 20), BUTTON_GREY,
              (LandscapeType == 0 ? "Greenland" : (LandscapeType == 1 ? "Wasteland" : "Winterworld")));

            WNDCreate->addText("Main area", Position(82, 120), FontSize::Small, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, TEXTURE_PREVIOUS, Position(45, 139), Extent(35, 20), BUTTON_GREY,
                                 "-");
            PicTextureIndex = WNDCreate->addStaticPicture(Position(102, 133), PicTextureIndexGlobal);
            WNDCreate->addButton(EditorCreateMenu, TEXTURE_NEXT, Position(158, 139), Extent(35, 20), BUTTON_GREY, "+");

            WNDCreate->addText("Border size", Position(103, 175), FontSize::Small, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, REDUCE_BORDER, Position(45, 186), Extent(35, 20), BUTTON_GREY, "-");
            TextBorder =
              WNDCreate->addText(std::to_string(border), Position(112, 188), FontSize::Large, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, RAISE_BORDER, Position(158, 186), Extent(35, 20), BUTTON_GREY, "+");

            WNDCreate->addText("Border area", Position(65, 215), FontSize::Small, FontColor::Yellow);
            WNDCreate->addButton(EditorCreateMenu, BORDER_TEXTURE_PREVIOUS, Position(45, 234), Extent(35, 20),
                                 BUTTON_GREY, "-");
            PicBorderTextureIndex = WNDCreate->addStaticPicture(Position(102, 228), PicBorderTextureIndexGlobal);
            WNDCreate->addButton(EditorCreateMenu, BORDER_TEXTURE_NEXT, Position(158, 234), Extent(35, 20), BUTTON_GREY,
                                 "+");

            WNDCreate->addButton(EditorCreateMenu, CREATE_WORLD, Position(44, 275), Extent(150, 40), BUTTON_GREY,
                                 "Create world");
            break;

        case CALL_FROM_GAMELOOP: break;

        case REDUCE_WIDTH_128:
            if(width - 128 >= 32)
                width -= 128;
            else
                width = 32;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case REDUCE_WIDTH_16:
            if(width - 16 >= 32)
                width -= 16;
            else
                width = 32;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case REDUCE_WIDTH_2:
            if(width - 2 >= 32)
                width -= 2;
            else
                width = 32;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_WIDTH_2:
            if(width + 2 <= MAXMAPWIDTH)
                width += 2;
            else
                width = MAXMAPWIDTH;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_WIDTH_16:
            if(width + 16 <= MAXMAPWIDTH)
                width += 16;
            else
                width = MAXMAPWIDTH;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_WIDTH_128:
            if(width + 128 <= MAXMAPWIDTH)
                width += 128;
            else
                width = MAXMAPWIDTH;
            WNDCreate->delText(TextWidth);
            TextWidth =
              WNDCreate->addText(std::to_string(width), Position(105, 17), FontSize::Large, FontColor::Yellow);
            break;
        case REDUCE_HEIGHT_128:
            if(height - 128 >= 32)
                height -= 128;
            else
                height = 32;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;
        case REDUCE_HEIGHT_16:
            if(height - 16 >= 32)
                height -= 16;
            else
                height = 32;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;
        case REDUCE_HEIGHT_2:
            if(height - 2 >= 32)
                height -= 2;
            else
                height = 32;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_HEIGHT_2:
            if(height + 2 <= MAXMAPHEIGHT)
                height += 2;
            else
                height = MAXMAPHEIGHT;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_HEIGHT_16:
            if(height + 16 <= MAXMAPHEIGHT)
                height += 16;
            else
                height = MAXMAPHEIGHT;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_HEIGHT_128:
            if(height + 128 <= MAXMAPHEIGHT)
                height += 128;
            else
                height = MAXMAPHEIGHT;
            WNDCreate->delText(TextHeight);
            TextHeight =
              WNDCreate->addText(std::to_string(height), Position(105, 51), FontSize::Large, FontColor::Yellow);
            break;

        case CHANGE_LANDSCAPE:
            LandscapeType++;
            if(LandscapeType > 2)
                LandscapeType = 0;
            WNDCreate->delButton(ButtonLandscape);
            ButtonLandscape = WNDCreate->addButton(
              EditorCreateMenu, CHANGE_LANDSCAPE, Position(64, 93), Extent(110, 20), BUTTON_GREY,
              (LandscapeType == 0 ? "Greenland" : (LandscapeType == 1 ? "Wasteland" : "Winterworld")));
            switch(LandscapeType)
            {
                case 0:
                    PicTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
                    PicBorderTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
                    break;
                case 1:
                    PicTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_SNOW;
                    PicBorderTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_SNOW;
                    break;
                case 2:
                    PicTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_SNOW;
                    PicBorderTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_SNOW;
                    break;
                default: break;
            }
            WNDCreate->delStaticPicture(PicTextureIndex);
            WNDCreate->delStaticPicture(PicBorderTextureIndex);
            PicTextureIndex = WNDCreate->addStaticPicture(Position(102, 133), PicTextureIndexGlobal);
            PicBorderTextureIndex = WNDCreate->addStaticPicture(Position(102, 228), PicBorderTextureIndexGlobal);
            break;

        case TEXTURE_PREVIOUS:
            PicTextureIndexGlobal--;
            switch(LandscapeType)
            {
                case 0:
                    if(PicTextureIndexGlobal < PICTURE_GREENLAND_TEXTURE_SNOW)
                        PicTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
                    break;
                case 1:
                    if(PicTextureIndexGlobal < PICTURE_WASTELAND_TEXTURE_SNOW)
                        PicTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_SNOW;
                    break;
                case 2:
                    if(PicTextureIndexGlobal < PICTURE_WINTERLAND_TEXTURE_SNOW)
                        PicTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_SNOW;
                    break;
                default: break;
            }
            if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SNOW
               || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SNOW
               || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SNOW)
            {
                texture = TRIANGLE_TEXTURE_SNOW;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE)
            {
                texture = TRIANGLE_TEXTURE_STEPPE;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SWAMP
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SWAMP
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SWAMP)
            {
                texture = TRIANGLE_TEXTURE_SWAMP;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_FLOWER
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_FLOWER
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_FLOWER)
            {
                texture = TRIANGLE_TEXTURE_FLOWER;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING1)
            {
                texture = TRIANGLE_TEXTURE_MINING1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING2)
            {
                texture = TRIANGLE_TEXTURE_MINING2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING3
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING3
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING3)
            {
                texture = TRIANGLE_TEXTURE_MINING3;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING4
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING4
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING4)
            {
                texture = TRIANGLE_TEXTURE_MINING4;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW1)
            {
                texture = TRIANGLE_TEXTURE_STEPPE_MEADOW1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW1)
            {
                texture = TRIANGLE_TEXTURE_MEADOW1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW2)
            {
                texture = TRIANGLE_TEXTURE_MEADOW2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW3
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW3
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW3)
            {
                texture = TRIANGLE_TEXTURE_MEADOW3;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW2)
            {
                texture = TRIANGLE_TEXTURE_STEPPE_MEADOW2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING_MEADOW
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING_MEADOW
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING_MEADOW)
            {
                texture = TRIANGLE_TEXTURE_MINING_MEADOW;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_WATER
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_WATER
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_WATER)
            {
                texture = TRIANGLE_TEXTURE_WATER;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_LAVA
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_LAVA
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_LAVA)
            {
                texture = TRIANGLE_TEXTURE_LAVA;
            }
            WNDCreate->delStaticPicture(PicTextureIndex);
            PicTextureIndex = WNDCreate->addStaticPicture(Position(102, 133), PicTextureIndexGlobal);
            break;
        case TEXTURE_NEXT:
            PicTextureIndexGlobal++;
            switch(LandscapeType)
            {
                case 0:
                    if(PicTextureIndexGlobal > PICTURE_GREENLAND_TEXTURE_LAVA)
                        PicTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_LAVA;
                    break;
                case 1:
                    if(PicTextureIndexGlobal > PICTURE_WASTELAND_TEXTURE_LAVA)
                        PicTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_LAVA;
                    break;
                case 2:
                    if(PicTextureIndexGlobal > PICTURE_WINTERLAND_TEXTURE_LAVA)
                        PicTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_LAVA;
                    break;
                default: break;
            }
            if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SNOW
               || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SNOW
               || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SNOW)
            {
                texture = TRIANGLE_TEXTURE_SNOW;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE)
            {
                texture = TRIANGLE_TEXTURE_STEPPE;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SWAMP
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SWAMP
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SWAMP)
            {
                texture = TRIANGLE_TEXTURE_SWAMP;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_FLOWER
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_FLOWER
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_FLOWER)
            {
                texture = TRIANGLE_TEXTURE_FLOWER;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING1)
            {
                texture = TRIANGLE_TEXTURE_MINING1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING2)
            {
                texture = TRIANGLE_TEXTURE_MINING2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING3
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING3
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING3)
            {
                texture = TRIANGLE_TEXTURE_MINING3;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING4
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING4
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING4)
            {
                texture = TRIANGLE_TEXTURE_MINING4;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW1)
            {
                texture = TRIANGLE_TEXTURE_STEPPE_MEADOW1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW1
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW1)
            {
                texture = TRIANGLE_TEXTURE_MEADOW1;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW2)
            {
                texture = TRIANGLE_TEXTURE_MEADOW2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW3
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW3
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW3)
            {
                texture = TRIANGLE_TEXTURE_MEADOW3;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW2
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW2)
            {
                texture = TRIANGLE_TEXTURE_STEPPE_MEADOW2;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING_MEADOW
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING_MEADOW
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING_MEADOW)
            {
                texture = TRIANGLE_TEXTURE_MINING_MEADOW;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_WATER
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_WATER
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_WATER)
            {
                texture = TRIANGLE_TEXTURE_WATER;
            } else if(PicTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_LAVA
                      || PicTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_LAVA
                      || PicTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_LAVA)
            {
                texture = TRIANGLE_TEXTURE_LAVA;
            }
            WNDCreate->delStaticPicture(PicTextureIndex);
            PicTextureIndex = WNDCreate->addStaticPicture(Position(102, 133), PicTextureIndexGlobal);
            break;

        case REDUCE_BORDER:
            border = std::max(0, border - 1);
            WNDCreate->delText(TextBorder);
            TextBorder =
              WNDCreate->addText(std::to_string(border), Position(112, 188), FontSize::Large, FontColor::Yellow);
            break;
        case RAISE_BORDER:
            border = std::min(12, border + 1);
            WNDCreate->delText(TextBorder);
            TextBorder =
              WNDCreate->addText(std::to_string(border), Position(112, 188), FontSize::Large, FontColor::Yellow);
            break;

        case BORDER_TEXTURE_PREVIOUS:
            PicBorderTextureIndexGlobal--;
            switch(LandscapeType)
            {
                case 0:
                    if(PicBorderTextureIndexGlobal < PICTURE_GREENLAND_TEXTURE_SNOW)
                        PicBorderTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
                    break;
                case 1:
                    if(PicBorderTextureIndexGlobal < PICTURE_WASTELAND_TEXTURE_SNOW)
                        PicBorderTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_SNOW;
                    break;
                case 2:
                    if(PicBorderTextureIndexGlobal < PICTURE_WINTERLAND_TEXTURE_SNOW)
                        PicBorderTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_SNOW;
                    break;
                default: break;
            }
            if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SNOW
               || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SNOW
               || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SNOW)
            {
                border_texture = TRIANGLE_TEXTURE_SNOW;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SWAMP
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SWAMP
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SWAMP)
            {
                border_texture = TRIANGLE_TEXTURE_SWAMP;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_FLOWER
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_FLOWER
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_FLOWER)
            {
                border_texture = TRIANGLE_TEXTURE_FLOWER;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING1)
            {
                border_texture = TRIANGLE_TEXTURE_MINING1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING2)
            {
                border_texture = TRIANGLE_TEXTURE_MINING2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING3
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING3
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING3)
            {
                border_texture = TRIANGLE_TEXTURE_MINING3;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING4
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING4
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING4)
            {
                border_texture = TRIANGLE_TEXTURE_MINING4;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW1)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE_MEADOW1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW1)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW2)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW3
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW3
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW3)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW3;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW2)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE_MEADOW2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING_MEADOW
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING_MEADOW
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING_MEADOW)
            {
                border_texture = TRIANGLE_TEXTURE_MINING_MEADOW;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_WATER
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_WATER
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_WATER)
            {
                border_texture = TRIANGLE_TEXTURE_WATER;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_LAVA
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_LAVA
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_LAVA)
            {
                border_texture = TRIANGLE_TEXTURE_LAVA;
            }
            WNDCreate->delStaticPicture(PicBorderTextureIndex);
            PicBorderTextureIndex = WNDCreate->addStaticPicture(Position(102, 228), PicBorderTextureIndexGlobal);
            break;
        case BORDER_TEXTURE_NEXT:
            PicBorderTextureIndexGlobal++;
            switch(LandscapeType)
            {
                case 0:
                    if(PicBorderTextureIndexGlobal > PICTURE_GREENLAND_TEXTURE_LAVA)
                        PicBorderTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_LAVA;
                    break;
                case 1:
                    if(PicBorderTextureIndexGlobal > PICTURE_WASTELAND_TEXTURE_LAVA)
                        PicBorderTextureIndexGlobal = PICTURE_WASTELAND_TEXTURE_LAVA;
                    break;
                case 2:
                    if(PicBorderTextureIndexGlobal > PICTURE_WINTERLAND_TEXTURE_LAVA)
                        PicBorderTextureIndexGlobal = PICTURE_WINTERLAND_TEXTURE_LAVA;
                    break;
                default: break;
            }
            if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SNOW
               || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SNOW
               || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SNOW)
            {
                border_texture = TRIANGLE_TEXTURE_SNOW;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_SWAMP
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_SWAMP
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_SWAMP)
            {
                border_texture = TRIANGLE_TEXTURE_SWAMP;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_FLOWER
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_FLOWER
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_FLOWER)
            {
                border_texture = TRIANGLE_TEXTURE_FLOWER;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING1)
            {
                border_texture = TRIANGLE_TEXTURE_MINING1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING2)
            {
                border_texture = TRIANGLE_TEXTURE_MINING2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING3
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING3
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING3)
            {
                border_texture = TRIANGLE_TEXTURE_MINING3;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING4
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING4
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING4)
            {
                border_texture = TRIANGLE_TEXTURE_MINING4;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW1)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE_MEADOW1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW1
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW1)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW1;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW2)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MEADOW3
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MEADOW3
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MEADOW3)
            {
                border_texture = TRIANGLE_TEXTURE_MEADOW3;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_STEPPE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_STEPPE_MEADOW2
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_STEPPE_MEADOW2)
            {
                border_texture = TRIANGLE_TEXTURE_STEPPE_MEADOW2;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_MINING_MEADOW
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_MINING_MEADOW
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_MINING_MEADOW)
            {
                border_texture = TRIANGLE_TEXTURE_MINING_MEADOW;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_WATER
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_WATER
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_WATER)
            {
                border_texture = TRIANGLE_TEXTURE_WATER;
            } else if(PicBorderTextureIndexGlobal == PICTURE_GREENLAND_TEXTURE_LAVA
                      || PicBorderTextureIndexGlobal == PICTURE_WASTELAND_TEXTURE_LAVA
                      || PicBorderTextureIndexGlobal == PICTURE_WINTERLAND_TEXTURE_LAVA)
            {
                border_texture = TRIANGLE_TEXTURE_LAVA;
            }
            WNDCreate->delStaticPicture(PicBorderTextureIndex);
            PicBorderTextureIndex = WNDCreate->addStaticPicture(Position(102, 228), PicBorderTextureIndexGlobal);
            break;

        case CREATE_WORLD:
            PleaseWait(INITIALIZING_CALL);

            // we have to close the windows and initialize them again to prevent failures
            EditorCursorMenu(MAP_QUIT);
            EditorTextureMenu(MAP_QUIT);
            EditorTreeMenu(MAP_QUIT);
            EditorLandscapeMenu(MAP_QUIT);
            EditorSpecialObjectsMenu(MAP_QUIT);
            MinimapMenu(MAP_QUIT);
            EditorResourceMenu(MAP_QUIT);
            EditorAnimalMenu(MAP_QUIT);
            EditorPlayerMenu(MAP_QUIT);
            EditorSaveMenu(MAP_QUIT);
            ShowStatus(MAP_QUIT);

            MapObj->destructMap();
            MapObj->constructMap(CMap::generateMap(width, height, MapType(LandscapeType), TriangleTerrainType(texture),
                                                   border, border_texture));

            // we need to check which of these windows was active before
            /*
            EditorCursorMenu(INITIALIZING_CALL);
            EditorTextureMenu(INITIALIZING_CALL);
            EditorTreeMenu(INITIALIZING_CALL);
            EditorLandscapeMenu(INITIALIZING_CALL);
            MinimapMenu(INITIALIZING_CALL);
            EditorResourceMenu(INITIALIZING_CALL);
            EditorAnimalMenu(INITIALIZING_CALL);
            EditorPlayerMenu(INITIALIZING_CALL);
            */

            PleaseWait(WINDOW_QUIT_MESSAGE);
            break;

        case MAP_QUIT:
        case WINDOWQUIT:
            if(WNDCreate)
            {
                Pos = WNDCreate->getPos();
                WNDCreate->setWaste();
                WNDCreate = nullptr;
            }
            MapObj = nullptr;
            TextWidth = nullptr;
            width = 32;
            TextHeight = nullptr;
            height = 32;
            ButtonLandscape = nullptr;
            LandscapeType = 0;
            PicTextureIndex = -1;
            PicTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
            texture = TRIANGLE_TEXTURE_SNOW;
            PicBorderTextureIndex = -1;
            PicBorderTextureIndexGlobal = PICTURE_GREENLAND_TEXTURE_SNOW;
            TextBorder = nullptr;
            border = 0;
            border_texture = TRIANGLE_TEXTURE_SNOW;
            break;

        default: break;
    }
}

void callback::MinimapMenu(int Param)
{
    static CWindow* WNDMinimap = nullptr;
    static CMap* MapObj = nullptr;
    static int scaleNum = 1;
    // only in case INITIALIZING_CALL needed to create the window
    int width;
    int height;

    enum
    {
        WINDOWQUIT
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
        assert(WNDMinimap && MapObj);

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDMinimap)
                break;
            {
                // this variables are needed to reduce the size of minimap-windows of big maps
                MapObj = global::s2->getMapObj();
                bobMAP* map = MapObj->getMap();
                scaleNum = std::max(std::max(map->width / 256, map->height / 256), 1);

                width = map->width / scaleNum;
                height = map->height / scaleNum;
                //--> 12px is width of left and right window frame and 30px is height of the upper and lower window
                // frame
                if((static_cast<int>(global::s2->getRes().x) - 12 < width)
                   || (static_cast<int>(global::s2->getRes().y) - 30 < height))
                    break;
                WNDMinimap = global::s2->RegisterWindow(std::make_unique<CMinimapWindow>(
                  MinimapMenu, WINDOWQUIT, WindowPos::Center, Extent(width + 12, height + 30), "Overview",
                  WINDOW_NOTHING, WINDOW_CLOSE | WINDOW_MOVE));
                global::s2->RegisterCallback(MinimapMenu);
            }
            break;

        case WINDOW_CLICKED_CALL:
            if(MapObj)
            {
                Position mouse;
                if(SDL_GetMouseState(&mouse.x, &mouse.y) & SDL_BUTTON(1))
                {
                    const auto& border = WNDMinimap->getBorderSizes();
                    const Rect content(WNDMinimap->getPos() + Position(border.left, border.top),
                                       WNDMinimap->getSize() - WNDMinimap->getBorderSize());
                    if(isPointInRect(mouse, content))
                    {
                        DisplayRectangle displayRect = MapObj->getDisplayRect();
                        // Center the view on the clicked point
                        displayRect.setOrigin((mouse - content.getOrigin()) * Position(triangleWidth, triangleHeight)
                                                * scaleNum
                                              - displayRect.getSize() / 2u);
                        MapObj->setDisplayRect(displayRect);
                    }
                }
            }
            break;

        case WINDOWQUIT:
        case MAP_QUIT:
            if(WNDMinimap)
            {
                WNDMinimap->setWaste();
                WNDMinimap = nullptr;
            }
            MapObj = nullptr;
            global::s2->UnregisterCallback(MinimapMenu);
            break;

        default: break;
    }
}

#ifdef _ADMINMODE
// the debugger is an object and a friend class of all other classes
// debugger-function only will construct a new debugger and if debugger-function gets a window-quit-message
// then the debugger-function will destruct the object
void callback::debugger(int Param)
{
    static CDebug* Debugger = nullptr;

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(Debugger)
                break;
            Debugger = new CDebug(debugger, DEBUGGER_QUIT);
            break;

        case DEBUGGER_QUIT:
            delete Debugger;
            Debugger = nullptr;
            break;

        default:
            if(Debugger)
                Debugger->sendParam(Param);
            break;
    }
}

// this is the picture-viewer
void callback::viewer(int Param)
{
    static CWindow* WNDViewer = nullptr;
    static int index = 0;
    static int PicInWndIndex = -1;
    static CFont* PicInfosText = nullptr;

    enum
    {
        BACKWARD_1,
        BACKWARD_10,
        BACKWARD_100,
        FORWARD_1,
        FORWARD_10,
        FORWARD_100,
        WINDOWQUIT
    };
    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
    {
        assert(WNDViewer);
    }

    // nothing to show if no pictures are loaded (cannot happen in practice, init() pre-fills the array)
    if(global::bmpArray.empty())
        return;

    // clamp the index into the range of the currently loaded pictures
    const int maxIndex = static_cast<int>(global::bmpArray.size()) - 1;
    if(index > maxIndex)
        index = maxIndex;

    switch(Param)
    {
        case INITIALIZING_CALL:
            if(WNDViewer)
                break;
            WNDViewer = global::s2->RegisterWindow(
              std::make_unique<CWindow>(viewer, WINDOWQUIT, Position(0, 0), Extent(250, 140), "Viewer", WINDOW_GREEN1,
                                        WINDOW_CLOSE | WINDOW_MOVE | WINDOW_RESIZE | WINDOW_MINIMIZE));
            global::s2->RegisterCallback(viewer);
            WNDViewer->addButton(viewer, BACKWARD_100, Position(0, 0), Extent(35, 20), BUTTON_GREY, "100<-");
            WNDViewer->addButton(viewer, BACKWARD_10, Position(35, 0), Extent(35, 20), BUTTON_GREY, "10<-");
            WNDViewer->addButton(viewer, BACKWARD_1, Position(70, 0), Extent(35, 20), BUTTON_GREY, "1<-");
            WNDViewer->addButton(viewer, FORWARD_1, Position(105, 0), Extent(35, 20), BUTTON_GREY, "->1");
            WNDViewer->addButton(viewer, FORWARD_10, Position(140, 0), Extent(35, 20), BUTTON_GREY, "->10");
            WNDViewer->addButton(viewer, FORWARD_100, Position(175, 0), Extent(35, 20), BUTTON_GREY, "->100");
            break;

        case CALL_FROM_GAMELOOP:
            if(PicInWndIndex >= 0)
                WNDViewer->delStaticPicture(PicInWndIndex);
            PicInWndIndex = WNDViewer->addStaticPicture(Position(5, 30), index);

            if(PicInfosText)
            {
                if(WNDViewer->delText(PicInfosText))
                    PicInfosText = nullptr;
            }
            if(!PicInfosText)
            {
                const auto infos =
                  helpers::format("index=%d, w=%d, h=%d, nx=%d, ny=%d", index, global::bmpArray[index].w,
                                  global::bmpArray[index].h, global::bmpArray[index].nx, global::bmpArray[index].ny);
                PicInfosText = WNDViewer->addText(infos, Position(220, 3), FontSize::Large, FontColor::Red);
            }

            break;

        case BACKWARD_100:
            if(index - 100 >= 0)
                index -= 100;
            else
                index = 0;
            break;
        case BACKWARD_10:
            if(index - 10 >= 0)
                index -= 10;
            else
                index = 0;
            break;
        case BACKWARD_1:
            if(index - 1 >= 0)
                index -= 1;
            else
                index = 0;
            break;
        case FORWARD_1:
            if(index < maxIndex)
                index++;
            break;
        case FORWARD_10:
            if(index + 10 < maxIndex)
                index += 10;
            break;
        case FORWARD_100:
            if(index + 100 < maxIndex)
                index += 100;
            break;

        case WINDOWQUIT:
            if(WNDViewer)
            {
                WNDViewer->setWaste();
                WNDViewer = nullptr;
                global::s2->UnregisterCallback(viewer);
                index = 0;
                PicInWndIndex = -1;
            }
            break;

        default: break;
    }
}

// this is a submenu for testing
void callback::submenu1(int Param)
{
    static CMenu* SubMenu = nullptr;
    static CButton* greatMoon = nullptr;
    static CFont* greatMoonText = nullptr;
    static CFont* counterText = nullptr;
    static CPicture* picObject = nullptr;
    static int counter = 0;
    static CWindow* testWindow = nullptr;
    static CWindow* testWindow2 = nullptr;
    static CPicture* testWindowPicture = nullptr;
    static CFont* testWindowText = nullptr;
    static CFont* testWindowText2 = nullptr;
    static CTextfield* testTextfield = nullptr;
    static CFont* TextFrom_testTextfield = nullptr;
    static CTextfield* testTextfield_testWindow = nullptr;
    static CSelectBox* testSelectBox = nullptr;

    static int picIndex = -1;

    // if this is the first time the function is called
    if(Param == INITIALIZING_CALL)
        global::s2->RegisterCallback(submenu1);

    enum
    {
        MAINMENU = 1,
        GREATMOON,
        SMALLMOON,
        TOOSMALL,
        CREATEWINDOW,
        GREATMOONENTRY,
        GREATMOONLEAVE,
        PICOBJECT,
        PICOBJECTENTRY,
        PICOBJECTLEAVE,
        TESTWINDOWPICTURE,
        TESTWINDOWPICTUREENTRY,
        TESTWINDOWPICTURELEAVE,
        TESTWINDOWQUITMESSAGE,
        TESTWINDOW2QUITMESSAGE,
        SELECTBOX_OPTION1,
        SELECTBOX_OPTION2,
        SELECTBOX_OPTION3
    };

    if(Param != INITIALIZING_CALL && Param != MAP_QUIT)
    {
        assert(SubMenu);
    }

    switch(Param)
    {
        case INITIALIZING_CALL:
            SubMenu = global::s2->RegisterMenu(std::make_unique<CMenu>(SPLASHSCREEN_SUBMENU1));
            SubMenu->addButton(submenu1, MAINMENU, Position(400, 440), Extent(200, 20), BUTTON_RED1, "back");
            greatMoon = SubMenu->addButton(submenu1, GREATMOON, Position(100, 100), Extent(200, 200), BUTTON_STONE,
                                           nullptr, MOON);
            greatMoon->setMotionParams(GREATMOONENTRY, GREATMOONLEAVE);
            SubMenu->addButton(submenu1, SMALLMOON, Position(100, 350),
                               Extent(global::bmpArray[MOON].w, global::bmpArray[MOON].h), BUTTON_STONE, nullptr, MOON);
            SubMenu->addButton(submenu1, TOOSMALL, Position(100, 400),
                               Extent(global::bmpArray[MOON].w - 1, global::bmpArray[MOON].h - 1), BUTTON_STONE,
                               nullptr, MOON);
            SubMenu->addButton(submenu1, CREATEWINDOW, Position(500, 10), Extent(130, 30), BUTTON_GREEN1,
                               "Create window");
            picObject = SubMenu->addPicture(submenu1, PICOBJECT, Position(200, 30), MIS0BOBS_SHIP);
            picObject->setMotionParams(PICOBJECTENTRY, PICOBJECTLEAVE);
            SubMenu->addText("Textblock", Position(400, 200), FontSize::Large);
            testTextfield = SubMenu->addTextfield(Position(400, 300), 10, 3);
            testSelectBox = SubMenu->addSelectBox(Position(500, 500), Extent(300, 200));
            testSelectBox->addOption("Erste Option", submenu1, SELECTBOX_OPTION1);
            testSelectBox->addOption("Zweite Option", submenu1, SELECTBOX_OPTION2);
            testSelectBox->addOption("Dritte Option", submenu1, SELECTBOX_OPTION3);
            break;

        case MAINMENU:
            SubMenu->setWaste();
            SubMenu = nullptr;
            greatMoon = nullptr;
            greatMoonText = nullptr;
            counterText = nullptr;
            testWindowPicture = nullptr;
            testWindowText = nullptr;
            testWindowText2 = nullptr;
            testTextfield = nullptr;
            TextFrom_testTextfield = nullptr;
            testTextfield_testWindow = nullptr;
            testSelectBox = nullptr;
            global::s2->UnregisterCallback(submenu1);
            if(testWindow)
            {
                testWindow->setWaste();
                testWindow = nullptr;
            }
            if(testWindow2)
            {
                testWindow2->setWaste();
                testWindow2 = nullptr;
            }
            picIndex = -1;
            break;

        case GREATMOON:
            SubMenu->addText("Title!", Position(300, 10), FontSize::Large);
            SubMenu->addText(
              helpers::format("Window X: %d Window Y: %d", global::s2->GameResolution.x, global::s2->GameResolution.y),
              Position(10, 10), FontSize::Large);
            break;

        case SMALLMOON:
            SubMenu->delButton(greatMoon);
            SubMenu->delStaticPicture(picIndex);
            picIndex = -1;
            break;

        case TOOSMALL:
            if(picIndex == -1)
                picIndex = SubMenu->addStaticPicture(Position(0, 0), MAINFRAME_640_480);
            break;

        case CREATEWINDOW:
            if(!testWindow)
            {
                testWindow = global::s2->RegisterWindow(std::make_unique<CWindow>(
                  submenu1, TESTWINDOWQUITMESSAGE, Position(5, 5), Extent(350, 240), "Window", WINDOW_GREEN1,
                  WINDOW_CLOSE | WINDOW_MOVE | WINDOW_MINIMIZE | WINDOW_RESIZE));
                testWindow->addText("Text inside the window", Position(10, 10), FontSize::Large);
                testWindow->addButton(submenu1, -10, Position(150, 100), Extent(210, 30), BUTTON_GREEN2,
                                      "Button inside the window");
                testWindowPicture =
                  testWindow->addPicture(submenu1, TESTWINDOWPICTURE, Position(10, 60), MIS2BOBS_FORTRESS);
                testWindowPicture->setMotionParams(TESTWINDOWPICTUREENTRY, TESTWINDOWPICTURELEAVE);
                testTextfield_testWindow = testWindow->addTextfield(Position(130, 30), 10, 3, FontSize::Large,
                                                                    FontColor::Red, BUTTON_GREY, true);
                testTextfield_testWindow->setText(
                  "This is a very long test text in order to destroy the text field completely once and for all");
            }
            if(!testWindow2)
            {
                testWindow2 = global::s2->RegisterWindow(std::make_unique<CWindow>(
                  submenu1, TESTWINDOW2QUITMESSAGE, Position(200, 5), Extent(350, 240), "Another Window", WINDOW_GREEN1,
                  WINDOW_CLOSE | WINDOW_MOVE | WINDOW_MINIMIZE | WINDOW_RESIZE));
                testWindow2->addText("Text inside the window", Position(50, 40), FontSize::Small);
                testWindow2->addButton(submenu1, -10, Position(100, 100), Extent(100, 20), BUTTON_GREEN2, "Button");
            }
            break;

        case GREATMOONENTRY:
            if(!greatMoonText)
                greatMoonText = SubMenu->addText("Test-Text", Position(100, 10), FontSize::Large);
            break;

        case GREATMOONLEAVE:
            if(greatMoonText)
            {
                SubMenu->delText(greatMoonText);
                greatMoonText = nullptr;
            }
            break;

        case PICOBJECT:
            if(greatMoon)
            {
                SubMenu->delButton(greatMoon);
                greatMoon = nullptr;
            }
            break;

        case PICOBJECTENTRY:
            if(!greatMoonText)
                greatMoonText = SubMenu->addText("Test-Text", Position(100, 10), FontSize::Large);
            break;

        case PICOBJECTLEAVE:
            if(greatMoonText)
            {
                SubMenu->delText(greatMoonText);
                greatMoonText = nullptr;
            }
            break;

        case TESTWINDOWPICTURE:
            assert(testWindow);
            if(!testWindowText)
                testWindowText = testWindow->addText("Clicked on castle", Position(10, 200), FontSize::Medium);
            else
            {
                testWindow->delText(testWindowText);
                testWindowText = nullptr;
            }
            break;

        case TESTWINDOWPICTUREENTRY:
            assert(testWindow);
            if(testWindowText2)
            {
                testWindow->delText(testWindowText2);
                testWindowText2 = nullptr;
            }
            testWindowText2 = testWindow->addText("Bildbereich betreten", Position(10, 220), FontSize::Medium);
            break;

        case TESTWINDOWPICTURELEAVE:
            assert(testWindow);
            if(testWindowText2)
            {
                testWindow->delText(testWindowText2);
                testWindowText2 = nullptr;
            }
            testWindowText2 = testWindow->addText("Bildbereich verlassen", Position(10, 220), FontSize::Medium);
            break;

        case TESTWINDOWQUITMESSAGE:
            assert(testWindow);
            testWindow->setWaste();
            testWindow = nullptr;
            break;

        case TESTWINDOW2QUITMESSAGE:
            assert(testWindow2);
            testWindow2->setWaste();
            testWindow2 = nullptr;
            break;

        case CALL_FROM_GAMELOOP:
            if(counter % 10 == 0)
            {
                if(counterText)
                {
                    if(SubMenu->delText(counterText))
                        counterText = nullptr;
                }
                if(!counterText)
                {
                    counterText =
                      SubMenu->addText(helpers::format("counter: %d", counter), Position(100, 20), FontSize::Small);
                }

                if(TextFrom_testTextfield)
                {
                    SubMenu->delText(TextFrom_testTextfield);
                    TextFrom_testTextfield = nullptr;
                }
                TextFrom_testTextfield = SubMenu->addText("Der Text im Textfeld lautet: " + testTextfield->getText(),
                                                          Position(200, 400), FontSize::Large);
            }
            counter++;
            break;

        default: break;
    }
}
#endif
