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

#include "GoldFilterDialog.h"

#include <algorithm>
#include <utility>

#include <wx/checkbox.h>

#include "base/_constants.h"
#include "util/_util.h"
#include "util/mmImage.h"
#include "util/mmPath.h"
#include "model/AssetModel.h"

// -- GoldFilter

void GoldFilter::set_range(const mmDateRange2::Range& new_range)
{
    range     = new_range;
    is_custom = false;
    has_date  = true;
    refresh_dates();
    // e.g., "All"
    has_date = start_n.has_value() || end_n.has_value();
}

void GoldFilter::set_dates(const mmDateN& new_start_n, const mmDateN& new_end_n)
{
    start_n   = new_start_n;
    end_n     = new_end_n;
    has_date  = start_n.has_value() || end_n.has_value();
    is_custom = has_date;
}

void GoldFilter::refresh_dates()
{
    if (!has_date || is_custom)
        return;
    // it has no default dates, so what is open stays without a value
    mmDateRange2 date_range = mmDateRange2();
    date_range.setRange(range);
    start_n = date_range.rangeStartN();
    end_n   = date_range.rangeEndN();
}

bool GoldFilter::accepts(const AssetData& asset_d, const GoldPiece& piece) const
{
    if (has_date) {
        const mmDate date = asset_d.m_start_date;
        if (start_n.has_value() && date < start_n.value())
            return false;
        if (end_n.has_value() && date > end_n.value())
            return false;
    }
    if (has_metal) {
        const int piece_metal = (piece.purity() > 0) ? static_cast<int>(piece.m_metal) : Metal::COUNT;
        if (piece_metal != metal)
            return false;
    }
    if (has_purity && piece.purity_name() != purity)
        return false;
    if (has_type && piece.m_category.CmpNoCase(type) != 0)
        return false;
    if (has_shop && piece.m_shop.CmpNoCase(shop) != 0)
        return false;
    if (has_kept && piece.m_kept_at.CmpNoCase(kept) != 0)
        return false;
    if (has_status && piece.is_out() != (status == STATUS_GONE))
        return false;
    return true;
}

const wxString GoldFilter::text() const
{
    wxString text;
    auto add = [&text](const wxString& label, const wxString& value) {
        text += (text.empty() ? "" : "\n") + label + ": " + value;
    };
    if (has_metal)
        add(_t("Metal"), metal_name(metal));
    if (has_date) {
        auto show = [](const mmDateN& date_n) {
            return date_n.has_value()
                ? wxString(mmGetDateForDisplay(date_n.isoDateN()))
                : wxString("");
        };
        add(is_custom ? wxString(_t("Date range")) : range.getName(),
            show(start_n) + " .. " + show(end_n)
        );
    }
    if (has_purity)
        add(_t("Purity (KT)"), value_name(purity));
    if (has_type)
        add(_t("Jewellery Type"), value_name(type));
    if (has_shop)
        add(_t("Shop"), value_name(shop));
    if (has_kept)
        add(_t("Where It's Kept"), value_name(kept));
    if (has_status)
        add(_t("Status"), status_name(status));
    return text;
}

const wxString GoldFilter::metal_name(int metal)
{
    return (metal >= 0 && metal < Metal::COUNT)
        ? Metal::name(static_cast<Metal::ID>(metal))
        : wxString(_t("Other"));
}

const wxString GoldFilter::status_name(STATUS status)
{
    return (status == STATUS_GONE) ? _t("Gone") : _t("In Stock");
}

const wxString GoldFilter::value_name(const wxString& value)
{
    return value.empty() ? wxString(_t("(None)")) : value;
}

// -- helpers

// The position of a value. If it is not there any more, it is added.
static int value_index(std::vector<wxString>& value_a, const wxString& value, bool is_on)
{
    for (size_t i = 0; i < value_a.size(); ++i) {
        if (value_a[i].CmpNoCase(value) == 0)
            return static_cast<int>(i);
    }
    if (!is_on)
        return 0;
    value_a.push_back(value);
    return static_cast<int>(value_a.size()) - 1;
}

// Sorted, each only once, and the blank one is the last.
static void sort_values(std::vector<wxString>& value_a)
{
    std::sort(value_a.begin(), value_a.end(), [](const wxString& x, const wxString& y) {
        if (x.empty() != y.empty())
            return y.empty();
        return x.CmpNoCase(y) < 0;
    });
    value_a.erase(std::unique(value_a.begin(), value_a.end(),
        [](const wxString& x, const wxString& y) { return x.CmpNoCase(y) == 0; }
    ), value_a.end());
}

static std::vector<wxString> value_names(const std::vector<wxString>& value_a)
{
    std::vector<wxString> name_a;
    for (const wxString& value : value_a)
        name_a.push_back(GoldFilter::value_name(value));
    return name_a;
}

static void set_date(wxDatePickerCtrl* w_date, mmDateN date_n)
{
    w_date->SetValue(date_n.dateTimeN());
}

// -- GoldFilterDialog

GoldFilterDialog::GoldFilterDialog(
    wxWindow* parent_win,
    const GoldFilter& filter,
    const std::vector<mmDateRange2::Range>& range_a
) :
    wxDialog(parent_win, wxID_ANY, _t("Filter Jewellery"),
        wxDefaultPosition, wxDefaultSize, wxCAPTION | wxSYSTEM_MENU | wxCLOSE_BOX
    ),
    m_filter(filter)
{
    // a range without dates is the same as no filter
    for (const mmDateRange2::Range& range : range_a) {
        GoldFilter range_filter;
        range_filter.set_range(range);
        if (range_filter.has_date)
            m_range_a.push_back(range);
    }
    loadValues();
    createControls();
    enableControls();

    GetSizer()->Fit(this);
    SetInitialSize();
    GetSizer()->SetSizeHints(this);
    SetIcon(mmPath::getProgramIcon());
    Centre();
    mmThemeAutoColour(this);
}

void GoldFilterDialog::loadValues()
{
    std::vector<std::pair<double, wxString>> purity_a;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        // it is on another page
        if (piece.is_given())
            continue;
        m_type_a.push_back(piece.m_category);
        m_shop_a.push_back(piece.m_shop);
        m_kept_a.push_back(piece.m_kept_at);
        // what has no purity is the last
        purity_a.push_back({
            piece.purity() > 0 ? piece.purity_order() : -1.0e9, piece.purity_name()
        });
    }
    sort_values(m_type_a);
    sort_values(m_shop_a);
    sort_values(m_kept_a);

    std::sort(purity_a.begin(), purity_a.end(), [](const auto& x, const auto& y) {
        return x.first > y.first;
    });
    for (const auto& purity : purity_a) {
        if (m_purity_a.empty() || m_purity_a.back() != purity.second)
            m_purity_a.push_back(purity.second);
    }
}

GoldFilterDialog::Line GoldFilterDialog::addLine(
    wxWindow* win, wxSizer* sizer, const wxString& label,
    const std::vector<wxString>& name_a, int selection, bool is_on
) {
    Line line;
    line.w_check = new wxCheckBox(win, wxID_ANY, label);
    line.w_check->SetValue(is_on);
    line.w_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { enableControls(); });
    sizer->Add(line.w_check, g_flagsH);

    line.w_choice = new wxChoice(win, wxID_ANY,
        wxDefaultPosition, win->FromDIP(wxSize(260, -1))
    );
    for (const wxString& name : name_a)
        line.w_choice->Append(name);
    if (selection >= 0 && selection < static_cast<int>(name_a.size()))
        line.w_choice->SetSelection(selection);
    else if (name_a.empty())
        // there is nothing to choose
        line.w_check->Disable();
    sizer->Add(line.w_choice, g_flagsExpand);
    return line;
}

void GoldFilterDialog::createControls()
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);

    wxStaticBox* box = new wxStaticBox(this, wxID_ANY, _t("Specify"));
    wxStaticBoxSizer* box_sizer = new wxStaticBoxSizer(box, wxVERTICAL);
    main_sizer->Add(box_sizer, wxSizerFlags(g_flagsV).Expand());
    wxPanel* panel = new wxPanel(box, wxID_STATIC);
    box_sizer->Add(panel, wxSizerFlags(g_flagsV).Expand());
    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1, 1);
    panel->SetSizer(grid);

    // Metal::COUNT is the last
    std::vector<wxString> metal_a;
    for (int i = 0; i <= Metal::COUNT; ++i)
        metal_a.push_back(GoldFilter::metal_name(i));
    m_metal = addLine(panel, grid, _t("Metal"), metal_a, m_filter.metal, m_filter.has_metal);
    mmToolTip(m_metal.w_choice, _t("Other: no purity was entered."));

    // Date range. The last choice is for typed dates.
    int range_i = 0;
    if (m_filter.has_date && !m_filter.is_custom) {
        const auto it = std::find_if(m_range_a.begin(), m_range_a.end(),
            [this](const mmDateRange2::Range& range) {
                return range.getName() == m_filter.range.getName();
            }
        );
        range_i = static_cast<int>(it - m_range_a.begin());
        if (it == m_range_a.end())
            m_range_a.push_back(m_filter.range);
    }
    else if (m_filter.has_date)
        range_i = static_cast<int>(m_range_a.size());
    std::vector<wxString> range_name_a;
    for (const mmDateRange2::Range& range : m_range_a)
        range_name_a.push_back(range.getName());
    range_name_a.push_back(_t("Date range"));
    m_date = addLine(panel, grid, _t("Date Range"), range_name_a, range_i, m_filter.has_date);
    mmToolTip(m_date.w_check, _t("The day it was bought, or received as a gift"));
    m_date.w_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { showRangeDates(); });

    grid->AddSpacer(0);
    wxBoxSizer* date_sizer = new wxBoxSizer(wxHORIZONTAL);
    w_start_date = new wxDatePickerCtrl(panel, wxID_ANY,
        wxDefaultDateTime, wxDefaultPosition, wxDefaultSize,
        wxDP_DROPDOWN | wxDP_ALLOWNONE
    );
    w_end_date = new wxDatePickerCtrl(panel, wxID_ANY,
        wxDefaultDateTime, wxDefaultPosition, wxDefaultSize,
        wxDP_DROPDOWN | wxDP_ALLOWNONE
    );
    date_sizer->Add(w_start_date, g_flagsH);
    date_sizer->Add(w_end_date, g_flagsH);
    grid->Add(date_sizer);
    if (m_filter.has_date) {
        set_date(w_start_date, m_filter.start_n);
        set_date(w_end_date, m_filter.end_n);
    }
    else
        showRangeDates();
    w_start_date->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent&) { onDatePicked(true); });
    w_end_date->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent&) { onDatePicked(false); });

    const int purity_i = value_index(m_purity_a, m_filter.purity, m_filter.has_purity);
    m_purity = addLine(panel, grid, _t("Purity (KT)"),
        value_names(m_purity_a), purity_i, m_filter.has_purity
    );
    const int type_i = value_index(m_type_a, m_filter.type, m_filter.has_type);
    m_type = addLine(panel, grid, _t("Jewellery Type"),
        value_names(m_type_a), type_i, m_filter.has_type
    );
    const int shop_i = value_index(m_shop_a, m_filter.shop, m_filter.has_shop);
    m_shop = addLine(panel, grid, _t("Shop"),
        value_names(m_shop_a), shop_i, m_filter.has_shop
    );
    const int kept_i = value_index(m_kept_a, m_filter.kept, m_filter.has_kept);
    m_kept = addLine(panel, grid, _t("Where It's Kept"),
        value_names(m_kept_a), kept_i, m_filter.has_kept
    );
    m_status = addLine(panel, grid, _t("Status"), {
        GoldFilter::status_name(GoldFilter::STATUS_IN_STOCK),
        GoldFilter::status_name(GoldFilter::STATUS_GONE)
    }, static_cast<int>(m_filter.status), m_filter.has_status);
    mmToolTip(m_status.w_choice,
        _t("Gone: it was sold, exchanged or returned.")
    );

    main_sizer->Add(new wxStaticLine(this, wxID_ANY), 0, wxEXPAND | wxALL, 1);
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    main_sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    wxButton* ok_btn = new wxButton(this, wxID_OK, _t("&OK "));
    ok_btn->SetDefault();
    ok_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onOk(); });
    btn_sizer->Add(ok_btn, g_flagsV);
    wxButton* reset_btn = new wxButton(this, wxID_ANY, _t("&Reset "));
    mmToolTip(reset_btn, _t("Switch all filters off"));
    reset_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onReset(); });
    btn_sizer->Add(reset_btn, g_flagsV);
    btn_sizer->Add(new wxButton(this, wxID_CANCEL, _t("&Cancel ")), g_flagsV);
}

void GoldFilterDialog::enableControls()
{
    for (const Line& line : { m_metal, m_date, m_purity, m_type, m_shop, m_kept, m_status })
        line.w_choice->Enable(line.w_check->GetValue());
    w_start_date->Enable(m_date.w_check->GetValue());
    w_end_date->Enable(m_date.w_check->GetValue());
}

void GoldFilterDialog::showRangeDates()
{
    const int i = m_date.w_choice->GetSelection();
    if (i < 0 || i >= static_cast<int>(m_range_a.size()))
        return;
    GoldFilter range_filter;
    range_filter.set_range(m_range_a[i]);
    set_date(w_start_date, range_filter.start_n);
    set_date(w_end_date, range_filter.end_n);
}

void GoldFilterDialog::onDatePicked(bool is_start)
{
    const wxDateTime start = w_start_date->GetValue();
    const wxDateTime end   = w_end_date->GetValue();
    if (start.IsValid() && end.IsValid() && start.IsLaterThan(end)) {
        if (is_start)
            w_end_date->SetValue(start);
        else
            w_start_date->SetValue(end);
    }
    // these are not the dates of a named range any more
    m_date.w_choice->SetSelection(static_cast<int>(m_range_a.size()));
}

void GoldFilterDialog::onReset()
{
    for (const Line& line : { m_metal, m_date, m_purity, m_type, m_shop, m_kept, m_status })
        line.w_check->SetValue(false);
    enableControls();
}

void GoldFilterDialog::onOk()
{
    // a value is kept also if its filter is off
    auto read = [](const Line& line, const std::vector<wxString>& value_a, wxString& value) {
        const int i = line.w_choice->GetSelection();
        if (i < 0 || i >= static_cast<int>(value_a.size()))
            return false;
        value = value_a[i];
        return line.w_check->GetValue();
    };
    m_filter.has_purity = read(m_purity, m_purity_a, m_filter.purity);
    m_filter.has_type   = read(m_type, m_type_a, m_filter.type);
    m_filter.has_shop   = read(m_shop, m_shop_a, m_filter.shop);
    m_filter.has_kept   = read(m_kept, m_kept_a, m_filter.kept);

    m_filter.has_metal = m_metal.w_check->GetValue();
    m_filter.metal     = std::max(m_metal.w_choice->GetSelection(), 0);

    m_filter.has_status = m_status.w_check->GetValue();
    m_filter.status     = (m_status.w_choice->GetSelection() == GoldFilter::STATUS_GONE)
        ? GoldFilter::STATUS_GONE : GoldFilter::STATUS_IN_STOCK;

    const int range_i = m_date.w_choice->GetSelection();
    if (!m_date.w_check->GetValue())
        m_filter.has_date = false;
    else if (range_i >= 0 && range_i < static_cast<int>(m_range_a.size()))
        m_filter.set_range(m_range_a[range_i]);
    else
        m_filter.set_dates(mmDateN(w_start_date->GetValue()), mmDateN(w_end_date->GetValue()));

    EndModal(wxID_OK);
}
