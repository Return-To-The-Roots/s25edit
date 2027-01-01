// Copyright (C) 2026 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScopedScissor.h"
#include "CGame.h"
#include "globals.h"
#include <glad/glad.h>
#include <array>

static void setScissorArea(const Rect& area)
{
    const Extent size = area.getSize();
    glScissor(area.left, area.top, size.x, size.y);
}

ScopedScissor::ScopedScissor(const Rect& area)
{
    Rect glArea = global::s2->viewToGL(area);
    if(glIsEnabled(GL_SCISSOR_TEST))
    {
        std::array<GLint, 4> box; // x, y, width, height
        glGetIntegerv(GL_SCISSOR_BOX, box.data());
        previousArea_ = Rect(Position(box[0], box[1]), Extent(box[2], box[3]));
        const Position origin = elMax(glArea.getOrigin(), previousArea_->getOrigin());
        // Without an intersection, the size must be 0 instead of negative
        const Position endPt = elMax(origin, elMin(glArea.getEndPt(), previousArea_->getEndPt()));
        glArea = Rect(origin, Extent(endPt - origin));
    }
    glEnable(GL_SCISSOR_TEST);
    setScissorArea(glArea);
}

ScopedScissor::~ScopedScissor()
{
    if(previousArea_)
        setScissorArea(*previousArea_);
    else
        glDisable(GL_SCISSOR_TEST);
}
