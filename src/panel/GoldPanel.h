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

#include <wx/listctrl.h>
#include <wx/wrapsizer.h>

#include "_PanelBase.h"
#include "dialog/GoldDialog.h"

class mmFrame;

// The pages of "Jewellery & Gold" in the navigator.
class GoldPanel : public PanelBase
{
public:
    // Ids of the pages. An id > 0 is a digital gold account.
    enum PAGE { PAGE_ALL = -1, PAGE_PLANS = -2, PAGE_DIGITAL = -3, PAGE_JEWELLERY = -4 };
    // Used with MENU_GOTOACCOUNT. It must not overlap with mmNavigatorItem.
    static const int GOTO_ID = 100001;

    static auto page_name(int64 page) -> const wxString;

private:
    struct Column { wxString name; int width; bool is_number; };
    struct Cell   { wxString text; double number = 0.0; };
    struct Row    { int64 id = -1; bool is_dim = false; std::vector<Cell> cell_a; };
    struct Button { wxButton* btn; GoldAction action; };

    mmFrame* w_frame = nullptr;
    int64 m_page = PAGE_ALL;
    std::vector<Column> m_col_a;
    std::vector<Row> m_row_a;
    int m_sort_col = -1;
    bool m_sort_desc = false;
    int64 m_select_id = -1;

    wxStaticText* w_title   = nullptr;
    wxStaticText* w_summary = nullptr;
    wxStaticText* w_hint    = nullptr;
    wxWrapSizer*  w_btn_sizer = nullptr;
    wxListCtrl*   w_list    = nullptr;
    std::vector<Button> m_btn_a;

public:
    GoldPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id, int64 page);

    // override PanelBase
    virtual auto buildPage() const -> wxString override;
    virtual void sortList() override;

    int64 page() const { return m_page; }
    void showPage(int64 page);
    void refreshList();

private:
    void addButtons();
    void addButton(const wxString& label, GoldAction action, const wxString& tip = "");
    void loadAll();
    void loadPlans();
    void loadDigital();
    void loadEntries();
    void loadJewellery();
    void fillList();
    void updateButtons();
    auto selected() const -> const Row*;
    void run(GoldAction action);
    void onActivated();
};
