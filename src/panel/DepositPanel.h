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

#include <vector>

#include <wx/listctrl.h>

#include "base/_defs.h"
#include "base/_types.h"
#include "_PanelBase.h"

class mmFrame;

// The list of all fixed and recurring deposits, EPF, PPF and NPS accounts. The
// figures are worked out from the entries. What is worked out from the terms is an
// estimate; it is never counted in a total.
class DepositPanel : public PanelBase
{
public:

    static auto page_name() -> const wxString;

private:
    struct Row
    {
        int64 id = -1;
        std::vector<wxString> cell_a;
    };

    mmFrame*  w_frame = nullptr;
    std::vector<Row> m_row_a;
    wxListCtrl*   w_list       = nullptr;
    wxStaticText* w_title      = nullptr;
    wxStaticText* w_total      = nullptr;
    wxStaticText* w_tip        = nullptr;
    wxButton*     w_new_btn    = nullptr;
    wxButton*     w_open_btn   = nullptr;
    wxButton*     w_action_btn = nullptr;

public:
    DepositPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id);

    // override PanelBase
    virtual auto buildPage() const -> wxString override;
    virtual void sortList() override {}

    void refreshList();

private:
    static auto column_names() -> std::vector<wxString>;

    void createControls();
    void updateButtons();
    // the selected deposit, or -1
    auto selectedId() const -> int64;
    void showNewMenu();
    void showActionMenu();
    void openSelected();
};
