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

#include "mmTiming.h"

#include <wx/datetime.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/log.h>

#include "mmPath.h"

static const wxFileOffset s_max_size = 200 * 1024;

// the lines are written when the outermost action has ended
static int s_depth = 0;
static wxString s_text;
static bool s_is_started = false;
static std::chrono::steady_clock::time_point s_start;

mmTiming::mmTiming(const char* label) :
    m_label(label),
    m_start(Clock::now())
{
    ++s_depth;
}

mmTiming::~mmTiming()
{
    add(m_label, m_start, m_count);
    if (--s_depth == 0)
        flush();
}

void mmTiming::start()
{
    s_start = Clock::now();
    s_is_started = true;
}

void mmTiming::stop(const char* label)
{
    if (!s_is_started)
        return;
    s_is_started = false;
    add(label, s_start, -1);
    if (s_depth == 0)
        flush();
}

void mmTiming::add(const char* label, Clock::time_point start, long count)
{
    if (!ENABLED)
        return;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    // the inner parts come before the whole, and are indented
    const int indent = (s_depth > 1) ? 2 * (s_depth - 1) : 0;
    s_text += wxDateTime::Now().FormatISOCombined(' ') + "  " +
        wxString(' ', static_cast<size_t>(indent)) + label +
        wxString::Format(": %.1f ms", ms);
    if (count >= 0)
        s_text += wxString::Format(" (%ld)", count);
    s_text += "\n";
}

// A file that cannot be written is not an error.
void mmTiming::flush()
{
    if (s_text.empty())
        return;
    const wxLogNull no_log;
    wxFileName fname = mmPath::getUserDir(false);
    fname.SetFullName("mmex-timing.txt");
    const wxString path = fname.GetFullPath();

    wxFile file;
    bool is_open = file.Open(path, wxFile::write_append);
    if (is_open && file.Length() > s_max_size) {
        file.Close();
        is_open = file.Open(path, wxFile::write);
    }
    if (is_open)
        file.Write(s_text);
    s_text.clear();
}
