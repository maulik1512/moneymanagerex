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

#include <memory>
#include <vector>

#include "base/_defs.h"
#include "base/_types.h"
#include "_PanelBase.h"
#include "GoldList.h"
#include "GoldTotals.h"
#include "dialog/GoldDialog.h"
#include "dialog/GoldFilterDialog.h"
#include "model/Gold.h"

class mmFrame;

// The pages of "Jewellery & Gold" in the navigator.
class GoldPanel : public PanelBase
{
    friend class GoldList;

public:
    // Ids of the pages. An id > 0 is a digital gold account.
    enum PAGE {
        PAGE_ALL = -1, PAGE_PLANS = -2, PAGE_DIGITAL = -3, PAGE_JEWELLERY = -4, PAGE_GIFTS = -5
    };
    // Used with MENU_GOTOACCOUNT. It must not overlap with mmNavigatorItem.
    static const int GOTO_ID = 100001;

    static auto page_name(int64 page) -> const wxString;

private:
    struct Cell { wxString text; double number = 0.0; };
    struct Row
    {
        int64 id     = -1;
        int   icon   = 0;       // GoldList::ICON
        bool  is_dim = false;   // not owned any more
        std::vector<Cell> cell_a;   // the columns after the icon
        wxString info;          // shown below the buttons; not for jewellery
        bool has_gain = false;  // a plan with a gain or loss
        // jewellery and gifts
        bool is_gift     = false;   // it was received as a gift
        bool is_given    = false;   // it was the user's own jewellery
        bool is_returned = false;   // it went back to the shop
        bool is_traded   = false;   // the shop owes, or has owed, the value
        bool is_exchanged() const { return is_traded && !is_returned; }
        std::vector<wxString> search_a; // where a text is searched, in lower case
        // for the sums of the selected rows
        int    qty      = 1;
        double cost     = 0.0;
        double value    = 0.0;
        double gain     = 0.0;
        bool   is_gain_known = false;   // the cost and the value are known
        double to_mark  = 0.0;  // can be marked as paid
    };
    // What can be done on a page: a button, and an item of the popup menu.
    struct Command
    {
        enum KIND { KIND_ACTION = 0, KIND_OPEN, KIND_REPORTS, KIND_EXPORT, KIND_ATTACHMENTS };
        KIND       kind = KIND_ACTION;
        GoldAction action = GoldAction::RATE;
        wxString   button;
        wxString   tip;
        wxString   menu;
        wxButton*  btn = nullptr;
    };

    // the jewellery that is shown; it is kept until the application is closed
    static auto filter() -> GoldFilter&;

    int64 m_page = PAGE_ALL;
    std::vector<Row> m_row_a;
    std::vector<Command> m_command_a;
    wxString m_tip;
    wxString m_worth_text;  // how the jewellery is counted in all other totals
    std::unique_ptr<GoldTotals> m_totals;
    // the next lines of the jewellery page
    std::unique_ptr<GoldTotals> m_weights;
    std::unique_ptr<GoldTotals> m_others;   // what most users do not have
    int m_entry_count = 0;  // of the jewellery, also without what the filter hides

    mmFrame*      w_frame    = nullptr;
    GoldList*     w_list     = nullptr;
    wxStaticText* w_title    = nullptr;
    wxButton*     w_rate_btn = nullptr;
    // only on the jewellery page
    wxButton*         w_date_btn    = nullptr;
    wxDatePickerCtrl* w_start_date  = nullptr;
    wxDatePickerCtrl* w_end_date    = nullptr;
    wxStaticText*     w_sort_text   = nullptr;
    wxButton*         w_filter_btn  = nullptr;
    wxBitmapButton*   w_clear_btn   = nullptr;
    wxStaticText*     w_filter_info = nullptr; // it is there only if a filter is on
    wxPanel*      w_legend   = nullptr; // what the colours of the rows mean
    wxPanel*      w_bottom   = nullptr; // it has the buttons
    wxStaticText* w_info     = nullptr;

public:
    GoldPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id, int64 page);

    // override PanelBase
    virtual auto buildPage() const -> wxString override;
    virtual void sortList() override;

    // the page can be shown in this panel, because it has the same columns
    bool canShow(int64 page) const { return page_layout(page) == page_layout(m_page); }
    void showPage(int64 page);
    void refreshList();

private:
    static auto page_layout(int64 page) -> GoldList::LAYOUT;

    void createControls();
    void createCommands();
    void addLegend(wxSizer* sizer);
    void fillLegend();
    void colourLegend();
    void addFilters(wxSizer* sizer);
    void addSearch(wxWindow* win, wxSizer* sizer, int height);
    void showDateMenu();
    void onDatePicked(bool is_start);
    void openFilter();
    // show which filters are on
    void updateFilters();
    // the caller must call Layout() afterwards
    void updateSortText();
    void loadAll();
    void loadPlans();
    void loadDigital();
    void loadEntries();
    void loadJewellery();
    void loadGifts();

    // The pages with items. They have a lower footer, a search, etc.
    bool isItemPage() const { return m_page == PAGE_JEWELLERY || m_page == PAGE_GIFTS; }
    // the page can have silver and platinum
    bool hasPieces() const {
        return m_page == PAGE_ALL || isItemPage();
    }

    auto row(long item) const -> const Row*;
    // the selected row; null if it is not only one
    auto selected() const -> const Row*;
    auto selectedRows() const -> std::vector<const Row*>;
    auto selectedIds() const -> std::vector<int64>;
    // the sums of some rows, after a label
    auto rowsInfo(
        const wxString& label, const std::vector<const Row*>& row_a
    ) const -> const wxString;
    auto getItem(long item, int col_id) const -> wxString;
    bool isEnabled(const Command& command) const;
    // what undoes a sale, a gift, etc. is there only if it can be used
    bool isShown(const Command& command) const;

    void updateBottomPanel();
    void showPopupMenu(wxWindow* win, const wxPoint& pos);
    void showReportMenu(wxWindow* win, const wxPoint& pos);
    void exportExcel();
    // is_direct: if there is only one file, open it
    void openAttachments(bool is_direct);
    // select the next row that has the text
    void searchText(const wxString& value);
    void runCommand(const Command& command);
    void onListItemActivated();
    bool deleteSelected();
};
