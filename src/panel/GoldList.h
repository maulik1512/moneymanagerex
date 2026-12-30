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
#include "_ListBase.h"

class GoldPanel;

// The list of a page of "Jewellery & Gold". The rows are kept by GoldPanel.
class GoldList : public ListBase
{
    friend class GoldPanel;

    DECLARE_NO_COPY_CLASS(GoldList)
    wxDECLARE_EVENT_TABLE();

public:
    // Each layout has its own columns; their widths and order are saved separately.
    enum LAYOUT {
        LAYOUT_ALL = 0,
        LAYOUT_PLANS,
        LAYOUT_DIGITAL,
        LAYOUT_ENTRIES,
        LAYOUT_JEWELLERY,
        LAYOUT_GIFTS
    };
    enum ICON {
        ICON_PLAN = 0,
        ICON_DIGITAL,
        ICON_JEWELLERY,
        ICON_CLOSED,
        ICON_UPARROW,
        ICON_DOWNARROW
    };

private:
    // rows of what is not owned any more, e.g., jewellery that was sold
    wxSharedPtr<wxListItemAttr> w_dim_attr1, w_dim_attr2;
    // jewellery that was exchanged
    wxSharedPtr<wxListItemAttr> w_exchanged_attr1, w_exchanged_attr2;
    // jewellery that was returned to the shop
    wxSharedPtr<wxListItemAttr> w_returned_attr1, w_returned_attr2;
    // gifts that were received
    wxSharedPtr<wxListItemAttr> w_gift_attr1, w_gift_attr2;

    const LAYOUT m_layout;
    GoldPanel* w_panel = nullptr;
    bool m_is_update_pending = false;

public:
    GoldList(GoldPanel* panel, wxWindow* parent_win, LAYOUT layout);

    // what the looks of the rows with jewellery mean
    struct Look
    {
        wxString name;
        wxColour colour;
        bool     has_line;      // it is not in stock any more
    };
    auto looks() const -> std::vector<Look>;
    auto rowBackground() const -> wxColour { return w_attr1->GetBackgroundColour(); }

private:
    static auto layout_info(LAYOUT layout) -> const std::vector<ListColumnInfo>&;
    // the column with the date, or -1
    int dateColId() const;

    // override ListBase
    virtual void onColClick(wxListEvent& event) override;
    virtual int  getSortIcon(bool asc) const override;
    virtual auto OnGetItemAttr(long row) const -> wxListItemAttr* override;

    // override wxListCtrl
    virtual auto OnGetItemText(long item, long col_nr) const -> wxString override;
    virtual int  OnGetItemImage(long item) const override;
#ifdef __WXMSW__
    // draws a line through the rows of jewellery that is not in stock any more
    virtual bool MSWOnNotify(int idCtrl, WXLPARAM lParam, WXLPARAM* result) override;
    void drawLine(WXHDC hdc, long row) const;
#endif

    // show the rows of the panel again, and select those with these ids
    void doRefreshItems(const std::vector<int64>& select_id_a);
    // select one row and no other; or none
    void selectRow(long row);
    auto selectedRows() const -> std::vector<long>;
    // Show the details once, also after many events. The control does not send
    // an event for each row, when many rows are selected with Shift.
    void updateLater();

    void onMouseRightClick(  wxMouseEvent& event);
    void onListLeftClick(    wxMouseEvent& event);
    void onListItemActivated(wxListEvent&  event);
    void onListItemChanged(  wxListEvent&  event);
    void onListKeyDown(      wxListEvent&  event);
    void onKeyDown(          wxKeyEvent&   event);
};
