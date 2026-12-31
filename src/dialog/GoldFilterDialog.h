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

#include "base/_defs.h"
#include "base/mmDate.h"
#include "util/mmDateRange2.h"
#include "model/Gold.h"

// Which jewellery is shown. A value stays when its filter is switched off.
struct GoldFilter
{
    enum STATUS { STATUS_IN_STOCK = 0, STATUS_GONE };

    // The day it was bought or received: from a named range, or two typed dates.
    // A date without a value is an open end.
    bool    has_date  = false;
    bool    is_custom = false;
    mmDateRange2::Range range;
    mmDateN start_n;
    mmDateN end_n;

    bool     has_metal  = false;
    int      metal      = Metal::GOLD;  // Metal::COUNT is for what has no purity
    bool     has_purity = false;
    wxString purity;                    // see Metal::purity_name()
    bool     has_type   = false;
    wxString type;
    bool     has_shop   = false;
    wxString shop;
    bool     has_kept   = false;
    wxString kept;                      // where it is kept
    bool     has_status = false;
    STATUS   status     = STATUS_IN_STOCK;

    bool is_on() const {
        return has_date || has_metal || has_purity || has_type || has_shop || has_kept ||
            has_status;
    }
    void set_range(const mmDateRange2::Range& new_range);
    void set_dates(const mmDateN& new_start_n, const mmDateN& new_end_n);
    // the dates of a named range change with the day of today
    void refresh_dates();
    bool accepts(const AssetData& asset_d, const GoldPiece& piece) const;
    // the filters that are on, one on each line
    auto text() const -> const wxString;

    static auto metal_name(int metal) -> const wxString;
    static auto status_name(STATUS status) -> const wxString;
    // a blank value has a name too
    static auto value_name(const wxString& value) -> const wxString;
};

// Switch each filter on or off, and choose its value.
class GoldFilterDialog : public wxDialog
{
private:
    struct Line
    {
        wxCheckBox* w_check  = nullptr;
        wxChoice*   w_choice = nullptr;
    };

    GoldFilter m_filter;
    std::vector<mmDateRange2::Range> m_range_a;
    std::vector<wxString> m_purity_a;
    std::vector<wxString> m_type_a;
    std::vector<wxString> m_shop_a;
    std::vector<wxString> m_kept_a;

    Line m_metal, m_date, m_purity, m_type, m_shop, m_kept, m_status;
    wxDatePickerCtrl* w_start_date = nullptr;
    wxDatePickerCtrl* w_end_date   = nullptr;

public:
    GoldFilterDialog(
        wxWindow* parent_win,
        const GoldFilter& filter,
        const std::vector<mmDateRange2::Range>& range_a
    );

    auto filter() const -> const GoldFilter& { return m_filter; }

private:
    // the values that the jewellery has
    void loadValues();
    void createControls();
    auto addLine(
        wxWindow* win, wxSizer* sizer, const wxString& label,
        const std::vector<wxString>& name_a, int selection, bool is_on
    ) -> Line;
    // only what is checked can be changed
    void enableControls();
    void showRangeDates();
    void onDatePicked(bool is_start);
    void onReset();
    void onOk();
};
