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

#include "GoldPanel.h"

#include <algorithm>


#include "base/_constants.h"
#include "util/_util.h"
#include "app/mmFrame.h"
#include "model/Gold.h"
#include "model/GoldPlan.h"

static const double s_cent = 0.005;

static wxString money(double value)
{
    return CurrencyModel::instance().toCurrency(value);
}

static wxString grams(double value)
{
    return wxString::Format("%.4f g", value);
}

static wxString show_date(const mmDate& date)
{
    return mmGetDateForDisplay(date.isoDate());
}

// dates are sorted by this number, e.g., 20261231
static double date_number(const mmDate& date)
{
    wxString digits = date.isoDate();
    digits.Replace("-", "");
    double number = 0.0;
    digits.ToCDouble(&number);
    return number;
}

const wxString GoldPanel::page_name(int64 page)
{
    if (page == PAGE_PLANS)     return _t("Gold Savings Plans");
    if (page == PAGE_DIGITAL)   return _t("Digital Gold");
    if (page == PAGE_JEWELLERY) return _t("Jewellery");
    if (page > 0)               return AccountModel::instance().get_id_name(page);
    return _t("Jewellery & Gold");
}

GoldPanel::GoldPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id, int64 page) :
    w_frame(frame)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxPanel::Create(parent_win, win_id,
        wxDefaultPosition, wxDefaultSize, wxNO_BORDER | wxTAB_TRAVERSAL
    );

    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);
    w_title = new wxStaticText(this, wxID_STATIC, "");
    w_title->SetFont(GetFont().Larger().Bold());
    main_sizer->Add(w_title, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 10);
    w_summary = new wxStaticText(this, wxID_STATIC, "");
    main_sizer->Add(w_summary, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 10);
    w_btn_sizer = new wxWrapSizer(wxHORIZONTAL);
    main_sizer->Add(w_btn_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 10);
    w_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxLC_REPORT | wxLC_SINGLE_SEL
    );
    main_sizer->Add(w_list, 1, wxEXPAND | wxALL, 10);
    w_hint = new wxStaticText(this, wxID_STATIC, "");
    main_sizer->Add(w_hint, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    w_list->Bind(wxEVT_LIST_ITEM_SELECTED,   [this](wxListEvent&) { updateButtons(); });
    w_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { updateButtons(); });
    w_list->Bind(wxEVT_LIST_ITEM_ACTIVATED,  [this](wxListEvent&) { onActivated(); });
    w_list->Bind(wxEVT_LIST_COL_CLICK, [this](wxListEvent& event) {
        const int col = event.GetColumn();
        if (col < 0 || col >= static_cast<int>(m_col_a.size()))
            return;
        m_sort_desc = (col == m_sort_col) ? !m_sort_desc : m_col_a[col].is_number;
        m_sort_col = col;
        sortList();
        fillList();
    });

    showPage(page);
}

void GoldPanel::showPage(int64 page)
{
    m_page = page;
    m_sort_col = -1;
    m_sort_desc = false;
    m_select_id = -1;
    addButtons();
    refreshList();
    mmThemeAutoColour(this);
}

void GoldPanel::addButton(const wxString& label, GoldAction action, const wxString& tip)
{
    wxButton* btn = new wxButton(this, wxID_ANY, label);
    if (!tip.empty())
        mmToolTip(btn, tip);
    btn->Bind(wxEVT_BUTTON, [this, action](wxCommandEvent&) { run(action); });
    w_btn_sizer->Add(btn, 0, wxRIGHT | wxBOTTOM, 5);
    m_btn_a.push_back({ btn, action });
}

void GoldPanel::addButtons()
{
    w_btn_sizer->Clear(true);
    m_btn_a.clear();

    if (m_page == PAGE_ALL) {
        addButton(_tu("New Gold &Plan…"), GoldAction::PLAN_NEW,
            _t("A jeweller's monthly plan, kept like a recurring deposit")
        );
        addButton(_tu("New &Digital Gold…"), GoldAction::DIGITAL_NEW);
        addButton(_tu("Add &Jewellery…"), GoldAction::PIECE_NEW);
    }
    else if (m_page == PAGE_PLANS) {
        addButton(_tu("&New Plan…"), GoldAction::PLAN_NEW);
        addButton(_tu("&Pay Instalment…"), GoldAction::PLAN_PAY);
        addButton(_tu("Add &Bonus…"), GoldAction::PLAN_BONUS,
            _t("Add what the jeweller gives on top of your instalments")
        );
        addButton(_tu("Buy &Jewellery…"), GoldAction::PLAN_BUY,
            _t("Pay for jewellery or a coin with this plan")
        );
        addButton(_tu("&Edit Plan…"), GoldAction::PLAN_EDIT);
    }
    else if (m_page == PAGE_JEWELLERY) {
        addButton(_tu("&Add Jewellery…"), GoldAction::PIECE_NEW);
        addButton(_tu("&Edit…"), GoldAction::PIECE_EDIT);
        addButton(_tu("&Sell or Give Away…"), GoldAction::PIECE_OUT);
        addButton(_t("Mark as &Owned"), GoldAction::PIECE_OWNED,
            _t("Undo a sale or a gift")
        );
        addButton(_tu("&Delete…"), GoldAction::PIECE_DELETE);
    }
    else {
        if (m_page == PAGE_DIGITAL)
            addButton(_tu("&New Digital Gold…"), GoldAction::DIGITAL_NEW);
        addButton(_tu("&Buy…"), GoldAction::DIGITAL_BUY);
        addButton(_tu("&Sell…"), GoldAction::DIGITAL_SELL);
        addButton(_tu("&Make Coin or Jewellery…"), GoldAction::DIGITAL_MINT);
        if (m_page > 0)
            addButton(_tu("&Delete Entry…"), GoldAction::DIGITAL_DELETE);
    }
    addButton(_tu("Gold &Rate…"), GoldAction::RATE,
        _t("Today's 24K rate. Jewellery and digital gold are valued with it.")
    );
}

void GoldPanel::refreshList()
{
    w_list->ClearAll();
    m_col_a.clear();
    m_row_a.clear();
    w_title->SetLabelText(page_name(m_page));

    if (m_page == PAGE_ALL)            loadAll();
    else if (m_page == PAGE_PLANS)     loadPlans();
    else if (m_page == PAGE_DIGITAL)   loadDigital();
    else if (m_page == PAGE_JEWELLERY) loadJewellery();
    else                               loadEntries();

    const double rate = GoldRate::today();
    if (rate > 0)
        w_hint->SetLabelText(wxString::Format(_t("24K gold rate: %s per gram"), money(rate)));
    else
        w_hint->SetLabelText(
            _t("No gold rate yet. Until you add one, gold is shown at what you paid for it.")
        );

    for (size_t i = 0; i < m_col_a.size(); ++i) {
        w_list->InsertColumn(static_cast<long>(i), m_col_a[i].name,
            m_col_a[i].is_number ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT,
            FromDIP(m_col_a[i].width)
        );
    }
    sortList();
    fillList();
    Layout();
}

// The three parts, with their totals.
void GoldPanel::loadAll()
{
    m_col_a = {
        { _t("Part"), 200, false }, { _t("Items"), 80, true },
        { _t("Put In"), 140, true }, { _t("Value Today"), 140, true },
        { _t("Gain"), 140, true },
    };
    double total_in = 0.0, total_value = 0.0;
    auto add = [&](int64 id, int count, double put_in, double value) {
        m_row_a.push_back({ id, false, {
            { page_name(id) },
            { wxString::Format("%d", count), static_cast<double>(count) },
            { money(put_in), put_in }, { money(value), value },
            { money(value - put_in), value - put_in }
        } });
        total_in    += put_in;
        total_value += value;
    };

    int count = 0;
    double put_in = 0.0, value = 0.0;
    for (const GoldPlan& plan : GoldPlan::find_all()) {
        if (plan.account_n()->is_closed())
            continue;
        const GoldPlan::State s = plan.state();
        ++count;
        // the bonus is a gain; used money is not in the plan any more
        put_in += std::min(s.balance, s.paid_in);
        value  += s.balance;
    }
    add(PAGE_PLANS, count, put_in, value);

    count = 0; put_in = 0.0; value = 0.0;
    for (const DigitalGold& gold : DigitalGold::find_all()) {
        if (gold.account_n()->is_closed())
            continue;
        ++count;
        put_in += gold.cost();
        value  += gold.value();
    }
    add(PAGE_DIGITAL, count, put_in, value);

    count = 0; put_in = 0.0; value = 0.0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        if (GoldPiece::find(asset_d.m_id).is_out())
            continue;
        ++count;
        put_in += GoldPiece::paid(asset_d);
        value  += AssetModel::instance().get_data_value(asset_d).second;
    }
    add(PAGE_JEWELLERY, count, put_in, value);

    w_summary->SetLabelText(wxString::Format(
        _t("Value today: %s     Put in: %s"), money(total_value), money(total_in)
    ));
}

void GoldPanel::loadPlans()
{
    m_col_a = {
        { _t("Plan"), 170, false }, { _t("Jeweller"), 130, false },
        { _t("Monthly"), 90, true }, { _t("Paid"), 70, true },
        { _t("Next Due"), 90, false }, { _t("Last Instalment"), 105, false },
        { _t("Paid In"), 100, true }, { _t("Bonus Added"), 100, true },
        { _t("Balance"), 100, true }, { _t("Status"), 130, false },
    };
    const mmDate today = mmDate::today();
    double total = 0.0;
    for (const GoldPlan& plan : GoldPlan::find_all()) {
        const AccountData account_d = *plan.account_n();
        const GoldPlan::State s = plan.state();
        const bool is_closed = account_d.is_closed();
        auto cash = [&account_d](double value) -> Cell {
            return { AccountModel::instance().value_number_currency(account_d, value), value };
        };

        wxString status;
        if (is_closed)
            status = _t("Closed");
        else if (!s.complete)
            status = (s.next_due < today) ? _t("Instalment Overdue") : _t("Running");
        else if (s.bonus_in + s_cent < plan.m_bonus)
            status = _t("Bonus to Be Added");
        else
            status = _t("Ready to Use");
        if (!is_closed)
            total += s.balance;

        const bool has_due = !s.complete && !is_closed;
        const mmDate last_date = plan.due_date(plan.m_months - 1);
        m_row_a.push_back({ account_d.m_id, is_closed, {
            { account_d.m_name }, { account_d.m_held_at }, cash(plan.m_monthly),
            { wxString::Format("%d / %d", s.paid, plan.m_months), static_cast<double>(s.paid) },
            { has_due ? show_date(s.next_due) : wxString(""), has_due ? date_number(s.next_due) : 0.0 },
            { show_date(last_date), date_number(last_date) },
            cash(s.paid_in), cash(s.bonus_in), cash(s.balance), { status }
        } });
    }
    w_summary->SetLabelText(wxString::Format(_t("Total balance: %s"), money(total)));
}

void GoldPanel::loadDigital()
{
    m_col_a = {
        { _t("Account"), 190, false }, { _t("Bought From"), 140, false },
        { _t("Grams"), 100, true }, { _t("Average per Gram"), 120, true },
        { _t("Cost"), 110, true }, { _t("Value Today"), 110, true },
        { _t("Gain"), 110, true },
    };
    double total_grams = 0.0, total_cost = 0.0, total_value = 0.0;
    for (const DigitalGold& gold : DigitalGold::find_all()) {
        const AccountData account_d = *gold.account_n();
        const double held = gold.grams(), cost = gold.cost(), value = gold.value();
        const double average = (held > 0) ? cost / held : 0.0;
        m_row_a.push_back({ account_d.m_id, account_d.is_closed(), {
            { account_d.m_name }, { account_d.m_held_at }, { grams(held), held },
            { money(average), average }, { money(cost), cost }, { money(value), value },
            { money(value - cost), value - cost }
        } });
        if (account_d.is_closed())
            continue;
        total_grams += held;
        total_cost  += cost;
        total_value += value;
    }
    w_summary->SetLabelText(wxString::Format(
        _t("Value today: %s     Cost: %s     Gold: %s"),
        money(total_value), money(total_cost), grams(total_grams)
    ));
}

void GoldPanel::loadEntries()
{
    m_col_a = {
        { _t("Date"), 100, false }, { _t("Entry"), 180, false },
        { _t("Grams"), 100, true }, { _t("Rate per Gram"), 110, true },
        { _t("Amount"), 110, true }, { _t("Account"), 160, false },
        { _t("Notes"), 220, false },
    };
    DigitalGold gold;
    gold.m_account_id = m_page;
    if (!gold.account_n()) {
        w_summary->SetLabelText("");
        return;
    }
    for (const DigitalGold::Entry& entry : gold.entries()) {
        const TrxData& trx_d = entry.trx_d;
        const wxString kind =
            entry.kind == DigitalGold::KIND_BUY  ? _t("Bought") :
            entry.kind == DigitalGold::KIND_HELD ? _t("Already Held") :
            entry.kind == DigitalGold::KIND_SELL ? _t("Sold") :
                                                   _t("Made: ") + trx_d.m_number;
        const bool is_inside = (trx_d.m_account_id == m_page);
        m_row_a.push_back({ trx_d.m_id, false, {
            { show_date(trx_d.m_date()), date_number(trx_d.m_date()) }, { kind }, { grams(entry.grams), entry.grams },
            { money(entry.price), entry.price }, { money(trx_d.m_amount), trx_d.m_amount },
            { is_inside ? wxString("") : AccountModel::instance().get_id_name(trx_d.m_account_id) },
            { trx_d.m_notes }
        } });
    }
    // the latest first
    std::reverse(m_row_a.begin(), m_row_a.end());

    const double cost = gold.cost(), value = gold.value();
    w_summary->SetLabelText(wxString::Format(
        _t("Value today: %s     Cost: %s     Gain: %s     Gold: %s"),
        money(value), money(cost), money(value - cost), grams(gold.grams())
    ));
}

void GoldPanel::loadJewellery()
{
    m_col_a = {
        { _t("Item"), 190, false }, { _t("Date"), 90, false },
        { _t("Purity"), 65, true }, { _t("Gold Weight"), 100, true },
        { _t("Cost"), 110, true }, { _t("Value Today"), 110, true },
        { _t("Gain"), 110, true }, { _t("Status"), 150, false },
        { _t("Notes"), 200, false },
    };
    double total_cost = 0.0, total_value = 0.0, total_grams = 0.0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        const double cost = GoldPiece::paid(asset_d);
        const double value = piece.is_out()
            ? GoldPiece::sold_for(asset_d)
            : AssetModel::instance().get_data_value(asset_d).second;
        // a gift that was received has no cost, so it has no gain
        const bool has_gain = cost > 0 && !piece.m_given;
        const double gain = has_gain ? value - cost : 0.0;

        wxString status = _t("Owned");
        if (piece.is_out())
            status = (piece.m_given ? _t("Given") : _t("Sold")) + " " +
                show_date(mmDate(piece.m_out_date));
        m_row_a.push_back({ asset_d.m_id, piece.is_out(), {
            { asset_d.m_name }, { show_date(asset_d.m_start_date), date_number(asset_d.m_start_date) },
            { GoldPiece::karat_name(piece.m_karat), piece.m_karat },
            { piece.m_weight > 0 ? grams(piece.m_weight) : wxString(""), piece.m_weight },
            { money(cost), cost }, { money(value), value },
            { has_gain ? money(gain) : wxString(""), gain }, { status }, { asset_d.m_notes }
        } });
        if (piece.is_out())
            continue;
        total_cost  += cost;
        total_value += value;
        total_grams += piece.m_weight;
    }
    w_summary->SetLabelText(wxString::Format(
        _t("Value today: %s     Cost: %s     Gold weight: %s"),
        money(total_value), money(total_cost), grams(total_grams)
    ));
}

void GoldPanel::sortList()
{
    if (m_sort_col < 0 || m_sort_col >= static_cast<int>(m_col_a.size()))
        return;
    const size_t col = m_sort_col;
    std::stable_sort(m_row_a.begin(), m_row_a.end(), [&](const Row& x, const Row& y) {
        // what is not owned any more stays below
        if (x.is_dim != y.is_dim)
            return y.is_dim;
        const Row& a = m_sort_desc ? y : x;
        const Row& b = m_sort_desc ? x : y;
        if (a.cell_a[col].number != b.cell_a[col].number)
            return a.cell_a[col].number < b.cell_a[col].number;
        return a.cell_a[col].text.CmpNoCase(b.cell_a[col].text) < 0;
    });
}

void GoldPanel::fillList()
{
    const int64 select_id = m_select_id;
    w_list->DeleteAllItems();
    for (size_t i = 0; i < m_row_a.size(); ++i) {
        const Row& row = m_row_a[i];
        const long item = static_cast<long>(i);
        w_list->InsertItem(item, row.cell_a[0].text);
        for (size_t j = 1; j < row.cell_a.size(); ++j) {
            // notes may have many lines
            wxString text = row.cell_a[j].text;
            text.Replace("\n", " ");
            w_list->SetItem(item, static_cast<int>(j), text);
        }
        if (row.is_dim)
            w_list->SetItemTextColour(item, wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        w_list->SetItemData(item, item);
        if (select_id > 0 && row.id == select_id)
            w_list->SetItemState(item, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }
    // with only one, there is nothing to choose
    if (m_row_a.size() == 1)
        w_list->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    updateButtons();
}

const GoldPanel::Row* GoldPanel::selected() const
{
    const long i = w_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return (i >= 0 && i < static_cast<long>(m_row_a.size())) ? &m_row_a[i] : nullptr;
}

void GoldPanel::updateButtons()
{
    const Row* row_n = selected();
    if (row_n)
        m_select_id = row_n->id;
    const bool is_owned = row_n && !row_n->is_dim;

    for (const Button& button : m_btn_a) {
        bool enable = true;
        switch (button.action) {
        case GoldAction::PLAN_EDIT:
        case GoldAction::PLAN_PAY:
        case GoldAction::PLAN_BONUS:
        case GoldAction::PLAN_BUY:
        case GoldAction::PIECE_OUT:
            enable = is_owned;
            break;
        case GoldAction::PIECE_OWNED:
            enable = row_n && row_n->is_dim;
            break;
        case GoldAction::PIECE_EDIT:
        case GoldAction::PIECE_DELETE:
        case GoldAction::DIGITAL_DELETE:
            enable = (row_n != nullptr);
            break;
        default:
            break;
        }
        button.btn->Enable(enable);
    }
}

void GoldPanel::run(GoldAction action)
{
    const Row* row_n = selected();
    int64 id = row_n ? row_n->id : int64(-1);
    if (m_page > 0 && action != GoldAction::DIGITAL_DELETE)
        id = m_page;
    if (m_page == PAGE_ALL)
        id = -1;
    w_frame->runGoldAction(action, id);
}

// Double-click: open the part or the account, or edit the item.
void GoldPanel::onActivated()
{
    const Row* row_n = selected();
    if (!row_n)
        return;
    if (m_page == PAGE_ALL || m_page == PAGE_DIGITAL)
        w_frame->openGoldPage(row_n->id);
    else if (m_page == PAGE_PLANS) {
        wxCommandEvent event(wxEVT_COMMAND_MENU_SELECTED, MENU_GOTOACCOUNT);
        event.SetInt(mmNavigatorItem::TYPE_ID_CHECKING);
        event.SetString(row_n->id.ToString());
        wxPostEvent(w_frame, event);
    }
    else if (m_page == PAGE_JEWELLERY)
        run(GoldAction::PIECE_EDIT);
}

// for printing
wxString GoldPanel::buildPage() const
{
    auto escape = [](wxString text) {
        text.Replace("&", "&amp;");
        text.Replace("<", "&lt;");
        text.Replace(">", "&gt;");
        text.Replace("\n", "<br>");
        return text;
    };
    wxString html = "<!DOCTYPE html>\n<html><head><meta charset='utf-8'><title>";
    html << escape(page_name(m_page)) << "</title></head><body><h3>"
         << escape(page_name(m_page)) << "</h3><p>" << escape(w_summary->GetLabelText())
         << "</p><table border='1' cellpadding='4' cellspacing='0'><tr>";
    for (const Column& col : m_col_a)
        html << "<th>" << escape(col.name) << "</th>";
    html << "</tr>\n";
    for (const Row& row : m_row_a) {
        html << "<tr>";
        for (size_t j = 0; j < row.cell_a.size(); ++j) {
            html << (m_col_a[j].is_number ? "<td align='right'>" : "<td>")
                 << escape(row.cell_a[j].text) << "</td>";
        }
        html << "</tr>\n";
    }
    html << "</table></body></html>";
    return html;
}
