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

#include "base/_defs.h"
#include <wx/wrapsizer.h>
#include <utility>
#include <vector>

// Totals above a list: labels with bold values beside them. They go on more
// lines if the window is narrow. The controls belong to the window, and the
// sizer to the sizer where it is added.
class GoldTotals
{
public:
    // a label and its value
    using Item = std::pair<wxString, wxString>;

private:
    struct Pair
    {
        wxStaticText* w_label = nullptr;
        wxStaticText* w_value = nullptr;
    };

    std::vector<Pair> m_pair_a;
    wxWrapSizer* w_sizer = nullptr;

public:
    // pairs: the most that it can show
    explicit GoldTotals(wxWindow* win, size_t pairs = 18);

    wxSizer* sizer() const { return w_sizer; }
    void hide() { w_sizer->ShowItems(false); }
    // The caller must call Layout() of the window afterwards.
    void show(const std::vector<Item>& item_a);
    // the same for all of them; empty for none
    void setToolTip(const wxString& text);
};

// Set the label of a button and make it as wide as the label needs.
void set_button_label(wxButton* btn, const wxString& label);
