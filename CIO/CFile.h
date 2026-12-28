// Copyright (C) 2009 - 2021 Marc Vester (XaserLE)
// Copyright (C) 2009 - 2024 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// handling of the files and data types is mostly based on the file specification from the 'Return to the Roots'-Team

#pragma once

#include "defines.h"
#include <boost/filesystem/path.hpp>
#include <cstddef>
#include <cstdio>
#include <string>

struct bobMAP;

class CFile
{
private:
    static bool loadPAL;
    // write indices into the global arrays (global::bmpArray, global::shadowArray, global::palArray)
    static std::size_t bmpWriteIdx;
    static std::size_t shadowWriteIdx;
    static std::size_t palWriteIdx;
    // palette used for new pictures (index into global::palArray)
    static std::size_t palActualIdx;
    static bool initialized;

public:
    // Set write indices, allows one-past-end, ie. size()
    static void setBmpWriteIdx(std::size_t idx);
    static void setShadowWriteIdx(std::size_t idx);
    static void setPalWriteIdx(std::size_t idx);
    // Set used palettes
    static void setPalActualIdx(std::size_t idx);
    static void setPalToLastLoaded() { setPalActualIdx((palWriteIdx > 0) ? palWriteIdx - 1 : 0); }
    static void setPalToNextEmpty();

private:
    // Methods
    static bool read_lst(FILE* fp);
    static bool read_bob(FILE* fp); // not implemented yet
    static bool open_idx(const boost::filesystem::path& filepath);
    static bool read_bbm(FILE* fp);
    static bool read_lbm(FILE* fp, const boost::filesystem::path& filepath);
    static bool read_gou(FILE* fp);
    static bobMAP* read_wld(FILE* fp);
    static bobMAP* read_swd(FILE* fp);
    static bool save_lst(FILE* fp, void* data); // not implemented yet
    static bool save_bob(FILE* fp, void* data); // not implemented yet
    static bool save_idx(FILE* fp, void* data); // not implemented yet
    static bool save_bbm(FILE* fp, void* data); // not implemented yet
    static bool save_lbm(FILE* fp, void* data); // not implemented yet
    static bool save_wld(FILE* fp, void* data);
    static bool save_swd(FILE* fp, void* data);
    static bool read_bob01(FILE* fp); // not implemented yet
    static bool read_bob02(FILE* fp);
    /// Skip a font entry; text is drawn with the RTTR fonts instead
    static bool skip_bob03(FILE* fp);
    static bool read_bob04(FILE* fp, int player_color = PLAYER_BLUE);
    static bool read_bob05(FILE* fp);
    static bool read_bob07(FILE* fp);
    static bool read_bob14(FILE* fp);

public:
    static void init();
    static void* open_file(const boost::filesystem::path& filepath, char filetype, bool only_loadPAL = false);
    static bool save_file(const boost::filesystem::path& filepath, char filetype, void* data);
};
