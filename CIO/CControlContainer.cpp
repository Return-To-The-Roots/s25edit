// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2021 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CControlContainer.h"
#include "../Texture.h"
#include "../globals.h"
#include "CButton.h"
#include "CDropDown.h"
#include "CFont.h"
#include "CPicture.h"
#include "CSelectBox.h"
#include "CTextfield.h"
#include "helpers/containerUtils.h"

CControlContainer::CControlContainer(int pic_background) : CControlContainer(pic_background, BorderSizes{}) {}
CControlContainer::CControlContainer(int pic_background, BorderSizes border)
    : border(border), pic_background(pic_background)
{}

CControlContainer::~CControlContainer() noexcept = default;

void CControlContainer::setBackgroundPicture(int pic_background)
{
    this->pic_background = pic_background;
}

void CControlContainer::onMouseMotion(const SDL_MouseMotionEvent& motion)
{
    for(const auto& picture : pictures)
        picture->onMouseMotion(motion);
    for(const auto& button : buttons)
        button->onMouseMotion(motion);
    for(const auto& selectbox : selectboxes)
        selectbox->onMouseMotion(motion);
    for(const auto& dropDown : dropDowns)
        dropDown->onMouseMotion(motion);
}

void CControlContainer::onMouseButton(const SDL_MouseButtonEvent& button)
{
    // Open drop-down lists are on top of the other controls
    for(const auto& dropDown : dropDowns)
    {
        if(dropDown->onMouseButton(button))
            return;
    }
    for(const auto& picture : pictures)
    {
        if(picture->onMouseButton(button))
            selectedPicture_ = picture.get();
    }
    for(const auto& i : buttons)
        i->onMouseButton(button);
    for(const auto& textfield : textfields)
        textfield->onMouseButton(button);
    for(const auto& selectbox : selectboxes)
        selectbox->onMouseButton(button);
}

void CControlContainer::onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos)
{
    for(const auto& selectbox : selectboxes)
        selectbox->onMouseWheel(wheel, mousePos);
    for(const auto& dropDown : dropDowns)
        dropDown->onMouseWheel(wheel, mousePos);
}

void CControlContainer::onKey(const SDL_KeyboardEvent& key)
{
    for(const auto& textfield : textfields)
        textfield->onKey(key);
}

void CControlContainer::onTextInput(const SDL_TextInputEvent& input)
{
    for(const auto& textfield : textfields)
        textfield->onTextInput(input);
}

template<class T, class U>
bool CControlContainer::eraseElement(T& collection, const U* element)
{
    const auto it = helpers::findIf(collection, [element](const auto& cur) { return cur.get() == element; });
    if(it != collection.end())
    {
        collection.erase(it);
        return true;
    }
    return false;
}

CButton* CControlContainer::addButton(void callback(int), int clickedParam, Position pos, Extent size, int color,
                                      const char* text, int picture)
{
    pos = pos + Position(border.left, border.top);

    buttons.emplace_back(std::make_unique<CButton>(callback, clickedParam, pos, size, color, text, picture));
    return buttons.back().get();
}

bool CControlContainer::delButton(CButton* ButtonToDelete)
{
    return eraseElement(buttons, ButtonToDelete);
}

CFont* CControlContainer::addText(std::string string, Position pos, FontSize fontsize, FontColor color, FontAlign align)
{
    pos = pos + Position(border.left, border.top);

    texts.emplace_back(std::make_unique<CFont>(std::move(string), pos, fontsize, color, align));
    return texts.back().get();
}

bool CControlContainer::delText(CFont* TextToDelete)
{
    return eraseElement(texts, TextToDelete);
}

CPicture* CControlContainer::addPicture(void callback(int), int clickedParam, Position pos, int picture, Extent maxSize)
{
    pos = pos + Position(border.left, border.top);

    pictures.emplace_back(std::make_unique<CPicture>(callback, clickedParam, pos, picture, maxSize));
    return pictures.back().get();
}

bool CControlContainer::delPicture(CPicture* PictureToDelete)
{
    if(selectedPicture_ == PictureToDelete)
        selectedPicture_ = nullptr;
    return eraseElement(pictures, PictureToDelete);
}

int CControlContainer::addStaticPicture(Position pos, int picture)
{
    if(picture < 0)
        return -1;
    pos = pos + Position(border.left, border.top);

    unsigned id = static_pictures.empty() ? 0u : static_pictures.back().id + 1u;
    static_pictures.emplace_back(Picture{pos, picture, id});
    return id;
}

bool CControlContainer::delStaticPicture(int picId)
{
    if(picId < 0)
        return false;
    const auto it =
      helpers::findIf(static_pictures, [picId](const auto& pic) { return static_cast<unsigned>(picId) == pic.id; });
    if(it != static_pictures.end())
    {
        static_pictures.erase(it);
        return true;
    }
    return false;
}

CTextfield* CControlContainer::addTextfield(Position pos, unsigned maxChars, FontSize fontsize, FontColor text_color,
                                            int bg_color, bool button_style)
{
    pos = pos + Position(border.left, border.top);

    textfields.emplace_back(std::make_unique<CTextfield>(pos, maxChars, fontsize, text_color, bg_color, button_style));
    return textfields.back().get();
}

bool CControlContainer::delTextfield(CTextfield* TextfieldToDelete)
{
    return eraseElement(textfields, TextfieldToDelete);
}

CSelectBox* CControlContainer::addSelectBox(Position pos, Extent size, FontSize fontsize, FontColor text_color,
                                            int bg_color)
{
    pos += Position(border.left, border.top);

    selectboxes.emplace_back(std::make_unique<CSelectBox>(pos, size, fontsize, text_color, bg_color));
    return selectboxes.back().get();
}

bool CControlContainer::delSelectBox(CSelectBox* SelectBoxToDelete)
{
    return eraseElement(selectboxes, SelectBoxToDelete);
}

void CControlContainer::addDropDown(Position pos, Extent size, std::vector<std::string> items, unsigned selectedIndex,
                                    std::function<void(unsigned)> callback)
{
    pos += Position(border.left, border.top);

    dropDowns.emplace_back(
      std::make_unique<CDropDown>(pos, size, std::move(items), selectedIndex, std::move(callback)));
}

void CControlContainer::drawChildren(Position origin)
{
    for(const auto& picture : pictures)
        picture->draw(origin);
    for(const auto& text : texts)
        text->draw(origin);
    for(const auto& textfield : textfields)
        textfield->draw(origin);
    for(const auto& selectbox : selectboxes)
        selectbox->draw(origin);
    for(const auto& button : buttons)
        button->draw(origin);
    for(const auto& static_picture : static_pictures)
    {
        getBmpTexture(static_picture.pic).draw(origin + static_picture.pos);
    }
    // Keep open drop-down lists on top of the other controls
    for(const auto& dropDown : dropDowns)
        dropDown->draw(origin);
}
