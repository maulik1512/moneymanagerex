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

#include "GoldList.h"
#include "GoldPanel.h"

#include <algorithm>

#include "util/mmImage.h"
#include "model/SettingModel.h"

#ifdef __WXMSW__
#include <wx/msw/wrapcctl.h>
#endif

wxBEGIN_EVENT_TABLE(GoldList, ListBase)
    EVT_RIGHT_DOWN(                   GoldList::onMouseRightClick)
    EVT_LEFT_DOWN(                    GoldList::onListLeftClick)
    EVT_LIST_ITEM_ACTIVATED(wxID_ANY, GoldList::onListItemActivated)
    EVT_LIST_ITEM_SELECTED(wxID_ANY,  GoldList::onListItemChanged)
    EVT_LIST_ITEM_DESELECTED(wxID_ANY, GoldList::onListItemChanged)
    EVT_LIST_ITEM_FOCUSED(wxID_ANY,   GoldList::onListItemChanged)
    EVT_LIST_KEY_DOWN(wxID_ANY,       GoldList::onListKeyDown)
    EVT_KEY_DOWN(                     GoldList::onKeyDown)
wxEND_EVENT_TABLE()

// The columns agree with the cells filled by GoldPanel.
const std::vector<ListColumnInfo>& GoldList::layout_info(LAYOUT layout)
{
    static const std::vector<ListColumnInfo> info_all = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Name"),             200, _FL, false, true  },
        { 2, true, _n("Items"),            70,  _FR, false, false },
        { 3, true, _n("Put In"),           130, _FR, false, false },
        { 4, true, _n("Value Today"),      130, _FR, false, false },
        { 5, true, _n("Gain/Loss"),        130, _FR, false, false },
    };
    static const std::vector<ListColumnInfo> info_plans = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Name"),             170, _FL, true,  true  },
        { 2, true, _n("Jeweller"),         130, _FL, true,  true  },
        { 3, true, _n("Monthly"),          90,  _FR, true,  false },
        { 4, true, _n("Paid"),             60,  _FR, true,  false },
        { 5, true, _n("Next Due"),         90,  _FL, true,  false },
        { 6, true, _n("Last Instalment"),  105, _FL, true,  false },
        { 7, true, _n("Paid In"),          100, _FR, true,  false },
        { 8, true, _n("Bonus Added"),      100, _FR, true,  false },
        { 9, true, _n("Balance"),          100, _FR, true,  false },
        { 10, true, _n("Status"),          130, _FL, true,  false },
        // the widths and the order are saved by id: add new columns at the end
        { 11, true, _n("Gain/Loss"),       100, _FR, true,  false },
        { 12, true, _n("Profit/Loss"),     160, _FR, true,  false },
    };
    static const std::vector<ListColumnInfo> info_digital = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Name"),             190, _FL, true,  true  },
        { 2, true, _n("Bought From"),      140, _FL, true,  true  },
        { 3, true, _n("Grams"),            90,  _FR, true,  false },
        { 4, true, _n("Average per Gram"), 120, _FR, true,  false },
        { 5, true, _n("Cost"),             110, _FR, true,  false },
        { 6, true, _n("Value Today"),      110, _FR, true,  false },
        { 7, true, _n("Gain/Loss"),        110, _FR, true,  false },
    };
    static const std::vector<ListColumnInfo> info_entries = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Date"),             90,  _FL, true,  false },
        { 2, true, _n("Entry"),            160, _FL, true,  false },
        { 3, true, _n("Grams"),            90,  _FR, true,  false },
        { 4, true, _n("Rate per Gram"),    110, _FR, true,  false },
        { 5, true, _n("Amount"),           110, _FR, true,  false },
        { 6, true, _n("Account"),          150, _FL, true,  false },
        { 7, true, _n("Notes"),            250, _FL, true,  true  },
    };
    // The date is shown before the name. The last two are hidden at first. Nothing
    // is expandable: with so many columns, the name would become too narrow.
    static const std::vector<ListColumnInfo> info_jewellery = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Name"),             150, _FL, true,  false },
        { 2, true, _n("Type"),             80,  _FL, true,  false },
        { 3, true, _n("Qty"),              40,  _FR, true,  false },
        { 4, true, _n("Shop"),             100, _FL, true,  false },
        { 5, true, _n("Date"),             80,  _FL, true,  false },
        { 6, true, _n("Metal"),            60,  _FL, true,  false },
        { 7, true, _n("Purity"),           50,  _FR, true,  false },
        { 8, true, _n("Gross Weight"),     85,  _FR, true,  false },
        { 9, true, _n("Net Weight"),       80,  _FR, true,  false },
        { 10, true, _n("Cost"),            95,  _FR, true,  false },
        { 11, true, _n("Paid Amount"),     95,  _FR, true,  false },
        { 12, true, _n("Left to Pay"),     95,  _FR, true,  false },
        { 13, true, _n("Metal Value"),     95,  _FR, true,  false },
        { 14, true, _n("Stone Value"),     90,  _FR, true,  false },
        { 15, true, _n("Value Today"),     95,  _FR, true,  false },
        { 16, true, _n("Gain/Loss"),       95,  _FR, true,  false },
        { 17, true, _n("Gain/Loss %"),     80,  _FR, true,  false },
        { 18, true, _n("Where It's Kept"), 150, _FL, true,  false },
        { 19, true, _n("Shop Balance"),    100, _FR, true,  false },
        { 20, true, _n("Notes"),           220, _FL, true,  false },
        // the widths and the order are saved by id: add new columns at the end
        { 21, true, _n("Belongs To"),      100, _FL, true,  false },
        { 22, true, _n("Billing Name"),    110, _FL, true,  false },
    };
    static const std::vector<ListColumnInfo> info_gifts = {
        { 0, true, _n("Icon"),             25,  _FL, false, false },
        { 1, true, _n("Date"),             90,  _FL, true,  false },
        { 2, true, _n("Name"),             170, _FL, true,  true  },
        { 3, true, _n("Qty"),              40,  _FR, true,  false },
        { 4, true, _n("Given To"),         110, _FL, true,  true  },
        { 5, true, _n("Occasion"),         100, _FL, true,  true  },
        { 6, true, _n("Metal"),            60,  _FL, true,  false },
        { 7, true, _n("Purity"),           55,  _FR, true,  false },
        { 8, true, _n("Gross Weight"),     90,  _FR, true,  false },
        { 9, true, _n("Net Weight"),       85,  _FR, true,  false },
        { 10, true, _n("How"),             135, _FL, true,  false },
        { 11, true, _n("Cost"),            100, _FR, true,  false },
        { 12, true, _n("Shop"),            110, _FL, true,  false },
        // the widths and the order are saved by id: add new columns at the end
        { 13, true, _n("Notes"),           200, _FL, true,  true  },
    };
    switch (layout) {
    case LAYOUT_PLANS:     return info_plans;
    case LAYOUT_DIGITAL:   return info_digital;
    case LAYOUT_ENTRIES:   return info_entries;
    case LAYOUT_JEWELLERY: return info_jewellery;
    case LAYOUT_GIFTS:     return info_gifts;
    default:               return info_all;
    }
}

// The ordinary colours of a row, with the text closer to the background.
static wxListItemAttr* new_dim_attr(const wxListItemAttr& attr)
{
    const wxColour fg = attr.GetTextColour();
    const wxColour bg = attr.GetBackgroundColour();
    auto mix = [](int f, int b) {
        return static_cast<unsigned char>((f + b) / 2);
    };
    return new wxListItemAttr(
        wxColour(
            mix(fg.Red(), bg.Red()), mix(fg.Green(), bg.Green()), mix(fg.Blue(), bg.Blue())
        ),
        bg, wxNullFont
    );
}

// A coloured text, which can be read on the background of the theme.
static wxListItemAttr* new_colour_attr(
    const wxListItemAttr& attr, const wxColour& on_light, const wxColour& on_dark
) {
    const wxColour bg = attr.GetBackgroundColour();
    const bool is_dark = (bg.Red() * 299 + bg.Green() * 587 + bg.Blue() * 114) < 128000;
    return new wxListItemAttr(is_dark ? on_dark : on_light, bg, wxNullFont);
}


// red
static wxListItemAttr* new_exchanged_attr(const wxListItemAttr& attr)
{
    return new_colour_attr(attr, wxColour(198, 40, 40), wxColour(255, 138, 128));
}

// blue
static wxListItemAttr* new_gift_attr(const wxListItemAttr& attr)
{
    return new_colour_attr(attr, wxColour(21, 101, 192), wxColour(144, 202, 249));
}

// violet
static wxListItemAttr* new_returned_attr(const wxListItemAttr& attr)
{
    return new_colour_attr(attr, wxColour(123, 31, 162), wxColour(206, 147, 216));
}

GoldList::GoldList(GoldPanel* panel, wxWindow* parent_win, LAYOUT layout) :
    ListBase(parent_win, wxID_ANY, layout == LAYOUT_JEWELLERY || layout == LAYOUT_GIFTS),
    w_dim_attr1(new_dim_attr(*w_attr1)),
    w_dim_attr2(new_dim_attr(*w_attr2)),

    w_exchanged_attr1(new_exchanged_attr(*w_attr1)),
    w_exchanged_attr2(new_exchanged_attr(*w_attr2)),
    w_returned_attr1(new_returned_attr(*w_attr1)),
    w_returned_attr2(new_returned_attr(*w_attr2)),
    w_gift_attr1(new_gift_attr(*w_attr1)),
    w_gift_attr2(new_gift_attr(*w_attr2)),
    m_layout(layout),
    w_panel(panel)
{
    mmImage::themeMetaColour(this, mmImage::COLOR_LISTPANEL);

    static const wxString name_a[] = {
        "GOLD", "GOLD_PLANS", "GOLD_DIGITAL", "GOLD_ENTRIES",
        // With a new name, an earlier order is not used, and the new one is
        // shown once.
        "GOLD_JEWELLERY_3",
        "GOLD_GIFTS_2"
    };
    m_setting_name = name_a[layout];
    o_sort_prefix  = m_setting_name;
    m_col_info_id  = layout_info(layout);
    m_col_id_nr    = ListColumnInfo::getListId(m_col_info_id);
    if (layout == LAYOUT_PLANS)
        m_col_id_nr = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 11, 9, 12, 10 };
    // the date is the first
    if (layout == LAYOUT_JEWELLERY)
        m_col_id_nr = {
            0, 5, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22
        };
    if (layout != LAYOUT_ALL) {
        // by name; if there is a date, the latest first
        const int date_id = dateColId();
        m_sort_col_id = { date_id >= 0 ? date_id : 1 };
        m_sort_asc    = { date_id < 0 };
    }
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) { updateLater(); event.Skip(); });
    Bind(wxEVT_KEY_UP,  [this](wxKeyEvent& event)   { updateLater(); event.Skip(); });

    const bool is_first = SettingModel::instance().getRaw("LIST_" + m_setting_name, "").empty();
    createColumns();

    // hidden until the user shows them with the menu of the columns
    if (layout == LAYOUT_JEWELLERY && is_first) {
        for (int col_id : { 21, 22 }) {
            m_col_hidden_id.insert(col_id);
            SetColumnWidth(getColNr_Id(col_id), 0);
        }
        savePref();
    }
}

int GoldList::dateColId() const
{
    return (m_layout == LAYOUT_JEWELLERY) ? 5 :
        (m_layout == LAYOUT_ENTRIES || m_layout == LAYOUT_GIFTS) ? 1 : -1;
}

int GoldList::getSortIcon(bool asc) const
{
    return asc ? ICON_UPARROW : ICON_DOWNARROW;
}

wxString GoldList::OnGetItemText(long item, long col_nr) const
{
    return w_panel->getItem(item, getColId_Nr(static_cast<int>(col_nr)));
}

int GoldList::OnGetItemImage(long item) const
{
    const GoldPanel::Row* row_n = w_panel->row(item);
    return row_n ? row_n->icon : -1;
}

wxListItemAttr* GoldList::OnGetItemAttr(long row) const
{
    const GoldPanel::Row* row_n = w_panel->row(row);
    if (row_n && !row_n->is_dim && row_n->is_gift)
        return (row % 2) ? w_gift_attr2.get() : w_gift_attr1.get();
    if (!row_n || !row_n->is_dim)
        return ListBase::OnGetItemAttr(row);
    if (row_n->is_returned)
        return (row % 2) ? w_returned_attr2.get() : w_returned_attr1.get();
    if (row_n->is_exchanged())
        return (row % 2) ? w_exchanged_attr2.get() : w_exchanged_attr1.get();
    return (row % 2) ? w_dim_attr2.get() : w_dim_attr1.get();
}

std::vector<GoldList::Look> GoldList::looks() const
{
    return {
        { _t("Bought"),    w_attr1->GetTextColour(),           false },
        { _t("Gift"),      w_gift_attr1->GetTextColour(),      false },
        { _t("Exchanged"), w_exchanged_attr1->GetTextColour(), true },
        { _t("Sold"),      w_dim_attr1->GetTextColour(),       true },
        { _t("Returned"),  w_returned_attr1->GetTextColour(),  true }
    };
}

#ifdef __WXMSW__
bool GoldList::MSWOnNotify(int idCtrl, WXLPARAM lParam, WXLPARAM* result)
{
    const bool is_done = ListBase::MSWOnNotify(idCtrl, lParam, result);

    // the header sends the same notification
    const NMHDR* header_n = reinterpret_cast<const NMHDR*>(lParam);
    if (m_layout != LAYOUT_JEWELLERY || !w_panel ||
        header_n->code != static_cast<UINT>(NM_CUSTOMDRAW) || header_n->hwndFrom != GetHwnd()
    )
        return is_done;

    const NMCUSTOMDRAW& draw = reinterpret_cast<const NMLVCUSTOMDRAW*>(lParam)->nmcd;
    if (draw.dwDrawStage != CDDS_ITEMPREPAINT && draw.dwDrawStage != CDDS_ITEMPOSTPAINT)
        return is_done;
    const long row = static_cast<long>(draw.dwItemSpec);
    const GoldPanel::Row* row_n = (row >= 0 && row < GetItemCount()) ? w_panel->row(row) : nullptr;
    if (!row_n || !row_n->is_dim)
        return is_done;

    // In the dark mode, wxWidgets has just painted the whole row, and there is no
    // notification after it. Otherwise ask for one, and draw the line then.
    if (draw.dwDrawStage == CDDS_ITEMPOSTPAINT || (is_done && (*result & CDRF_SKIPDEFAULT)))
        drawLine(draw.hdc, row);
    else {
        *result = (is_done ? *result : CDRF_DODEFAULT) | CDRF_NOTIFYPOSTPAINT;
        return true;
    }
    return is_done;
}

void GoldList::drawLine(WXHDC hdc, long row) const
{
    // the whole row, also what is scrolled out of the window
    wxRect rect;
    if (!GetItemRect(row, rect))
        return;
    const int width = std::max(FromDIP(1), 1);
    // a little above the middle, so that a minus sign is not under the line
    const int y = rect.y + rect.height / 2 - std::max(GetCharHeight() / 10, 1) - width / 2;
    const RECT line = { rect.x, y, rect.x + rect.width, y + width };
    const wxColour colour = OnGetItemAttr(row)->GetTextColour();
    const HBRUSH brush = ::CreateSolidBrush(
        RGB(colour.Red(), colour.Green(), colour.Blue())
    );
    ::FillRect(static_cast<HDC>(hdc), &line, brush);
    ::DeleteObject(brush);
}
#endif

void GoldList::doRefreshItems(const std::vector<int64>& select_id_a)
{
    selectRow(-1);
    DeleteAllItems();
    const long count = static_cast<long>(w_panel->m_row_a.size());
    SetItemCount(count);
    if (count > 0)
        RefreshItems(0, count - 1);

    // with only one, there is nothing to choose
    std::vector<long> row_a;
    if (count == 1)
        row_a.push_back(0);
    else {
        for (long i = 0; i < count; ++i) {
            const int64 id = w_panel->m_row_a[i].id;
            if (std::find(select_id_a.begin(), select_id_a.end(), id) != select_id_a.end())
                row_a.push_back(i);
        }
    }
    selectRow(row_a.empty() ? -1 : row_a.front());
    for (size_t i = 1; i < row_a.size(); ++i)
        SetItemState(row_a[i], wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    if (row_a.size() > 1)
        w_panel->updateBottomPanel();
}

std::vector<long> GoldList::selectedRows() const
{
    std::vector<long> row_a;
    long row = -1;
    while ((row = GetNextItem(row, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1)
        row_a.push_back(row);
    return row_a;
}

void GoldList::updateLater()
{
    if (m_is_update_pending)
        return;
    m_is_update_pending = true;
    CallAfter([this]() {
        m_is_update_pending = false;
        w_panel->updateBottomPanel();
    });
}

void GoldList::selectRow(long row)
{
    for (long old_row : selectedRows()) {
        if (old_row != row)
            SetItemState(old_row, 0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    }
    if (row >= 0) {
        SetItemState(row,
            wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
            wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED
        );
        EnsureVisible(row);
    }
    w_panel->updateBottomPanel();
}

void GoldList::onColClick(wxListEvent& event)
{
    const int col_nr = (event.GetId() == MENU_HEADER_SORT) ? m_sel_col_nr : event.GetColumn();
    if (!isValidColNr(col_nr))
        return;

    const int col_id = getColId_Nr(col_nr);
    if (m_sort_col_id.empty() || !m_col_info_id[col_id].sortable)
        return;

    if (m_sort_col_id[0] != col_id)
        m_sort_col_id[0] = col_id;
    else if (event.GetId() != MENU_HEADER_SORT)
        m_sort_asc[0] = !m_sort_asc[0];
    updateSortIcon();
    savePref();

    const std::vector<int64> select_id_a = w_panel->selectedIds();
    w_panel->sortList();
    w_panel->updateSortText();
    doRefreshItems(select_id_a);
}

void GoldList::onMouseRightClick(wxMouseEvent& event)
{
    int flags = wxLIST_HITTEST_ONITEM;
    const long row = HitTest(event.GetPosition(), flags);
    // the menu is for all selected rows, if it is opened on one of them
    if (row < 0 || GetItemState(row, wxLIST_STATE_SELECTED) == 0)
        selectRow(row);
    else
        w_panel->updateBottomPanel();
    w_panel->showPopupMenu(this, event.GetPosition());
}

void GoldList::onListLeftClick(wxMouseEvent& event)
{
    int flags = wxLIST_HITTEST_ONITEM;
    if (HitTest(event.GetPosition(), flags) == wxNOT_FOUND)
        selectRow(-1);
    event.Skip();
}

void GoldList::onListItemActivated(wxListEvent& WXUNUSED(event))
{
    w_panel->onListItemActivated();
}

void GoldList::onListItemChanged(wxListEvent& WXUNUSED(event))
{
    updateLater();
}

void GoldList::onKeyDown(wxKeyEvent& event)
{
    if (event.GetModifiers() != wxMOD_CONTROL || event.GetKeyCode() != 'A' ||
        HasFlag(wxLC_SINGLE_SEL)
    ) {
        event.Skip();
        return;
    }
    for (long row = 0; row < GetItemCount(); ++row)
        SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    updateLater();
}

void GoldList::onListKeyDown(wxListEvent& event)
{
    if (event.GetKeyCode() != WXK_DELETE || !w_panel->deleteSelected())
        event.Skip();
}
