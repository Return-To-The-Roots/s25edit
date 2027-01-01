// Copyright (C) 2026 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Rect.h"
#include <optional>

/// Limits drawing to an area of the view until the object is destroyed.
/// Inside another ScopedScissor, only the intersection of both areas is drawn.
class ScopedScissor
{
public:
    /// The area is given in view coordinates
    explicit ScopedScissor(const Rect& area);
    ~ScopedScissor();

    ScopedScissor(const ScopedScissor&) = delete;
    ScopedScissor& operator=(const ScopedScissor&) = delete;

private:
    /// Area of the outer ScopedScissor in pixels of the GL drawable, unset if drawing wasn't limited
    std::optional<Rect> previousArea_;
};
