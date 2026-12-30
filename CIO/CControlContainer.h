// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "defines.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class CButton;
class CDropDown;
class CFont;
class CPicture;
class CTextfield;
class CSelectBox;

/// Pixel thickness of a window's frame border on each edge.
struct BorderSizes
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

class CControlContainer
{
    friend class CDebug;

private:
    struct Picture
    {
        Position pos;
        int pic;
        unsigned id;
    };

    // if waste is true, the menu will be delete within the game loop
    BorderSizes border;
    bool waste = false;
    int pic_background;
    std::vector<std::unique_ptr<CButton>> buttons;
    std::vector<std::unique_ptr<CFont>> texts;
    std::vector<std::unique_ptr<CPicture>> pictures;
    std::vector<std::unique_ptr<CTextfield>> textfields;
    std::vector<std::unique_ptr<CSelectBox>> selectboxes;
    std::vector<std::unique_ptr<CDropDown>> dropDowns;
    std::vector<Picture> static_pictures;

    template<class T, class U>
    bool eraseElement(T& collection, const U* element);

protected:
    /// Picture that was clicked last or selected by default
    const CPicture* selectedPicture_ = nullptr;

    /// Draw the container's background and child elements
    /// @param parentOrigin  Absolute position of the parent container.
    virtual void draw(Position parentOrigin) = 0;
    /// Draw children at the given origin (calls each child's Draw).
    void drawChildren(Position origin);

    auto& getTextFields() { return textfields; }
    const auto& getTextFields() const { return textfields; }
    auto& getPictures() { return pictures; }
    int getBackground() const { return pic_background; }

public:
    CControlContainer(int pic_background);
    CControlContainer(int pic_background, BorderSizes border);
    virtual ~CControlContainer() noexcept;
    // Access
    BorderSizes getBorderSizes() const { return border; }
    Extent getBorderSize() const
    {
        return {static_cast<unsigned>(border.left + border.right), static_cast<unsigned>(border.top + border.bottom)};
    }
    void setBackgroundPicture(int pic_background);
    virtual void onMouseMotion(const SDL_MouseMotionEvent& motion);
    virtual void onMouseButton(const SDL_MouseButtonEvent& button);
    void onKey(const SDL_KeyboardEvent& key);
    void onTextInput(const SDL_TextInputEvent& input);
    virtual void onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos);
    void setWaste() { waste = true; }
    bool isWaste() const { return waste; }
    // Methods
    CButton* addButton(void callback(int), int clickedParam, Position pos = {0, 0}, Extent size = {20, 20},
                       int color = BUTTON_GREY, const char* text = nullptr, int picture = -1);
    bool delButton(CButton* ButtonToDelete);
    CFont* addText(std::string string, Position pos, FontSize fontsize, FontColor color = FontColor::Yellow,
                   FontAlign align = FontAlign::Left);
    bool delText(CFont* TextToDelete);
    CPicture* addPicture(void callback(int), int clickedParam, Position pos, int picture, Extent maxSize = {0, 0});
    bool delPicture(CPicture* PictureToDelete);
    int addStaticPicture(Position pos, int picture);
    bool delStaticPicture(int picId);
    CTextfield* addTextfield(Position pos = {0, 0}, unsigned maxChars = 10, FontSize fontsize = FontSize::Large,
                             FontColor text_color = FontColor::Yellow, int bg_color = -1, bool button_style = false);
    bool delTextfield(CTextfield* TextfieldToDelete);
    CSelectBox* addSelectBox(Position pos, Extent size, FontSize fontsize = FontSize::Large,
                             FontColor text_color = FontColor::Yellow, int bg_color = -1);
    bool delSelectBox(CSelectBox* SelectBoxToDelete);
    void addDropDown(Position pos, Extent size, std::vector<std::string> items, unsigned selectedIndex,
                     std::function<void(unsigned)> callback);
};
