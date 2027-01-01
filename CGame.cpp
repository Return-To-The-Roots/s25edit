// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2024 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CGame.h"
#include "CIO/CMenu.h"
#include "CIO/CWindow.h"
#include "CMap.h"
#include "RttrConfig.h"
#include "callbacks.h"
#include "files.h"
#include "globals.h"
#include "s25util/LocaleHelper.h"
#include "s25util/StringConversion.h"
#include "s25util/file_handle.h"
#include <libsiedler2/ArchivItem_Ini.h>
#include <libsiedler2/ErrorCodes.h>
#include <libsiedler2/libsiedler2.h>
#include <glad/glad.h>
#include <boost/filesystem.hpp>
#include <boost/nowide/cstdio.hpp>
#include <boost/program_options.hpp>
#include <csignal>
#include <cstdio>
#include <exception>
#include <iostream>
#include <limits>
#ifdef _WIN32
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>
#endif

namespace bfs = boost::filesystem;

boost::program_options::variables_map parse_cmdline_args(int argc, char* argv[]);

CGame::CGame(Extent normalWindowSize, bool fullscreen)
    : Running(true), showLoadScreen(true), viewSize_(normalWindowSize), normalWindowSize_(normalWindowSize),
      fullscreen_(fullscreen), windowSize_(normalWindowSize)
{
    global::s2 = this;
}

CGame::~CGame()
{
    if(glContext_)
    {
        SDL_GL_DeleteContext(glContext_);
        glContext_ = nullptr;
    }
    global::s2 = nullptr;
}

int CGame::Execute()
{
    if(!Init())
        return -1;

    SDL_Event Event;
    lastFpsTick = SDL_GetTicks();
    lastFrameTime = SDL_GetTicks();
    framesPassedSinceLastFps = 0;

    while(Running)
    {
        while(SDL_PollEvent(&Event))
            EventHandling(&Event);

        GameLoop();
        Render();
    }

    // The window may have been resized or maximized since the last save
    SaveSettings();
    return 0;
}

void CGame::RenderPresent()
{
    const auto& cursorImg = Cursor.clicked ? (Cursor.button.right ? cross_ : cursorClicked_) : cursor_;
    cursorImg.draw(Cursor.pos);

    SDL_GL_SwapWindow(window_.get());
}

CMenu* CGame::RegisterMenu(std::unique_ptr<CMenu> Menu)
{
    for(auto& i : Menus)
        i->setInactive();

    Menu->setActive();
    Menus.emplace_back(std::move(Menu));

    return Menus.back().get();
}

bool CGame::UnregisterMenu(CMenu* Menu)
{
    auto it = std::find_if(Menus.begin(), Menus.end(), [Menu](const auto& cur) { return cur.get() == Menu; });
    if(it == Menus.end())
        return false;
    if(it != Menus.begin())
        it[-1]->setActive();
    Menus.erase(it);
    return true;
}

CWindow* CGame::RegisterWindow(std::unique_ptr<CWindow> Window)
{
    // first find the highest priority
    const auto itHighestPriority =
      std::max_element(Windows.cbegin(), Windows.cend(),
                       [](const auto& lhs, const auto& rhs) { return lhs->getPriority() < rhs->getPriority(); });
    const int highestPriority = itHighestPriority == Windows.cend() ? 0 : (*itHighestPriority)->getPriority();

    for(auto& i : Windows)
        i->setInactive();

    Window->setActive();
    Window->setPriority(highestPriority + 1);
    // The stored or default position may be outside of the view
    Window->moveIntoView();
    Windows.emplace_back(std::move(Window));

    return Windows.back().get();
}

bool CGame::UnregisterWindow(CWindow* Window)
{
    auto it = std::find_if(Windows.begin(), Windows.end(), [Window](const auto& cur) { return cur.get() == Window; });
    if(it == Windows.end())
        return false;
    if(it != Windows.begin())
        it[-1]->setActive();
    Windows.erase(it);
    return true;
}

void CGame::RegisterCallback(void (*callback)(int))
{
    assert(callback);
    Callbacks.push_back(callback);
}

bool CGame::UnregisterCallback(void (*callback)(int))
{
    auto it = std::find(Callbacks.begin(), Callbacks.end(), callback);
    if(it == Callbacks.end())
        return false;
    Callbacks.erase(it);
    return true;
}

void CGame::setMapObj(std::unique_ptr<CMap> MapObj)
{
    this->MapObj = std::move(MapObj);
}

CMap* CGame::getMapObj()
{
    return MapObj.get();
}

void CGame::delMapObj()
{
    MapObj.reset();
}

void CGame::enterEditor(std::unique_ptr<bobMAP> newMap, const boost::filesystem::path& filepath)
{
    for(auto& menu : Menus)
        menu->setWaste();
    callback::ShowStatus(MAP_QUIT);
    // A map can also be loaded while the options menu is open, so stop its callback as well
    callback::submenuOptions(MAP_QUIT);
    // Close the old map first. Closing it later would delete the pictures of the new map.
    delMapObj();
    setMapObj(std::make_unique<CMap>(std::move(newMap), filepath));
}

void CGame::LoadSettings()
{
    const bfs::path settingsPath = RTTRCONFIG.expandPath("<RTTR_USERDATA>/s25edit.ini");
    libsiedler2::Archiv settings;
    if(libsiedler2::load(settingsPath, settings) != 0)
        return;
    const auto* ini = dynamic_cast<const libsiedler2::ArchivItem_Ini*>(settings.find("editor"));
    if(!ini)
        return;
    // Ignore invalid values, as the file may have been edited by hand
    const auto getInt = [ini](const std::string& name, int defaultValue) {
        return s25util::fromStringClassicDef(ini->getValue(name, std::string()), defaultValue);
    };
    const int width = getInt("width", 0);
    const int height = getInt("height", 0);
    if(width > 0 && height > 0)
        normalWindowSize_ = Extent(width, height);
    maximized_ = getInt("maximized", maximized_) != 0;
    fullscreen_ = getInt("fullscreen", fullscreen_) != 0;
    const int fullscreenWidth = getInt("fullscreen_width", 0);
    const int fullscreenHeight = getInt("fullscreen_height", 0);
    if(fullscreenWidth > 0 && fullscreenHeight > 0)
        fullscreenResolution_ = Extent(fullscreenWidth, fullscreenHeight);
    const int guiScale = getInt("gui_scale", 0);
    if(guiScale >= static_cast<int>(minGuiScalePercent))
        guiScalePercent_ = guiScale;
    dragScrolling = getInt("drag_scrolling", dragScrolling) != 0;
}

void CGame::overrideSettings(const boost::program_options::variables_map& programOptions)
{
    const auto& widthOpt = programOptions["width"];
    const auto& heightOpt = programOptions["height"];
    const auto& fullscreenOpt = programOptions["fullscreen"];
    if(!widthOpt.defaulted())
        normalWindowSize_.x = widthOpt.as<unsigned>();
    if(!heightOpt.defaulted())
        normalWindowSize_.y = heightOpt.as<unsigned>();
    // A size only makes sense for a normal window
    if(!widthOpt.defaulted() || !heightOpt.defaulted())
        maximized_ = fullscreen_ = false;
    if(!fullscreenOpt.defaulted())
        fullscreen_ = fullscreenOpt.as<bool>();
}

void CGame::SaveSettings() const
{
    libsiedler2::Archiv settings;
    settings.push(std::make_unique<libsiedler2::ArchivItem_Ini>("editor"));
    auto& ini = dynamic_cast<libsiedler2::ArchivItem_Ini&>(*settings.find("editor"));
    ini.setValue("width", static_cast<int>(normalWindowSize_.x));
    ini.setValue("height", static_cast<int>(normalWindowSize_.y));
    ini.setValue("maximized", static_cast<int>(maximized_));
    ini.setValue("fullscreen", static_cast<int>(fullscreen_));
    const Extent fullscreenResolution = fullscreenResolution_.value_or(Extent(0, 0));
    ini.setValue("fullscreen_width", static_cast<int>(fullscreenResolution.x));
    ini.setValue("fullscreen_height", static_cast<int>(fullscreenResolution.y));
    ini.setValue("gui_scale", static_cast<int>(guiScalePercent_.value_or(0)));
    ini.setValue("drag_scrolling", static_cast<int>(dragScrolling));
    const bfs::path settingsPath = RTTRCONFIG.expandPath("<RTTR_USERDATA>/s25edit.ini");
    // The user data directory does not exist if the game was never started
    boost::system::error_code ec;
    bfs::create_directories(settingsPath.parent_path(), ec);
    if(ec)
    {
        std::cerr << "Could not create directory " << settingsPath.parent_path() << ": " << ec.message() << std::endl;
        return;
    }
    if(const int result = libsiedler2::write(settingsPath, settings))
    {
        std::cerr << "Could not save settings to " << settingsPath << ": " << libsiedler2::getErrorString(result)
                  << std::endl;
    }
}

void CGame::GameLoop()
{
    for(auto&& callback : Callbacks)
        callback(CALL_FROM_GAMELOOP);
    const auto isWaste = [](const auto& p) { return p->isWaste(); };
    auto itMenu = std::find_if(Menus.begin(), Menus.end(), isWaste);
    while(itMenu != Menus.end())
    {
        UnregisterMenu(itMenu->get());
        itMenu = std::find_if(Menus.begin(), Menus.end(), isWaste);
    }
    auto itWnd = std::find_if(Windows.begin(), Windows.end(), isWaste);
    while(itWnd != Windows.end())
    {
        UnregisterWindow(itWnd->get());
        itWnd = std::find_if(Windows.begin(), Windows.end(), isWaste);
    }
}

namespace {

#ifdef _WIN32
BOOL WINAPI ConsoleSignalHandler(DWORD dwCtrlType)
{
    switch(dwCtrlType)
    {
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_C_EVENT:
        {
            if(global::s2)
                global::s2->Running = false;
            return TRUE;
        }
        break;
    }
    return FALSE;
}
#else
bool killme = false;
void ConsoleSignalHandler(int /*sig*/)
{
    if(!killme)
        std::cerr << "Do you really want to terminate the program (y/n) : ";
    else
        std::cerr << "Do you really want to kill the program (y/n) : ";

    int c = getchar();
    if(c == 'j' || c == 'y' || c == 1079565930)
    {
        if(killme)
            exit(1);

        killme = true;
        if(global::s2)
            global::s2->Running = false;
    }
}
#endif

void WaitForEnter()
{
    static bool waited = false;
    if(waited)
        return;
    waited = true;
    std::cerr << "\n\nPress ENTER to close this window . . .\n";
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::cin.get();
}

void InstallSignalHandlers()
{
#ifdef _WIN32
    SetConsoleCtrlHandler(ConsoleSignalHandler, TRUE);
#else
    struct sigaction sa;
    sa.sa_handler = ConsoleSignalHandler;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
#endif
}

bool checkWriteable(const bfs::path& folder)
{
    if(!bfs::exists(folder))
    {
        boost::system::error_code ec;
        bfs::create_directories(folder, ec);
        if(ec)
            return false;
    }
    bfs::path testFileName = folder / bfs::unique_path();
    s25util::file_handle fp(boost::nowide::fopen(testFileName.string().c_str(), "wb"));
    if(!fp)
        return false;
    fp.reset();
    bfs::remove(testFileName);
    return true;
}
} // namespace

#undef main
int main(int argc, char* argv[])
{
    auto programOptions = parse_cmdline_args(argc, argv);

    // Enable UTF-8 locale for paths and text
    if(!LocaleHelper::init())
    {
        WaitForEnter();
        return 1;
    }
    if(!RTTRCONFIG.init())
    {
        std::cerr << "Failed to init program!" << std::endl;
        WaitForEnter();
        return 1;
    }

    global::gameDataFilePath = RTTRCONFIG.expandPath("<RTTR_GAME>");
    // Prefer application folder over user folder
    global::userMapsPath = RTTRCONFIG.expandPath("WORLDS");
    if(!checkWriteable(global::userMapsPath))
    {
        global::userMapsPath = RTTRCONFIG.expandPath(s25::folders::mapsOwn);
        if(!checkWriteable(global::userMapsPath))
        {
            std::cerr << "Could not find a writable folder for maps\nCheck " << global::userMapsPath << std::endl;
            return 1;
        }
    }
    std::cout << "Expecting S2 game files in " << global::gameDataFilePath << std::endl;
    std::cout << "Maps folder set to " << global::userMapsPath << std::endl;
    boost::system::error_code ec;
    boost::filesystem::create_directories(global::userMapsPath, ec);
    if(ec)
    {
        std::cerr << "Could not create " << global::userMapsPath << ": " << ec.message() << std::endl;
        WaitForEnter();
        return 1;
    }

    std::cout << "Initializing SDL...";
    // The hints are set by name, as older SDL headers lack some of the constants. SDL ignores hints it doesn't know.

    // On Windows, use points for window sizes and positions like on macOS and Wayland. SDL then also resizes the window
    // when it is moved to a display with different scaling.
    SDL_SetHint("SDL_WINDOWS_DPI_SCALING", "1");
#if defined(__LINUX__) || defined(__FREEBSD__) || defined(__OPENBSD__) || defined(__NETBSD__)
    // Prefer Wayland over X11, since the display scaling can only be detected on Wayland. The environment variable
    // SDL_VIDEODRIVER still takes precedence.
    SDL_SetHint("SDL_VIDEODRIVER", "wayland,x11");
    // sdl2-compat, which replaces SDL2 on some systems, hides the display scaling on Wayland by default
    SDL_SetHint("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY", "0");
    // On Wayland, SDL 2 locks the mouse when it wants to move the cursor, e.g. after switching to fullscreen. It never
    // releases the mouse again, because the system cursor stays hidden.
    SDL_SetHint("SDL_VIDEO_WAYLAND_EMULATE_MOUSE_WARP", "0");
#endif
    if(SDL_Init(SDL_INIT_EVERYTHING) < 0)
    {
        std::cout << "failure";
        return 1;
    }
    std::cout << "done\n";
    InstallSignalHandlers();
    int result = 0;
    try
    {
        auto s2 = std::make_unique<CGame>(
          Extent(programOptions["width"].as<unsigned>(), programOptions["height"].as<unsigned>()),
          programOptions["fullscreen"].as<bool>());
        s2->LoadSettings();
        s2->overrideSettings(programOptions);
        result = s2->Execute();
    } catch(...)
    {
        std::cerr << "Unhandled Exception" << std::endl;
        result = 1;
    }
    SDL_Quit();

    if(result)
        WaitForEnter();
    return result;
}

boost::program_options::variables_map parse_cmdline_args(int argc, char* argv[])
{
    using std::cout;
    using std::endl;
    using std::exception;
    namespace po = boost::program_options;

    po::variables_map result;

    try
    {
        po::options_description desc("Options");
        // clang-format off
        desc.add_options()
            ("help",                                                   "Show help")
            ("width",      po::value<unsigned>()->default_value(1024), "Set width")
            ("height",     po::value<unsigned>()->default_value(768),  "Set height")
            ("fullscreen", po::value<bool>()->default_value(false),    "Set fullscreen");
        // clang-format on

        po::store(po::parse_command_line(argc, argv, desc), result);
        po::notify(result);

        if(result.count("help"))
        {
            cout << desc << endl;
            exit(EXIT_SUCCESS);
        }
    } catch(exception& e)
    {
        cout << "error: " << e.what() << endl;
        exit(EXIT_SUCCESS);
    } catch(...)
    {
        cout << "Exception of unknown type!" << endl;
        exit(EXIT_SUCCESS);
    }

    return result;
}
