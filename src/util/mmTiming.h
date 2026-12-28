/*******************************************************
 Copyright (C) 2026 maulik1512

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 ********************************************************/

#pragma once

#include <chrono>

// Writes how long an action took to mmex-timing.txt, in the folder of the
// user's settings. There are only fixed labels and counts in it: no names,
// amounts or paths. Nothing is sent anywhere.
// To switch it off, set ENABLED to false.
class mmTiming
{
public:
    static const bool ENABLED = true;

private:
    using Clock = std::chrono::steady_clock;
    const char* const m_label;
    const Clock::time_point m_start;
    long m_count = -1;

public:
    // measure from here to the end of the block; label must be a literal
    explicit mmTiming(const char* label);
    ~mmTiming();
    mmTiming(const mmTiming&) = delete;
    mmTiming& operator=(const mmTiming&) = delete;

    void count(size_t count) { m_count = static_cast<long>(count); }

    // measure an action that begins and ends in different functions
    static void start();
    static void stop(const char* label);

private:
    static void add(const char* label, Clock::time_point start, long count);
    static void flush();
};
