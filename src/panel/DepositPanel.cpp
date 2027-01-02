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

#include "DepositPanel.h"

#include <algorithm>
#include <cmath>

#include "base/_constants.h"
#include "util/_util.h"
#include "util/mmNavigatorList.h"
#include "app/mmFrame.h"
#include "dialog/DepositDialog.h"
#include "model/CurrencyHistoryModel.h"
#include "model/CurrencyModel.h"
#include "model/DepositAccount.h"

const wxString DepositPanel::page_name()
{
    return _t("Deposits & Provident Funds");
}

std::vector<wxString> DepositPanel::column_names()
{
    return {
        _t("Account"), _t("Type"), _t("Bank"), _t("Status"),
        _t("Put In"), _t("Interest Added"), _t("Balance"),
        _t("Estimated Value Today"), _t("Maturity Date"), _t("Estimated Maturity Amount"),
        _t("Months Left"), _t("Put In This Year"), _t("Estimated Interest This Year")
    };
}

DepositPanel::DepositPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id) :
    w_frame(frame)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxPanel::Create(parent_win, win_id,
        wxDefaultPosition, wxDefaultSize, wxNO_BORDER | wxTAB_TRAVERSAL
    );

    this->windowsFreezeThaw();
    createControls();
    refreshList();
    this->windowsFreezeThaw();
    GetSizer()->Fit(this);
    GetSizer()->SetSizeHints(this);
    mmThemeAutoColour(this);
}

void DepositPanel::createControls()
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    this->SetSizer(main_sizer);

    const int gap = FromDIP(10);
    const wxSizerFlags flags = wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, gap);
    w_title = new wxStaticText(this, wxID_STATIC, page_name());
    w_title->SetFont(this->GetFont().Larger().Bold());
    main_sizer->Add(w_title, flags);

    w_total = new wxStaticText(this, wxID_STATIC, "");
    main_sizer->Add(w_total, flags);

    w_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxLC_REPORT | wxLC_SINGLE_SEL
    );
    const std::vector<wxString> name_a = column_names();
    for (size_t i = 0; i < name_a.size(); ++i) {
        const bool is_text = (i <= 3);
        w_list->InsertColumn(static_cast<long>(i), name_a[i],
            is_text ? wxLIST_FORMAT_LEFT : wxLIST_FORMAT_RIGHT,
            FromDIP(i == 0 ? 180 : is_text ? 110 : 130)
        );
    }
    main_sizer->Add(w_list, 1, wxGROW | wxALL, gap);

    w_tip = new wxStaticText(this, wxID_STATIC,
        _t("Only what is recorded counts in your totals. The values worked out from the rate are estimates. Double-click a line to open it.")
    );
    main_sizer->Add(w_tip, flags);

    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    w_new_btn = new wxButton(this, wxID_ANY, _tu("&New…"));
    w_open_btn = new wxButton(this, wxID_ANY, _t("&Open "));
    w_action_btn = new wxButton(this, wxID_ANY, _tu("&Actions…"));
    mmToolTip(w_new_btn, _t("Add a deposit or an account of the provident fund or pension"));
    mmToolTip(w_open_btn, _t("Open the entries of the selected account"));
    mmToolTip(w_action_btn, _t("Add interest, close, renew, and other things for the selected account"));
    btn_sizer->Add(w_new_btn, 0, wxRIGHT, 5);
    btn_sizer->Add(w_open_btn, 0, wxRIGHT, 5);
    btn_sizer->Add(w_action_btn, 0, wxRIGHT, 5);
    main_sizer->Add(btn_sizer, 0, wxALL, gap);

    w_new_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showNewMenu(); });
    w_open_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { openSelected(); });
    w_action_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showActionMenu(); });
    w_list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) { openSelected(); });
    w_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { updateButtons(); });
    w_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { updateButtons(); });
}

void DepositPanel::refreshList()
{
    const int64 old_id = selectedId();
    m_row_a.clear();
    double total = 0.0;

    for (const DepositAccount& d : DepositAccount::find_all()) {
        const AccountData account_d = *d.account_n();
        const DepositAccount::State s = d.state();
        auto cash = [&account_d](double value) {
            return AccountModel::instance().value_number_currency(account_d, value);
        };
        if (account_d.is_open()) {
            total += s.balance * CurrencyHistoryModel::instance().get_id_date_rate(
                account_d.m_currency_id
            );
        }

        Row row;
        row.id = d.m_account_id;
        row.cell_a.push_back(account_d.m_name);
        row.cell_a.push_back(DepositAccount::kind_name(d.m_kind));
        row.cell_a.push_back(account_d.m_held_at);
        row.cell_a.push_back(DepositAccount::status_name(s.status));
        row.cell_a.push_back(cash(s.put_in));
        row.cell_a.push_back(cash(s.growth));
        row.cell_a.push_back(cash(s.balance));
        // estimates from the terms: they are not counted
        row.cell_a.push_back(s.has_estimate ? cash(s.estimate) : wxString(""));
        row.cell_a.push_back(s.has_maturity
            ? mmGetDateForDisplay(s.maturity.isoDate()) : wxString(""));
        row.cell_a.push_back(DepositAccount::has_term(d.m_kind) && s.has_maturity
            ? cash(s.maturity_amount) : wxString(""));
        row.cell_a.push_back(s.has_maturity && s.status != DepositAccount::CLOSED
            ? wxString::Format("%d", s.months_left) : wxString(""));
        row.cell_a.push_back(d.m_kind == DepositAccount::PPF ? cash(s.year_put_in) : wxString(""));
        row.cell_a.push_back(s.has_year_interest ? cash(s.year_interest) : wxString(""));
        m_row_a.push_back(row);
    }

    w_list->Freeze();
    w_list->DeleteAllItems();
    long selected = -1;
    for (size_t i = 0; i < m_row_a.size(); ++i) {
        const long item = w_list->InsertItem(static_cast<long>(i), m_row_a[i].cell_a[0]);
        for (size_t col = 1; col < m_row_a[i].cell_a.size(); ++col)
            w_list->SetItem(item, static_cast<int>(col), m_row_a[i].cell_a[col]);
        if (m_row_a[i].id == old_id)
            selected = item;
    }
    if (selected >= 0)
        w_list->SetItemState(selected, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    w_list->Thaw();

    w_total->SetLabelText(wxString::Format(_t("Balance of Open Accounts: %s"),
        CurrencyModel::instance().toCurrency(total)
    ));
    updateButtons();
    this->Layout();
}

int64 DepositPanel::selectedId() const
{
    if (!w_list)
        return -1;
    const long item = w_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return (item >= 0 && item < static_cast<long>(m_row_a.size())) ? m_row_a[item].id : int64(-1);
}

void DepositPanel::updateButtons()
{
    const bool is_selected = selectedId() > 0;
    w_open_btn->Enable(is_selected);
    w_action_btn->Enable(is_selected);
}

void DepositPanel::showNewMenu()
{
    const std::vector<std::pair<DepositAction, wxString>> item_a = {
        { DepositAction::NEW_FD,  _tu("New &Fixed Deposit…") },
        { DepositAction::NEW_RD,  _tu("New &Recurring Deposit…") },
        { DepositAction::NEW_EPF, _tu("New &EPF Account…") },
        { DepositAction::NEW_PPF, _tu("New &PPF Account…") },
        { DepositAction::NEW_NPS, _tu("New &NPS Account…") }
    };
    wxMenu menu;
    for (size_t i = 0; i < item_a.size(); ++i)
        menu.Append(static_cast<int>(i) + 1, item_a[i].second);
    const int i = w_new_btn->GetPopupMenuSelectionFromUser(
        menu, wxPoint(0, w_new_btn->GetSize().GetHeight())
    );
    if (i >= 1 && i <= static_cast<int>(item_a.size()))
        w_frame->runDepositAction(item_a[i - 1].first, -1);
}

void DepositPanel::showActionMenu()
{
    const int64 id = selectedId();
    if (id <= 0)
        return;
    const auto item_a = deposit_actions(id);
    if (item_a.empty())
        return;
    wxMenu menu;
    for (size_t i = 0; i < item_a.size(); ++i)
        menu.Append(static_cast<int>(i) + 1, item_a[i].second);
    const int i = w_action_btn->GetPopupMenuSelectionFromUser(
        menu, wxPoint(0, w_action_btn->GetSize().GetHeight())
    );
    if (i >= 1 && i <= static_cast<int>(item_a.size()))
        w_frame->runDepositAction(item_a[i - 1].first, id);
}

void DepositPanel::openSelected()
{
    const int64 id = selectedId();
    if (id <= 0)
        return;
    wxCommandEvent event(wxEVT_COMMAND_MENU_SELECTED, MENU_GOTOACCOUNT);
    event.SetInt(mmNavigatorItem::TYPE_ID_CHECKING);
    event.SetString(id.ToString());
    wxPostEvent(w_frame, event);
}

// for printing
wxString DepositPanel::buildPage() const
{
    wxString html = "<html><body><h2>" + page_name() + "</h2><table border='1' cellspacing='0' cellpadding='3'><tr>";
    for (const wxString& name : column_names())
        html += "<th>" + name + "</th>";
    html += "</tr>";
    for (const Row& row : m_row_a) {
        html += "<tr>";
        for (wxString cell : row.cell_a) {
            cell.Replace("&", "&amp;");
            cell.Replace("<", "&lt;");
            html += "<td>" + cell + "</td>";
        }
        html += "</tr>";
    }
    html += "</table><p>" + w_total->GetLabelText() + "</p></body></html>";
    return html;
}
