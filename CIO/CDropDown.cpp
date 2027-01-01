// Copyright (C) 2026 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CDropDown.h"
#include "../Texture.h"
#include "CButton.h"
#include "CFont.h"
#include "CSelectBox.h"
#include "CollisionDetection.h"
#include <algorithm>
#include <cassert>

namespace {
constexpr FontSize fontSize = FontSize::Medium;
/// Gap between the field and the list
constexpr int listGap = 2;
/// Distance of the text from the left border of the field
constexpr int textPaddingX = 4;
/// Longer lists get a scrollbar
constexpr unsigned maxVisibleItems = 15;
} // namespace

CDropDown::CDropDown(Position pos, Extent size, std::vector<std::string> items, unsigned selectedIndex,
                     std::function<void(unsigned)> callback)
    : pos_(pos), size_(size), items_(std::move(items)), selectedIndex_(selectedIndex), callback_(std::move(callback))
{
    assert(selectedIndex_ < items_.size());
    arrowButton_ = std::make_unique<CButton>(nullptr, 0, pos_ + Position(size_.x - size_.y, 0),
                                             Extent(size_.y, size_.y), BUTTON_GREY, nullptr, PICTURE_SMALL_ARROW_DOWN);

    const auto numItems = static_cast<unsigned>(items_.size());
    const unsigned listHeight = CSelectBox::getHeightForEntries(std::min(numItems, maxVisibleItems), fontSize);
    list_ = std::make_unique<CSelectBox>(pos_ + Position(0, static_cast<int>(size_.y) + listGap),
                                         Extent(size_.x, listHeight), fontSize, FontColor::Yellow, BUTTON_GREY);
    const auto onSelect = [this](int index) {
        open_ = false;
        selectedIndex_ = static_cast<unsigned>(index);
        callback_(selectedIndex_);
    };
    for(unsigned i = 0; i < numItems; i++)
        list_->addOption(items_[i], onSelect, static_cast<int>(i));
}

CDropDown::~CDropDown() = default;

void CDropDown::onMouseMotion(const SDL_MouseMotionEvent& motion)
{
    arrowButton_->onMouseMotion(motion);
    if(open_)
        list_->onMouseMotion(motion);
}

bool CDropDown::onMouseButton(const SDL_MouseButtonEvent& button)
{
    arrowButton_->onMouseButton(button);
    if(button.button != SDL_BUTTON_LEFT)
        return false;

    const Position mousePos(button.x, button.y);
    if(button.state == SDL_PRESSED && isPointInRect(mousePos, Rect(pos_, size_)))
    {
        // Not consumed, so other drop-downs close their lists
        open_ = !open_;
        if(open_)
            list_->scrollToEntry(static_cast<int>(selectedIndex_));
        return false;
    }
    if(!open_)
        return false;
    const bool inList = isPointInRect(mousePos, Rect(list_->getPos(), list_->getSize()));
    if(button.state == SDL_PRESSED && !inList)
    {
        open_ = false;
        return false;
    }

    list_->onMouseButton(button);
    // Items are only highlighted while the mouse button is pressed
    if(button.state == SDL_RELEASED)
        list_->clearHighlight();
    return inList;
}

void CDropDown::onMouseWheel(const SDL_MouseWheelEvent& wheel, Position mousePos)
{
    if(open_)
        list_->onMouseWheel(wheel, mousePos);
}

void CDropDown::draw(Position parentOrigin) const
{
    const Position absPos = parentOrigin + pos_;

    drawButtonBox(Rect(absPos, Extent(size_.x - size_.y, size_.y)), true, BUTTON_GREY_BACKGROUND, BUTTON_GREY_DARK);
    const int textY = (static_cast<int>(size_.y) - static_cast<int>(getFontHeight(fontSize))) / 2;
    CFont::draw(items_[selectedIndex_], absPos + Position(textPaddingX, textY), fontSize, FontColor::Yellow,
                FontAlign::Left);
    arrowButton_->draw(parentOrigin);

    if(open_)
        list_->draw(parentOrigin);
}
