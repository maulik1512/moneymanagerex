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

#include "GoldDialog.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <wx/display.h>
#include <wx/scrolwin.h>
#include <wx/statbmp.h>

#include "base/_constants.h"
#include "base/mmUserColor.h"
#include "util/_simple.h"
#include "util/_util.h"
#include "util/mmAttachment.h"
#include "util/mmDatePicker.h"
#include "util/mmImage.h"
#include "util/mmNavigatorList.h"
#include "util/mmPath.h"
#include "util/mmTextCtrl.h"
#include "AttachmentDialog.h"
#include "model/AssetModel.h"
#include "model/AttachmentModel.h"
#include "model/CategoryModel.h"
#include "model/CurrencyHistoryModel.h"
#include "model/Gold.h"
#include "model/GoldPlan.h"
#include "model/InfoModel.h"
#include "model/PayeeModel.h"
#include "model/SchedModel.h"
#include "model/SettingModel.h"
#include "model/StockHistoryModel.h"
#include "model/StockModel.h"
#include "model/TrxLinkModel.h"
#include "model/TrxModel.h"
#include "model/TrxShareModel.h"

static const wxString s_savepoint = "GOLD";
static const double s_cent = 0.005;
static const double s_gram = 0.00005;
static const int s_gram_precision = 4;
// a round off of this much is not usual
static const double s_large_round_off = 100.0;

// -- helpers

static void begin_save()
{
    AccountModel::instance().db_savepoint(s_savepoint);
}

// Keep everything that was saved since begin_save(), or nothing.
static bool end_save(bool ok)
{
    AccountModel& model = AccountModel::instance();
    if (!ok) {
        model.db_rollback(s_savepoint);
        // the caches may contain records that do not exist any more
        AccountModel::instance().reset_cache();
        AssetModel::instance().reset_cache();
        AttachmentModel::instance().reset_cache();
        CategoryModel::instance().reset_cache();
        InfoModel::instance().reset_cache();
        PayeeModel::instance().reset_cache();
        SchedModel::instance().reset_cache();
        StockHistoryModel::instance().reset_cache();
        StockModel::instance().reset_cache();
        TrxLinkModel::instance().reset_cache();
        TrxModel::instance().reset_cache();
        TrxShareModel::instance().reset_cache();
    }
    model.db_release_savepoint(s_savepoint);
    return ok;
}

static void warn(wxWindow* win, const wxString& message)
{
    mmErrorDialogs::MessageWarning(win, message, _t("Jewellery & Gold"));
}

static bool confirm(wxWindow* win, const wxString& message)
{
    return wxMessageBox(message + "\n\n" + _t("Do you want to continue?"),
        _t("Jewellery & Gold"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, win
    ) == wxYES;
}

static void save_failed(wxWindow* win)
{
    mmErrorDialogs::MessageError(win,
        _t("It could not be saved. Nothing was changed."),
        _t("Jewellery & Gold")
    );
}

// A titled box, with a column of labels and a column of fields.
struct Box
{
    wxStaticBox*      frame = nullptr;
    wxStaticBoxSizer* sizer = nullptr;
    wxPanel*          panel = nullptr;  // the parent of the fields
    wxFlexGridSizer*  grid  = nullptr;
};

static Box add_box(wxDialog* dlg, wxSizer* sizer, const wxString& title)
{
    Box box;
    box.frame = new wxStaticBox(dlg, wxID_ANY, title);
    box.sizer = new wxStaticBoxSizer(box.frame, wxVERTICAL);
    sizer->Add(box.sizer, wxSizerFlags(g_flagsV).Expand());
    box.panel = new wxPanel(box.frame, wxID_STATIC);
    box.sizer->Add(box.panel, wxSizerFlags(g_flagsV).Expand());
    box.grid = new wxFlexGridSizer(0, 2, 0, 0);
    box.grid->AddGrowableCol(1, 1);
    box.panel->SetSizer(box.grid);
    return box;
}

// The labels of fields that must be filled are bold.
static wxStaticText* add_label(
    wxWindow* win, wxSizer* sizer, const wxString& text, bool is_needed = false
) {
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, text);
    if (is_needed)
        label->SetFont(win->GetFont().Bold());
    sizer->Add(label, g_flagsH);
    return label;
}

// A field that cannot be changed.
static void add_fixed(
    wxWindow* win, wxSizer* sizer, const wxString& text, const wxString& value
) {
    add_label(win, sizer, text);
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, "");
    label->SetFont(win->GetFont().Bold());
    label->SetLabelText(value);
    sizer->Add(label, g_flagsH);
}

// An amount is blank until something was entered.
static mmTextCtrl* add_amount(wxWindow* win, wxSizer* sizer, const CurrencyData* currency_n, double value)
{
    mmTextCtrl* text = new mmTextCtrl(win, wxID_ANY, "",
        wxDefaultPosition, win->FromDIP(wxSize(180, -1)), wxALIGN_RIGHT | wxTE_PROCESS_ENTER, currency_n
    );
    if (value != 0.0)
        text->SetValue(value, currency_n);
    sizer->Add(text, g_flagsExpand);
    return text;
}

static mmTextCtrl* add_number(wxWindow* win, wxSizer* sizer, double value, int precision)
{
    mmTextCtrl* text = new mmTextCtrl(win, wxID_ANY, "",
        wxDefaultPosition, win->FromDIP(wxSize(180, -1)), wxALIGN_RIGHT | wxTE_PROCESS_ENTER
    );
    text->SetAltPrecision(precision);
    if (value != 0.0)
        text->SetValue(value, precision);
    sizer->Add(text, g_flagsExpand);
    return text;
}

static mmTextCtrl* add_grams(wxWindow* win, wxSizer* sizer, double value)
{
    return add_number(win, sizer, value, s_gram_precision);
}

static wxTextCtrl* add_text(wxWindow* win, wxSizer* sizer, const wxString& value)
{
    wxTextCtrl* text = new wxTextCtrl(win, wxID_ANY, value);
    sizer->Add(text, g_flagsExpand);
    return text;
}

// The notes are below the other fields of a box, over its whole width. A button
// may be on the right of their label.
static wxTextCtrl* add_notes(const Box& box, const wxString& value = "", wxButton* btn = nullptr)
{
    add_label(box.panel, box.grid, _t("Notes"));
    if (btn)
        box.grid->Add(btn, wxSizerFlags(g_flagsV).Align(wxALIGN_RIGHT));
    else
        box.grid->AddSpacer(0);
    wxTextCtrl* text = new wxTextCtrl(box.frame, wxID_ANY, value,
        wxDefaultPosition, box.frame->FromDIP(wxSize(220, 90)), wxTE_MULTILINE
    );
    box.sizer->Add(text, 1, wxGROW | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    return text;
}

static mmDatePicker* add_date(wxWindow* win, wxSizer* sizer, const wxString& label)
{
    add_label(win, sizer, label);
    mmDatePicker* picker = new mmDatePicker(win, wxID_ANY);
    sizer->Add(picker->mmGetLayout(false));
    return picker;
}

static wxString clean(const wxTextCtrl* text)
{
    return text->GetValue().Trim().Trim(false);
}

// A field that may be left blank, which means 0.
static bool check_optional(mmTextCtrl* text, double& value, bool positive = true)
{
    value = 0.0;
    return clean(text).empty() || text->checkValue(value, positive);
}

// Can this account pay for gold? It is an open money account of the currency.
static bool can_be_from(const AccountData& account_d, int64 currency_id)
{
    const auto type_id = AccountModel::type_id(account_d);
    return account_d.is_open() &&
        !GoldPlan::is_plan(account_d.m_id) &&
        account_d.m_currency_id == currency_id &&
        type_id != mmNavigatorItem::TYPE_ID_INVESTMENT &&
        type_id != mmNavigatorItem::TYPE_ID_ASSET &&
        type_id != mmNavigatorItem::TYPE_ID_SHARES;
}

static wxChoice* add_from(
    wxWindow* win, wxSizer* sizer, wxArrayInt64& id_a,
    int64 selected_id, int64 plan_id, int64 currency_id, const wxString& none = ""
) {
    wxChoice* choice = new wxChoice(win, wxID_ANY);
    id_a.clear();
    if (!none.empty()) {
        id_a.push_back(-1);
        choice->Append(none);
        choice->SetSelection(0);
    }
    for (const AccountData& account_d : AccountModel::instance().find_data_a(
        TableClause::ORDERBY(AccountCol::NAME_ACCOUNTNAME)
    )) {
        if (account_d.m_id == plan_id || !can_be_from(account_d, currency_id))
            continue;
        id_a.push_back(account_d.m_id);
        choice->Append(account_d.m_name);
        if (account_d.m_id == selected_id)
            choice->SetSelection(static_cast<int>(choice->GetCount()) - 1);
    }
    sizer->Add(choice, g_flagsExpand);
    return choice;
}

static int64 chosen_id(const wxChoice* choice, const wxArrayInt64& id_a)
{
    const int i = choice ? choice->GetSelection() : wxNOT_FOUND;
    return (i >= 0 && i < static_cast<int>(id_a.size())) ? id_a[i] : int64(-1);
}

// A new entry must not be before the account was opened or in a locked period.
static bool is_date_allowed(wxWindow* win, const AccountData& account_d, const mmDate& date)
{
    if (date < account_d.m_open_date) {
        warn(win, wxString::Format(
            _t("The date is before the account \"%s\" was opened."), account_d.m_name
        ));
        return false;
    }
    if (account_d.is_locked_for(date)) {
        warn(win, wxString::Format(
            _t("The account \"%s\" is locked for this date."), account_d.m_name
        ));
        return false;
    }
    return true;
}

// Ask the user, if the account goes below its limit.
static bool is_limit_kept(int64 account_id, double amount)
{
    SchedData limit_d = SchedData();
    limit_d.m_type       = TrxType(TrxType::e_withdrawal);
    limit_d.m_account_id = account_id;
    limit_d.m_amount     = amount;
    return SchedModel::instance().is_data_allowed(limit_d);
}

// Check the date and the limits of an account that pays.
static bool can_pay(wxWindow* win, int64 account_id, const mmDate& date, double amount)
{
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(account_id);
    if (!account_n)
        return false;
    const AccountData account_d = *account_n;
    return is_date_allowed(win, account_d, date) && is_limit_kept(account_id, amount);
}

// The balance of an account must not go below zero on any day because of a
// change: some entries are taken out, and amounts are added on their dates.
static bool is_balance_kept(
    int64 account_id, const std::vector<int64>& old_id_a,
    const std::vector<std::pair<mmDate, double>>& new_flow_a
) {
    // date -> change before and after
    std::map<wxString, std::pair<double, double>> flow_m;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(account_id)) {
        const double flow = trx_d.account_flow(account_id);
        std::pair<double, double>& day = flow_m[trx_d.m_date().isoDate()];
        day.first += flow;
        if (std::find(old_id_a.begin(), old_id_a.end(), trx_d.m_id) == old_id_a.end())
            day.second += flow;
    }
    for (const auto& flow : new_flow_a)
        flow_m[flow.first.isoDate()].second += flow.second;

    double before = AccountModel::instance().get_idN_data_n(account_id)->m_open_balance;
    double after = before;
    for (const auto& day : flow_m) {
        before += day.second.first;
        after  += day.second.second;
        if (after < -s_cent && after < before - s_cent)
            return false;
    }
    return true;
}

static TrxData new_trx(
    mmChoiceId type_id, const mmDate& date, int64 account_id, double amount, const wxString& notes
) {
    TrxData trx_d = TrxData();
    trx_d.m_datetime    = mmDateTime(date);
    trx_d.m_type        = TrxType(type_id);
    trx_d.m_account_id  = account_id;
    trx_d.m_amount      = amount;
    trx_d.m_to_amount   = amount;
    trx_d.m_notes       = notes;
    trx_d.m_color       = 0;
    trx_d.m_followup_id = 0;
    return trx_d;
}

// Move money between an account and a piece of jewellery (an asset).
// It is the user's money in another form, not an income or expense.
static bool save_asset_trx(TrxData& trx_d, int64 asset_id)
{
    trx_d.m_to_account_id_n = trx_d.m_account_id;
    if (!TrxModel::instance().save_trx_n(trx_d))
        return false;
    TrxLinkModel::instance().save_asset_record(
        trx_d.m_id, asset_id, TrxLinkModel::AS_TRANSFER
    );
    return TrxLinkModel::instance().get_trx_data_n(trx_d.m_id) != nullptr;
}

// Delete a transaction as in the list of an account: it can be restored for
// some days, unless the user has chosen otherwise.
static bool delete_trx(int64 trx_id)
{
    if (SettingModel::instance().getInt("DELETED_TRANS_RETAIN_DAYS", 30) == 0)
        return TrxModel::instance().purge_id(trx_id);
    const TrxData* trx_n = TrxModel::instance().get_idN_data_n(trx_id);
    if (!trx_n)
        return false;
    TrxData trx_d = *trx_n;
    trx_d.m_deleted_utc_n = mmDateTime::now().fromLocalToUtc();
    return TrxModel::instance().save_trx_n(trx_d) != nullptr;
}

static void add_buttons(wxDialog* dlg, wxSizer* sizer)
{
    sizer->Add(new wxStaticLine(dlg, wxID_ANY), 0, wxEXPAND | wxALL, 1);
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    btn_sizer->Add(new wxButton(dlg, wxID_OK, _t("&OK ")), g_flagsV);
    btn_sizer->Add(new wxButton(dlg, wxID_CANCEL, _t("&Cancel ")), g_flagsV);
}

static void finish_dialog(wxDialog* dlg)
{
    dlg->GetSizer()->Fit(dlg);
    dlg->SetInitialSize();
    dlg->GetSizer()->SetSizeHints(dlg);
    dlg->SetIcon(mmPath::getProgramIcon());
    dlg->Centre();
    mmThemeAutoColour(dlg);
}

// The boxes of a dialog are side by side, above its buttons.
static wxSizer* add_box_row(wxDialog* dlg)
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    dlg->SetSizer(main_sizer);
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    main_sizer->Add(row_sizer, g_flagsV);
    return row_sizer;
}

// -- GoldPlanEditDialog

// Add a plan or change its terms.
class GoldPlanEditDialog : public wxDialog
{
private:
    GoldPlan m_plan;
    bool m_is_new;
    bool m_bonus_typed = false;

    wxTextCtrl*   w_name_text     = nullptr;
    wxTextCtrl*   w_jeweller_text = nullptr;
    mmTextCtrl*   w_monthly_text  = nullptr;
    wxSpinCtrl*   w_months_spin   = nullptr;
    mmTextCtrl*   w_bonus_text    = nullptr;
    mmDatePicker* w_start_picker  = nullptr;

public:
    GoldPlanEditDialog(wxWindow* parent_win, const GoldPlan* plan_n);
    int64 account_id() const { return m_plan.m_account_id; }

private:
    void createControls();
    void onOk(wxCommandEvent& event);
};

GoldPlanEditDialog::GoldPlanEditDialog(wxWindow* parent_win, const GoldPlan* plan_n) :
    m_plan(plan_n ? *plan_n : GoldPlan()),
    m_is_new(!plan_n)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_is_new ? _t("New Gold Savings Plan") : _t("Edit Gold Savings Plan")
    );
    createControls();
    finish_dialog(this);
}

void GoldPlanEditDialog::createControls()
{
    const AccountData* account_n = m_is_new ? nullptr : m_plan.account_n();
    const CurrencyData* currency_n = account_n
        ? AccountModel::instance().get_data_currency_p(*account_n)
        : CurrencyModel::instance().get_base_data_n();
    if (m_is_new)
        m_plan.m_months = 9;

    wxSizer* row_sizer = add_box_row(this);
    const Box plan_box = add_box(this, row_sizer, _t("Plan Details"));
    wxWindow* panel = plan_box.panel;
    wxFlexGridSizer* grid = plan_box.grid;

    add_label(panel, grid, _t("Jeweller"), true);
    w_jeweller_text = add_text(panel, grid, account_n ? account_n->m_held_at : wxString(""));
    mmToolTip(w_jeweller_text, _t("The jeweller who runs the plan"));

    add_label(panel, grid, _t("Plan Name"));
    w_name_text = add_text(panel, grid, account_n ? account_n->m_name : wxString(""));
    mmToolTip(w_name_text, _t("The plan is kept as an account with this name"));

    add_label(panel, grid, _t("Monthly Instalment"), true);
    w_monthly_text = add_amount(panel, grid, currency_n, m_plan.m_monthly);

    add_label(panel, grid, _t("Months You Pay"));
    w_months_spin = new wxSpinCtrl(panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
        wxSP_ARROW_KEYS, 1, GoldPlan::MAX_MONTHS, m_plan.m_months
    );
    grid->Add(w_months_spin, g_flagsExpand);

    add_label(panel, grid, _t("Jeweller's Bonus (Optional)"));
    w_bonus_text = add_amount(panel, grid, currency_n, m_plan.m_bonus);
    mmToolTip(w_bonus_text,
        _t("What the jeweller adds at the end, often one more instalment. It counts only after you add it.")
    );

    add_label(panel, grid, _t("First Instalment Date"));
    w_start_picker = new mmDatePicker(panel, wxID_ANY);
    grid->Add(w_start_picker->mmGetLayout(false));
    if (account_n) {
        mmDate start = account_n->m_open_date;
        w_start_picker->setValue(start.dateTime());
    }

    add_buttons(this, GetSizer());

    // Most plans add one instalment: suggest it until the user types a bonus.
    m_bonus_typed = !m_is_new;
    w_bonus_text->Bind(wxEVT_CHAR, [this](wxKeyEvent& event) {
        m_bonus_typed = true;
        event.Skip();
    });
    w_monthly_text->Bind(wxEVT_TEXT, [this, currency_n](wxCommandEvent& event) {
        double monthly = 0.0;
        if (!m_bonus_typed && w_monthly_text->GetDouble(monthly))
            w_bonus_text->SetValue(monthly, currency_n);
        event.Skip();
    });
    Bind(wxEVT_BUTTON, &GoldPlanEditDialog::onOk, this, wxID_OK);
    w_jeweller_text->SetFocus();
}

void GoldPlanEditDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const wxString jeweller = w_jeweller_text->GetValue().Trim().Trim(false);
    if (jeweller.empty())
        return mmErrorDialogs::InvalidName(w_jeweller_text);

    wxString name = w_name_text->GetValue().Trim().Trim(false);
    if (name.empty())
        name = jeweller + " " + _t("Gold Plan");
    const AccountData* same_n = AccountModel::instance().get_name_data_n(name);
    if (same_n && same_n->m_id != m_plan.m_account_id)
        return mmErrorDialogs::InvalidName(w_name_text, true);

    GoldPlan plan = m_plan;
    if (!w_monthly_text->checkValue(plan.m_monthly) ||
        !check_optional(w_bonus_text, plan.m_bonus)
    )
        return;
    if (plan.m_monthly < s_cent)
        return warn(this, _t("Enter the monthly instalment."));
    plan.m_months = w_months_spin->GetValue();

    const mmDate start = mmDate(w_start_picker->GetValue());
    if (!m_is_new) {
        for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(plan.m_account_id)) {
            if (trx_d.is_valid() && trx_d.m_date() < start)
                return warn(this, _t("This plan has entries before the first instalment date."));
        }
    }

    // what an earlier version saved as already paid stays in the account
    AccountData account_d = m_is_new ? AccountData() : *m_plan.account_n();
    if (m_is_new) {
        account_d.m_type_ = mmNavigatorList::instance().FindEntry(
            mmNavigatorItem::TYPE_ID_TERM
        )->dbaccid;
        account_d.m_currency_id = CurrencyModel::instance().get_base_data_n()->m_id;
    }
    account_d.m_name         = name;
    account_d.m_held_at      = jeweller;
    account_d.m_open_date    = start;

    begin_save();
    bool ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    plan.m_account_id = account_d.m_id;
    ok = ok && plan.save();
    ok = ok && plan.update_schedule();
    if (!end_save(ok))
        return save_failed(this);

    m_plan = plan;
    EndModal(wxID_OK);
}

// -- GoldPlanEntryDialog

// Pay an instalment, or add the jeweller's bonus.
class GoldPlanEntryDialog : public wxDialog
{
private:
    const GoldPlan m_plan;
    const GoldPlan::State m_state;
    const bool m_is_bonus;
    wxArrayInt64 m_from_id_a;

    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_amount_text = nullptr;
    wxChoice*     w_from_choice = nullptr;
    wxTextCtrl*   w_notes_text  = nullptr;

public:
    GoldPlanEntryDialog(wxWindow* parent_win, const GoldPlan& plan, bool is_bonus);

private:
    void onOk(wxCommandEvent& event);
    bool save(const mmDate& date, double amount, int64 from_id);
};

GoldPlanEntryDialog::GoldPlanEntryDialog(
    wxWindow* parent_win, const GoldPlan& plan, bool is_bonus
) :
    m_plan(plan),
    m_state(plan.state()),
    m_is_bonus(is_bonus)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_is_bonus ? _t("Add Jeweller's Bonus") : _t("Pay Instalment")
    );

    const AccountData account_d = *m_plan.account_n();
    const CurrencyData* currency_n = AccountModel::instance().get_data_currency_p(account_d);
    const Box box = add_box(this, add_box_row(this),
        m_is_bonus ? _t("Bonus Details") : _t("Instalment Details")
    );
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Plan Name"), account_d.m_name);
    w_date_picker = add_date(panel, grid, _t("Date"));
    add_label(panel, grid, _t("Amount"), true);
    w_amount_text = add_amount(panel, grid, currency_n, m_is_bonus
        ? std::max(m_plan.m_bonus - m_state.bonus_in, 0.0)
        : m_plan.m_monthly
    );
    if (!m_is_bonus) {
        // suggest the account of the last instalment
        const int64 last_id = m_plan.last_account();
        add_label(panel, grid, _t("Pay From"), true);
        w_from_choice = add_from(panel, grid, m_from_id_a,
            last_id > 0 ? last_id : m_plan.m_from_account_id,
            m_plan.m_account_id, account_d.m_currency_id
        );
    }
    w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &GoldPlanEntryDialog::onOk, this, wxID_OK);
    finish_dialog(this);
}

void GoldPlanEntryDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const AccountData account_d = *m_plan.account_n();
    const mmDate date = mmDate(w_date_picker->GetValue());
    double amount = 0.0;
    if (!w_amount_text->checkValue(amount))
        return;
    if (amount < s_cent)
        return warn(this, _t("Enter the amount."));
    if (!is_date_allowed(this, account_d, date))
        return;

    const wxString late = _t("The gain or loss of this plan was added already. This amount is added to the final value.");
    const int64 from_id = chosen_id(w_from_choice, m_from_id_a);
    if (!m_is_bonus) {
        if (from_id <= 0)
            return warn(this, _t("Choose the account you pay from."));
        if (m_state.has_gain && !confirm(this, late))
            return;
        if (!can_pay(this, from_id, date, amount))
            return;
        const double left = m_plan.m_monthly * m_plan.m_months - m_state.paid_in;
        if (amount > left + s_cent && !confirm(this,
            _t("This is more than what is left to pay in the plan.")
        ))
            return;
    }
    else {
        if (m_state.has_gain && !confirm(this, late))
            return;
        if (!m_state.complete && !confirm(this,
            _t("Not all instalments of this plan are paid. The bonus is usually added at the end.")
        ))
            return;
        if (m_plan.m_bonus >= s_cent && m_state.bonus_in + amount > m_plan.m_bonus + s_cent &&
            !confirm(this, _t("This is more than the bonus of the plan."))
        )
            return;
    }

    if (!save(date, amount, from_id))
        return save_failed(this);
    EndModal(wxID_OK);
}

bool GoldPlanEntryDialog::save(const mmDate& date, double amount, int64 from_id)
{
    const AccountData account_d = *m_plan.account_n();
    const wxString notes = clean(w_notes_text);

    begin_save();
    if (m_is_bonus) {
        TrxData trx_d = new_trx(
            TrxType::e_deposit, date, m_plan.m_account_id, amount, notes
        );
        trx_d.m_payee_id_n = GoldPlan::payee(
            account_d.m_held_at.empty() ? account_d.m_name : account_d.m_held_at
        );
        trx_d.m_category_id_n = GoldPlan::bonus_category();
        return end_save(
            trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
            TrxModel::instance().save_trx_n(trx_d)
        );
    }

    TrxData trx_d = new_trx(TrxType::e_transfer, date, from_id, amount, notes);
    trx_d.m_to_account_id_n = m_plan.m_account_id;
    trx_d.m_category_id_n   = GoldPlan::instalment_category();
    bool ok = trx_d.m_category_id_n > 0 && TrxModel::instance().save_trx_n(trx_d);
    // the paid instalment must not be asked for again
    ok = ok && m_plan.update_schedule();
    return end_save(ok);
}

// -- DigitalGoldDialog

// Add a digital gold account.
class DigitalGoldDialog : public wxDialog
{
private:
    wxTextCtrl*   w_name_text     = nullptr;
    wxTextCtrl*   w_provider_text = nullptr;
    mmDatePicker* w_date_picker   = nullptr;
    mmTextCtrl*   w_grams_text    = nullptr;
    mmTextCtrl*   w_cost_text     = nullptr;

public:
    explicit DigitalGoldDialog(wxWindow* parent_win);

private:
    void onOk(wxCommandEvent& event);
};

DigitalGoldDialog::DigitalGoldDialog(wxWindow* parent_win)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("New Digital Gold"));
    const Box box = add_box(this, add_box_row(this), _t("Digital Gold Details"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_label(panel, grid, _t("Bought From"), true);
    w_provider_text = add_text(panel, grid, "");
    mmToolTip(w_provider_text, _t("The app or company that keeps the gold for you"));
    add_label(panel, grid, _t("Account Name"));
    w_name_text = add_text(panel, grid, "");
    w_date_picker = add_date(panel, grid, _t("Start Date"));
    mmToolTip(w_date_picker, _t("The date of your first purchase, or an earlier date"));
    add_label(panel, grid, _t("Grams You Already Have"));
    w_grams_text = add_grams(panel, grid, 0.0);
    add_label(panel, grid, _t("Paid for Them"));
    w_cost_text = add_amount(panel, grid, CurrencyModel::instance().get_base_data_n(), 0.0);
    mmToolTip(w_cost_text, _t("The total paid, with GST. It is not taken from any account."));

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DigitalGoldDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_provider_text->SetFocus();
}

void DigitalGoldDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const wxString provider = clean(w_provider_text);
    if (provider.empty())
        return mmErrorDialogs::InvalidName(w_provider_text);
    wxString name = clean(w_name_text);
    if (name.empty())
        name = provider + " " + _t("Digital Gold");
    if (AccountModel::instance().get_name_data_n(name))
        return mmErrorDialogs::InvalidName(w_name_text, true);

    double grams = 0.0;
    double cost = 0.0;
    if (!check_optional(w_grams_text, grams) || !check_optional(w_cost_text, cost))
        return;
    const bool has_grams = (grams >= s_gram);
    if (has_grams != (cost >= s_cent))
        return warn(this, _t("Enter both the grams you have and what you paid for them, or neither."));
    const mmDate date = mmDate(w_date_picker->GetValue());

    AccountData account_d = AccountData();
    account_d.m_type_        = mmNavigatorList::instance().getInvestmentAccountStr();
    account_d.m_currency_id  = CurrencyModel::instance().get_base_data_n()->m_id;
    account_d.m_name         = name;
    account_d.m_held_at      = provider;
    account_d.m_open_date    = date;
    // the money for the first grams comes from outside
    account_d.m_open_balance = has_grams ? cost : 0.0;

    begin_save();
    bool ok = AccountModel::instance().add_data_n(account_d) != nullptr;
    ok = ok && DigitalGold::mark(account_d.m_id);

    StockData stock_d = StockData();
    stock_d.m_account_id_n  = account_d.m_id;
    stock_d.m_name          = _t("Digital Gold");
    stock_d.m_symbol        = GoldRate::SYMBOL;
    stock_d.m_purchase_date = date;
    stock_d.m_current_price = GoldRate::today();
    ok = ok && StockModel::instance().add_data_n(stock_d);

    if (ok && has_grams) {
        DigitalGold gold;
        gold.m_account_id = account_d.m_id;
        TrxData trx_d = new_trx(TrxType::e_withdrawal, date, account_d.m_id, cost, "");
        trx_d.m_payee_id_n    = GoldPlan::payee(provider);
        trx_d.m_category_id_n = GoldPlan::digital_category();
        ok = trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
            gold.add_entry(trx_d, grams);
    }
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// -- helpers for digital gold

// The open digital gold accounts, with the one that was selected.
static wxChoice* add_digital(
    wxWindow* win, wxSizer* sizer, wxArrayInt64& id_a, int64 selected_id
) {
    wxChoice* choice = new wxChoice(win, wxID_ANY);
    for (const DigitalGold& gold : DigitalGold::find_all()) {
        const AccountData account_d = *gold.account_n();
        if (account_d.is_closed())
            continue;
        id_a.push_back(account_d.m_id);
        choice->Append(account_d.m_name);
        if (account_d.m_id == selected_id || choice->GetCount() == 1)
            choice->SetSelection(static_cast<int>(choice->GetCount()) - 1);
    }
    sizer->Add(choice, g_flagsExpand);
    return choice;
}

static bool check_grams(
    wxWindow* win, const DigitalGold& gold, const mmDate& date, double grams
) {
    const double available = gold.available(date);
    if (grams <= available + s_gram)
        return true;
    warn(win, wxString::Format(
        _t("On this date you can take out %.4f grams at most."), available
    ));
    return false;
}

// -- DigitalGoldEntryDialog

// Buy or sell digital gold, or edit such an entry. The gold that the user had
// at first can be edited too; no account has paid for it.
class DigitalGoldEntryDialog : public wxDialog
{
private:
    const bool m_is_sell;
    const int64 m_account_id;
    // the entry that is edited; its transaction has no id if this is a new entry
    const DigitalGold::Entry m_entry;
    wxArrayInt64 m_gold_id_a;
    wxArrayInt64 m_from_id_a;

    wxChoice*     w_gold_choice = nullptr;
    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_amount_text = nullptr;
    mmTextCtrl*   w_grams_text  = nullptr;
    wxChoice*     w_from_choice = nullptr;
    wxTextCtrl*   w_notes_text  = nullptr;

public:
    DigitalGoldEntryDialog(wxWindow* parent_win, int64 account_id, bool is_sell);
    DigitalGoldEntryDialog(
        wxWindow* parent_win, int64 account_id, const DigitalGold::Entry& entry
    );

private:
    bool isEdit() const { return m_entry.trx_d.m_id > 0; }
    bool isHeld() const { return isEdit() && m_entry.kind == DigitalGold::KIND_HELD; }

    void createControls();
    void onOk(wxCommandEvent& event);
    void saveEdit(double amount, double grams, int64 from_id);
};

DigitalGoldEntryDialog::DigitalGoldEntryDialog(
    wxWindow* parent_win, int64 account_id, bool is_sell
) :
    m_is_sell(is_sell),
    m_account_id(account_id),
    m_entry()
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_is_sell ? _t("Sell Digital Gold") : _t("Buy Digital Gold")
    );
    createControls();
}

DigitalGoldEntryDialog::DigitalGoldEntryDialog(
    wxWindow* parent_win, int64 account_id, const DigitalGold::Entry& entry
) :
    m_is_sell(entry.grams < 0),
    m_account_id(account_id),
    m_entry(entry)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Edit Digital Gold Entry"));
    createControls();
}

void DigitalGoldEntryDialog::createControls()
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, add_box_row(this),
        isHeld() ? _t("Gold You Already Had") :
        m_is_sell ? _t("Sale Details") : _t("Purchase Details")
    );
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    if (isEdit())
        add_fixed(panel, grid, _t("Digital Gold"),
            AccountModel::instance().get_id_name(m_account_id)
        );
    else {
        add_label(panel, grid, _t("Digital Gold"));
        w_gold_choice = add_digital(panel, grid, m_gold_id_a, m_account_id);
    }
    w_date_picker = add_date(panel, grid, _t("Date"));
    if (isEdit()) {
        mmDate date = m_entry.trx_d.m_date();
        w_date_picker->setValue(date.dateTime());
    }
    add_label(panel, grid, m_is_sell ? _t("Amount Received") : _t("Amount Paid"), true);
    w_amount_text = add_amount(panel, grid, currency_n, m_entry.trx_d.m_amount);
    mmToolTip(w_amount_text, isHeld()
        ? _t("The total paid, with GST. It is not taken from any account.")
        : m_is_sell
        ? _t("What came to your account")
        : _t("The total, with GST")
    );
    add_label(panel, grid, _t("Grams"), true);
    w_grams_text = add_grams(panel, grid, std::abs(m_entry.grams));
    if (!isHeld()) {
        const int64 from_id = isEdit() ? m_entry.trx_d.m_account_id : int64(-1);
        add_label(panel, grid, m_is_sell ? _t("Received In") : _t("Pay From"));
        w_from_choice = add_from(panel, grid, m_from_id_a, from_id, -1, currency_n->m_id);
        // the account of the entry is a choice, also if it is closed now
        if (from_id > 0 && w_from_choice->GetSelection() == wxNOT_FOUND) {
            m_from_id_a.push_back(from_id);
            w_from_choice->Append(AccountModel::instance().get_id_name(from_id));
            w_from_choice->SetSelection(static_cast<int>(w_from_choice->GetCount()) - 1);
        }
    }
    w_notes_text = add_notes(box, m_entry.trx_d.m_notes);

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DigitalGoldEntryDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_amount_text->SetFocus();
}

void DigitalGoldEntryDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    DigitalGold gold;
    gold.m_account_id = isEdit() ? m_account_id : chosen_id(w_gold_choice, m_gold_id_a);
    if (!gold.account_n())
        return warn(this, _t("Choose the digital gold."));
    const AccountData account_d = *gold.account_n();
    const mmDate date = mmDate(w_date_picker->GetValue());

    double amount = 0.0;
    double grams = 0.0;
    if (!w_amount_text->checkValue(amount) || !w_grams_text->checkValue(grams))
        return;
    if (amount < s_cent)
        return warn(this, _t("Enter the amount."));
    if (grams < s_gram)
        return warn(this, _t("Enter the grams."));
    // what was held at first stays inside the account
    const int64 from_id = isHeld() ? m_account_id : chosen_id(w_from_choice, m_from_id_a);
    if (from_id <= 0)
        return warn(this, _t("Choose the account."));
    if (isEdit())
        return saveEdit(amount, grams, from_id);
    if (!is_date_allowed(this, account_d, date))
        return;
    if (m_is_sell) {
        const AccountData from_d = *AccountModel::instance().get_idN_data_n(from_id);
        if (!is_date_allowed(this, from_d, date) || !check_grams(this, gold, date, grams))
            return;
    }
    else if (!can_pay(this, from_id, date, amount))
        return;

    begin_save();
    TrxData trx_d = new_trx(
        m_is_sell ? TrxType::e_deposit : TrxType::e_withdrawal,
        date, from_id, amount, clean(w_notes_text)
    );
    trx_d.m_payee_id_n = GoldPlan::payee(
        account_d.m_held_at.empty() ? account_d.m_name : account_d.m_held_at
    );
    trx_d.m_category_id_n = GoldPlan::digital_category();
    const bool ok = trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
        gold.add_entry(trx_d, m_is_sell ? -grams : grams);
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// The same transaction is saved again, so its account has the new amount.
void DigitalGoldEntryDialog::saveEdit(double amount, double grams, int64 from_id)
{
    DigitalGold gold;
    gold.m_account_id = m_account_id;
    AccountData account_d = *gold.account_n();
    const TrxData old_d = m_entry.trx_d;
    const mmDate old_date = old_d.m_date();
    const mmDate date = mmDate(w_date_picker->GetValue());
    const bool is_date_new = (date != old_date);

    auto is_unlocked = [this](int64 account_id, const mmDate& a_date) {
        const AccountData* account_n = AccountModel::instance().get_idN_data_n(account_id);
        if (!account_n || !account_n->is_locked_for(a_date))
            return true;
        warn(this, wxString::Format(
            _t("The account \"%s\" is locked for this date."), account_n->m_name
        ));
        return false;
    };
    if (!is_unlocked(m_account_id, old_date) || !is_unlocked(old_d.m_account_id, old_date))
        return;
    if (isHeld()) {
        // the account can begin earlier, see below
        if (!is_unlocked(m_account_id, date))
            return;
    }
    else {
        const AccountData from_d = *AccountModel::instance().get_idN_data_n(from_id);
        if (is_date_new && !is_date_allowed(this, account_d, date))
            return;
        if ((is_date_new || from_id != old_d.m_account_id) &&
            !is_date_allowed(this, from_d, date)
        )
            return;
    }

    // the fields show rounded values: what was not changed is kept as it is
    const double old_grams = std::abs(m_entry.grams);
    if (std::abs(amount - old_d.m_amount) < s_cent)
        amount = old_d.m_amount;
    if (std::abs(grams - old_grams) < s_gram)
        grams = old_grams;
    const double new_grams = m_is_sell ? -grams : grams;

    TrxData trx_d = old_d;
    if (is_date_new)
        trx_d.m_datetime = mmDateTime(date, old_d.m_isoTime());
    trx_d.m_account_id = from_id;
    trx_d.m_amount     = amount;
    trx_d.m_to_amount  = amount;
    trx_d.m_notes      = clean(w_notes_text);

    if (is_date_new || amount != old_d.m_amount || grams != old_grams) {
        switch (gold.check_change(trx_d, new_grams)) {
        case DigitalGold::CHANGE_SHORT:
            return warn(this, _t("With this change, more gold would be sold or used than you had on that day. Check the date and the grams."));
        case DigitalGold::CHANGE_MINT_COST:
            return warn(this, _t("Jewellery was made of this gold later, and this change would change its cost. Delete that item in Jewellery first. You can still change the account and the notes."));
        default:
            break;
        }
    }
    if (!isHeld()) {
        // only what an account loses with this change
        std::map<int64, double> flow_m;
        flow_m[old_d.m_account_id] -= old_d.account_flow(old_d.m_account_id);
        flow_m[from_id] += trx_d.account_flow(from_id);
        for (const auto& flow : flow_m) {
            if (flow.second <= -s_cent && !is_limit_kept(flow.first, -flow.second))
                return;
        }
    }

    begin_save();
    bool ok = gold.update_entry(trx_d, new_grams);
    if (ok && isHeld()) {
        // its money came from outside, on the first day of the account
        account_d.m_open_balance += amount - old_d.m_amount;
        if (account_d.m_open_date == old_date)
            account_d.m_open_date = date;
        for (const DigitalGold::Entry& entry : gold.entries()) {
            if (entry.trx_d.m_date() < account_d.m_open_date)
                account_d.m_open_date = entry.trx_d.m_date();
        }
        ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    }
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// -- helpers for jewellery

static wxString clean(const wxComboBox* combo)
{
    return combo->GetValue().Trim().Trim(false);
}

// A text that can be chosen from a list or typed.
static wxComboBox* add_combo(
    wxWindow* win, wxSizer* sizer, const wxString& value, const wxArrayString& text_a
) {
    wxComboBox* combo = new wxComboBox(win, wxID_ANY, value,
        wxDefaultPosition, win->FromDIP(wxSize(180, -1)), text_a
    );
    sizer->Add(combo, g_flagsExpand);
    return combo;
}

// The first line of the notes in the payments for a gift.
static wxString gift_note(const GoldPiece& piece)
{
    if (!piece.m_to_give)
        return "";
    // the person and the occasion are optional
    wxString note = _t("Gift");
    if (!piece.m_given_to.empty())
        note = _t("Gift for") + " " + piece.m_given_to;
    if (!piece.m_given_occasion.empty())
        note += " (" + piece.m_given_occasion + ")";
    return note;
}

// A panel for rows that are shown or hidden together.
static wxPanel* add_rows(wxWindow* win, wxSizer* sizer)
{
    wxPanel* panel = new wxPanel(win, wxID_STATIC);
    // without a border, so that the fields line up with those above
    sizer->Add(panel, wxSizerFlags().Expand());
    panel->SetSizer(new wxBoxSizer(wxVERTICAL));
    return panel;
}

// A calculated amount, under or beside the fields.
static wxStaticText* add_result(
    wxWindow* win, wxSizer* sizer, const wxString& text, bool is_bold = false
) {
    add_label(win, sizer, text, is_bold);
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, "-",
        wxDefaultPosition, win->FromDIP(wxSize(180, -1)), wxALIGN_RIGHT | wxST_NO_AUTORESIZE
    );
    if (is_bold)
        label->SetFont(win->GetFont().Bold());
    sizer->Add(label, g_flagsH);
    return label;
}

// Each window with a sizer, from the outer to the inner ones.
static void layout_all(wxWindow* win)
{
    if (win->GetSizer())
        win->Layout();
    for (wxWindow* child : win->GetChildren())
        layout_all(child);
}

// After something in a scrolled window was shown, hidden, or became wider.
static void layout_body(wxScrolledWindow* body)
{
    body->FitInside();
    layout_all(body);
}

static void set_result(wxStaticText* label, const wxString& text)
{
    label->SetLabelText(text);
    // a long text makes the dialog wider, it is not cut off
    const int width = label->GetTextExtent(text).x + label->FromDIP(4);
    if (width > label->GetMinSize().x) {
        label->SetMinSize(wxSize(width, -1));
        label->InvalidateBestSize();
        for (wxWindow* win = label->GetParent(); win && !win->IsTopLevel(); win = win->GetParent()) {
            wxScrolledWindow* body = dynamic_cast<wxScrolledWindow*>(win);
            if (body)
                return layout_body(body);
        }
        wxWindow* dlg = wxGetTopLevelParent(label);
        if (dlg && dlg->GetSizer())
            dlg->GetSizer()->SetSizeHints(dlg);
    }
}

static void show_result(wxStaticText* label, bool is_known, double value)
{
    if (label)
        set_result(label, is_known
            ? wxString(CurrencyModel::instance().toCurrency(value)) : wxString("-")
        );
}

// The value of a field while the user is typing; 0 if it is not a number yet.
static double live(const mmTextCtrl* text)
{
    double value = 0.0;
    return (text && text->GetDouble(value)) ? value : 0.0;
}

// -- GoldPlanGainDialog

// The gain or loss of a whole plan: the difference between the final value,
// given by the jeweller, and what was put in. Only the difference is recorded.
class GoldPlanGainDialog : public wxDialog
{
private:
    const GoldPlan m_plan;
    const GoldPlan::State m_state;
    const TrxModel::DataA m_entry_a;

    mmDatePicker* w_date_picker  = nullptr;
    mmTextCtrl*   w_value_text   = nullptr;
    wxStaticText* w_gain_label   = nullptr;
    wxStaticText* w_profit_label = nullptr;
    wxTextCtrl*   w_notes_text   = nullptr;

public:
    GoldPlanGainDialog(wxWindow* parent_win, const GoldPlan& plan);

private:
    // the value of the plan without the gain or loss, with what was used
    double base() const { return m_state.paid_in + m_state.bonus_in; }
    void updateGain();
    void onOk(wxCommandEvent& event);
    void onRemove();
    // the change of the plan; 0 removes the entry
    void save(const mmDate& date, double gain);
};

GoldPlanGainDialog::GoldPlanGainDialog(wxWindow* parent_win, const GoldPlan& plan) :
    m_plan(plan),
    m_state(plan.state()),
    m_entry_a(plan.gain_entries())
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_entry_a.empty() ? _t("Add Gain or Loss") : _t("Edit Gain or Loss")
    );
    const AccountData account_d = *m_plan.account_n();
    const CurrencyData* currency_n = AccountModel::instance().get_data_currency_p(account_d);
    auto add_money = [&account_d](wxWindow* win, wxSizer* sizer, const wxString& text, double value) {
        set_result(add_result(win, sizer, text),
            AccountModel::instance().value_number_currency(account_d, value)
        );
    };
    const Box box = add_box(this, add_box_row(this), _t("Result of the Whole Plan"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Plan Name"), account_d.m_name);
    w_date_picker = add_date(panel, grid, _t("Date"));
    if (!m_entry_a.empty()) {
        mmDate date = m_entry_a.front().m_date();
        w_date_picker->setValue(date.dateTime());
    }
    add_label(panel, grid, _t("Value Given by the Jeweller"), true);
    w_value_text = add_amount(panel, grid, currency_n,
        m_entry_a.empty() ? 0.0 : base() + m_state.gain
    );
    mmToolTip(w_value_text, _t("The final value of the whole plan, with the bonus and with what was already used from the plan"));

    add_money(panel, grid, _t("Paid In"), m_state.paid_in);
    add_money(panel, grid, _t("Bonus Added"), m_state.bonus_in);
    if (m_state.used >= s_cent)
        add_money(panel, grid, _t("Already Used"), m_state.used);
    add_money(panel, grid, m_entry_a.empty()
        ? _t("Plan Balance") : _t("Plan Balance Without This Entry"),
        m_state.balance - m_state.gain
    );
    w_gain_label   = add_result(panel, grid, _t("Gain or Loss"), true);
    w_profit_label = add_result(panel, grid, _t("Profit/Loss with Bonus"), true);
    w_notes_text = add_notes(box, m_entry_a.empty() ? wxString("") : m_entry_a.front().m_notes);

    if (!m_entry_a.empty()) {
        wxButton* remove_btn = new wxButton(box.frame, wxID_ANY, _t("&Remove Gain or Loss"));
        mmToolTip(remove_btn, _t("The plan has again only what was put in"));
        box.sizer->Add(remove_btn, wxSizerFlags(g_flagsV).Center());
        remove_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onRemove(); });
    }
    add_buttons(this, GetSizer());
    w_value_text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        updateGain();
        event.Skip();
    });
    // a formula is worked out when the field is left
    w_value_text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
        CallAfter(&GoldPlanGainDialog::updateGain);
        event.Skip();
    });
    Bind(wxEVT_BUTTON, &GoldPlanGainDialog::onOk, this, wxID_OK);
    updateGain();
    finish_dialog(this);
    w_value_text->SetFocus();
}

void GoldPlanGainDialog::updateGain()
{
    double value = 0.0;
    if (!w_value_text->GetDouble(value)) {
        set_result(w_gain_label, "-");
        set_result(w_profit_label, "-");
        return;
    }
    const double gain = value - base();
    const wxString amount = AccountModel::instance().value_number_currency(
        *m_plan.account_n(), std::abs(gain)
    );
    set_result(w_gain_label, std::abs(gain) < s_cent
        ? wxString(_t("No Difference"))
        : (gain > 0 ? _t("Gain") : _t("Loss")) + " " + amount
    );
    set_result(w_profit_label,
        m_plan.profit_text(m_state.bonus_in + gain, m_state.paid_in)
    );
}


void GoldPlanGainDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    double value = 0.0;
    if (!w_value_text->checkValue(value))
        return;
    if (value + s_cent < m_state.used)
        return warn(this, _t("The final value is less than what was already used from the plan."));
    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date > mmDate::today())
        return warn(this, _t("The date is in the future."));
    const double gain = std::round((value - base()) * 100.0) / 100.0;
    save(date, std::abs(gain) < s_cent ? 0.0 : gain);
}

void GoldPlanGainDialog::onRemove()
{
    if (confirm(this, _t("The gain or loss of this plan will be removed.")))
        save(m_entry_a.front().m_date(), 0.0);
}

void GoldPlanGainDialog::save(const mmDate& date, double gain)
{
    const AccountData account_d = *m_plan.account_n();
    if (gain != 0 && !is_date_allowed(this, account_d, date))
        return;
    for (const TrxData& entry_d : m_entry_a) {
        if (!is_date_allowed(this, account_d, entry_d.m_date()))
            return;
    }
    std::vector<int64> entry_id_a;
    for (const TrxData& entry_d : m_entry_a)
        entry_id_a.push_back(entry_d.m_id);
    if (!is_balance_kept(m_plan.m_account_id, entry_id_a, { { date, gain } }))
        return warn(this, _t("With this change the plan would not have enough money for what was used from it. Check the value and the date."));

    begin_save();
    bool ok = true;
    // there is only one entry
    for (size_t i = (gain != 0) ? 1 : 0; i < m_entry_a.size(); ++i)
        ok = ok && TrxModel::instance().purge_id(m_entry_a[i].m_id);
    if (gain != 0) {
        TrxData trx_d = new_trx(
            gain > 0 ? TrxType::e_deposit : TrxType::e_withdrawal,
            date, m_plan.m_account_id, std::abs(gain), clean(w_notes_text)
        );
        if (!m_entry_a.empty()) {
            // keep the other details of the entry
            const TrxData new_d = trx_d;
            trx_d = m_entry_a.front();
            trx_d.m_datetime  = new_d.m_datetime;
            trx_d.m_type      = new_d.m_type;
            trx_d.m_amount    = new_d.m_amount;
            trx_d.m_to_amount = new_d.m_to_amount;
            trx_d.m_notes     = new_d.m_notes;
        }
        trx_d.m_payee_id_n = GoldPlan::payee(
            account_d.m_held_at.empty() ? account_d.m_name : account_d.m_held_at
        );
        trx_d.m_category_id_n = (gain > 0) ? GoldPlan::gain_category() : GoldPlan::loss_category();
        ok = ok && trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
            TrxModel::instance().save_trx_n(trx_d);
    }
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// -- GoldPaymentDialog

// A payment for a piece of jewellery. It is an entry in an account or in a gold
// plan, or an amount that a shop owes for an exchanged or returned piece. A round
// off is in the list too, but nobody pays it; there is only one for a bill.
// OLD_JEWELLERY was given in exchange, but it is not in the list of the user. An
// earlier version had a field for it; now it can only be kept or removed.
struct GoldPayment
{
    enum KIND { ACCOUNT = 0, PLAN, MELTED, ROUND_OFF, OLD_JEWELLERY, KIND_SIZE };

    KIND   kind      = ACCOUNT;
    int64  source_id = -1;      // account; or asset, for MELTED; 0 for ROUND_OFF
    mmDate date      = mmDate::today();
    double amount    = 0.0;     // in the base currency
    int64  trx_id    = -1;      // the entry, if it was saved already
    bool   is_auto      = false;    // the amount is suggested
    bool   is_date_auto = false;    // the date is the date of the piece
    bool   is_foreign   = false;    // the account has another currency

    // money leaves an account or a plan
    bool has_entry() const { return kind == ACCOUNT || kind == PLAN; }
    bool is_from(KIND a_kind, int64 a_source_id) const {
        return kind == a_kind && source_id == a_source_id;
    }
    bool is_same(const GoldPayment& other) const {
        return other.is_from(kind, source_id) && trx_id == other.trx_id &&
            date == other.date && std::abs(amount - other.amount) < s_cent;
    }
    auto source_name() const -> wxString;
    // how it was paid; it is known from the source, and it is not stored
    auto mode_name() const -> wxString;
};

wxString GoldPayment::source_name() const
{
    if (kind == ROUND_OFF)
        return _t("Round Off");
    if (kind == OLD_JEWELLERY)
        return _t("Old Jewellery Not in My List");
    if (kind != MELTED)
        return AccountModel::instance().get_id_name(source_id);
    const AssetData* asset_n = AssetModel::instance().get_idN_data_n(source_id);
    return (asset_n ? asset_n->m_name : wxString("?")) + " (" +
        GoldPiece::find(source_id).status_name(false) + ")";
}

wxString GoldPayment::mode_name() const
{
    if (kind == PLAN)
        return _t("Gold Plan");
    if (kind == MELTED || kind == OLD_JEWELLERY)
        return _t("Exchange");
    if (kind == ROUND_OFF)
        return _t("Round Off");
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(source_id);
    if (!account_n)
        return "";
    switch (mmNavigatorList::instance().getTypeIdFromDBName(account_n->m_type_, -1)) {
    case mmNavigatorItem::TYPE_ID_CHECKING:
        return _t("Bank");
    case mmNavigatorItem::TYPE_ID_CASH:
        return _t("Cash");
    case mmNavigatorItem::TYPE_ID_CREDIT_CARD:
        return _t("Credit Card");
    default:
        return wxGetTranslation(account_n->m_type_);
    }
}

// Something that can pay, with the most that it can give.
struct GoldSource
{
    int64    id = -1;
    wxString name;
    double   available = 0.0;   // not for an account
};
typedef std::vector<GoldSource> GoldSourceA;

// Add or change one payment. Nothing is saved here.
class GoldPaymentDialog : public wxDialog
{
private:
    GoldPayment m_payment;
    const std::vector<GoldSourceA> m_source_aa;     // by GoldPayment::KIND
    const bool m_is_bill_known;
    const double m_left;            // without this payment
    bool m_is_typed;                // otherwise the amount is suggested
    std::vector<GoldPayment::KIND> m_kind_a;

    wxChoice*     w_kind_choice     = nullptr;
    wxChoice*     w_source_choice   = nullptr;
    mmDatePicker* w_date_picker     = nullptr;
    mmTextCtrl*   w_amount_text     = nullptr;
    wxStaticText* w_available_label = nullptr;
    wxStaticText* w_left_label      = nullptr;

public:
    GoldPaymentDialog(
        wxWindow* parent_win, const GoldPayment& payment, bool is_new,
        const std::vector<GoldSourceA>& source_aa, bool is_bill_known, double left
    );
    auto payment() const -> const GoldPayment& { return m_payment; }

private:
    auto kind() const -> GoldPayment::KIND;
    auto source_n() const -> const GoldSource*;
    void updateKind();
    void updateAmount();
    void updateLeft();
    void onOk(wxCommandEvent& event);
};

GoldPaymentDialog::GoldPaymentDialog(
    wxWindow* parent_win, const GoldPayment& payment, bool is_new,
    const std::vector<GoldSourceA>& source_aa, bool is_bill_known, double left
) :
    m_payment(payment),
    m_source_aa(source_aa),
    m_is_bill_known(is_bill_known),
    m_left(left),
    m_is_typed(!is_new)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, is_new ? _t("Add Payment") : _t("Change Payment"));
    const Box box = add_box(this, add_box_row(this), _t("Payment Details"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_label(panel, grid, _t("Paid With"));
    w_kind_choice = new wxChoice(panel, wxID_ANY);
    const wxString kind_name_a[] = {
        _t("Account"), _t("Gold Savings Plan"), _t("Exchanged or Returned Jewellery"),
        _t("Round Off")
    };
    for (GoldPayment::KIND a_kind : {
        GoldPayment::ACCOUNT, GoldPayment::PLAN, GoldPayment::MELTED, GoldPayment::ROUND_OFF
    }) {
        if (m_source_aa[a_kind].empty())
            continue;
        m_kind_a.push_back(a_kind);
        w_kind_choice->Append(kind_name_a[a_kind]);
        if (m_kind_a.size() == 1 || a_kind == m_payment.kind)
            w_kind_choice->SetSelection(static_cast<int>(m_kind_a.size()) - 1);
    }
    grid->Add(w_kind_choice, g_flagsExpand);
    add_label(panel, grid, _t("Paid From"), true);
    w_source_choice = new wxChoice(panel, wxID_ANY,
        wxDefaultPosition, FromDIP(wxSize(220, -1))
    );
    grid->Add(w_source_choice, g_flagsExpand);
    w_available_label = add_result(panel, grid, _t("Available"));

    w_date_picker = add_date(panel, grid, _t("Date"));
    w_date_picker->setValue(m_payment.date.dateTime());
    mmToolTip(w_date_picker, _t("The day on which the money leaves the account"));
    add_label(panel, grid, _t("Amount"), true);
    w_amount_text = add_amount(panel, grid,
        CurrencyModel::instance().get_base_data_n(), m_payment.amount
    );
    w_left_label = add_result(panel, grid, _t("Left to Pay"), true);
    add_buttons(this, GetSizer());

    updateKind();
    w_kind_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        m_is_typed = false;
        updateKind();
    });
    w_source_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        if (kind() != GoldPayment::ACCOUNT)
            m_is_typed = false;
        updateAmount();
    });
    w_amount_text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        m_is_typed = true;
        updateLeft();
        event.Skip();
    });
    // a formula is worked out when the field is left
    w_amount_text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
        CallAfter(&GoldPaymentDialog::updateLeft);
        event.Skip();
    });
    Bind(wxEVT_BUTTON, &GoldPaymentDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_amount_text->SetFocus();
}

GoldPayment::KIND GoldPaymentDialog::kind() const
{
    const int i = w_kind_choice->GetSelection();
    return (i >= 0) ? m_kind_a[i] : GoldPayment::ACCOUNT;
}

const GoldSource* GoldPaymentDialog::source_n() const
{
    const GoldSourceA& source_a = m_source_aa[kind()];
    const int i = w_source_choice->GetSelection();
    return (i >= 0 && i < static_cast<int>(source_a.size())) ? &source_a[i] : nullptr;
}

void GoldPaymentDialog::updateKind()
{
    const GoldSourceA& source_a = m_source_aa[kind()];
    w_source_choice->Clear();
    for (const GoldSource& source : source_a) {
        w_source_choice->Append(source.name);
        if (m_payment.is_from(kind(), source.id))
            w_source_choice->SetSelection(static_cast<int>(w_source_choice->GetCount()) - 1);
    }
    // an account is chosen by the user, if there are several
    if (w_source_choice->GetSelection() == wxNOT_FOUND && !source_a.empty() &&
        (kind() != GoldPayment::ACCOUNT || source_a.size() == 1)
    )
        w_source_choice->SetSelection(0);
    // there is nothing to choose for a round off
    const bool is_round_off = (kind() == GoldPayment::ROUND_OFF);
    w_source_choice->Enable(!is_round_off);
    if (is_round_off)
        mmToolTip(w_amount_text,
            _t("The small part of the bill that the shop did not ask for. No account changes. If you paid a little more than the bill, enter it with a minus.")
        );
    else
        w_amount_text->UnsetToolTip();
    updateAmount();
}

// Suggest what is left to pay, but not more than there is.
void GoldPaymentDialog::updateAmount()
{
    const GoldSource* a_source_n = source_n();
    const bool is_round_off = (kind() == GoldPayment::ROUND_OFF);
    const bool has_limit = a_source_n && kind() != GoldPayment::ACCOUNT && !is_round_off;
    show_result(w_available_label, has_limit, has_limit ? a_source_n->available : 0.0);
    if (!m_is_typed) {
        double amount = m_is_bill_known ? std::max(m_left, 0.0) : 0.0;
        if (has_limit)
            amount = m_is_bill_known
                ? std::min(amount, a_source_n->available) : a_source_n->available;
        // it can be negative; a large amount is not a round off
        if (is_round_off)
            amount = (m_is_bill_known && std::abs(m_left) < s_large_round_off) ? m_left : 0.0;
        amount = std::round(amount * 100.0) / 100.0;
        // this does not send an event
        w_amount_text->ChangeValue(std::abs(amount) >= s_cent
            ? CurrencyModel::instance().toString(amount, CurrencyModel::instance().get_base_data_n())
            : wxString("")
        );
    }
    updateLeft();
}

void GoldPaymentDialog::updateLeft()
{
    show_result(w_left_label, m_is_bill_known, m_left - live(w_amount_text));
}

void GoldPaymentDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const GoldSource* a_source_n = source_n();
    if (!a_source_n)
        return warn(this, _t("Choose the account."));
    const bool is_round_off = (kind() == GoldPayment::ROUND_OFF);
    double amount = 0.0;
    if (!w_amount_text->checkValue(amount, !is_round_off))
        return;
    if (std::abs(amount) < s_cent)
        return warn(this, _t("Enter the amount."));
    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date > mmDate::today() && date != m_payment.date)
        return warn(this, _t("The date is in the future."));

    if (is_round_off) {
        if (std::abs(amount) >= s_large_round_off && !confirm(this,
            _t("This is a large round off. No account pays it, and it changes the cost of the item.")
        ))
            return;
    }
    else if (kind() == GoldPayment::MELTED) {
        const GoldPiece source = GoldPiece::find(a_source_n->id);
        if (date.isoDate() < source.m_out_date)
            return warn(this, wxString::Format(
                _t("This jewellery went to the shop on %s. The payment cannot be before it."),
                mmGetDateForDisplay(source.m_out_date)
            ));
        if (amount > a_source_n->available + s_cent)
            return warn(this, wxString::Format(
                _t("Only %s is left of the value of this jewellery."),
                CurrencyModel::instance().toCurrency(a_source_n->available)
            ));
    }
    else if (kind() == GoldPayment::PLAN && amount > a_source_n->available + s_cent)
        return warn(this, _t("The plan does not have this much money on this date. If the jeweller gives more than the balance, first add it with Add Gain or Loss."));

    // such a payment has no entry, so an entry cannot become one
    m_payment.kind      = kind();
    const bool is_kept = m_payment.has_entry();
    m_payment.source_id = a_source_n->id;
    m_payment.date      = date;
    m_payment.amount    = amount;
    m_payment.trx_id    = is_kept ? m_payment.trx_id : int64(-1);
    m_payment.is_auto   = false;
    EndModal(wxID_OK);
}

// -- GoldPieceDialog

// One of the numbered boxes. Its fields are on a panel with a vertical sizer.
static wxPanel* add_section(
    wxWindow* win, wxSizer* sizer, const wxString& title, wxSizer*& content
) {
    wxStaticBox* frame = new wxStaticBox(win, wxID_ANY, title);
    // only the title is bold
    frame->SetOwnFont(win->GetFont().Bold());
    wxStaticBoxSizer* box_sizer = new wxStaticBoxSizer(frame, wxVERTICAL);
    sizer->Add(box_sizer, wxSizerFlags().Expand().Border(wxALL, 5));
    wxPanel* panel = new wxPanel(frame, wxID_STATIC);
    box_sizer->Add(panel, wxSizerFlags(1).Expand().Border(wxALL, 2));
    content = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(content);
    return panel;
}

// A column of labels and a column of fields; it is not on a panel of its own.
static wxFlexGridSizer* add_fields(wxSizer* sizer, int proportion)
{
    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1, 1);
    sizer->Add(grid, wxSizerFlags(proportion).Expand());
    return grid;
}

// Above a part of a box.
static void add_heading(wxWindow* win, wxSizer* sizer, const wxString& text)
{
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, text);
    label->SetFont(win->GetFont().Bold());
    sizer->Add(label, g_flagsV);
}

// Two of them are side by side in a box.
static void make_narrow(wxWindow* field, int width)
{
    field->SetMinSize(field->FromDIP(wxSize(width, -1)));
}

static const wxString gst_name(double percent)
{
    return wxString::Format(_t("GST @ %s%%"),
        CurrencyModel::instance().toString(percent, nullptr, 2)
    );
}

// A calculated amount in a list of amounts. The rows are lower than those of the
// fields.
static wxStaticText* add_amount_row(
    wxWindow* win, wxSizer* grid, const wxString& text, bool is_bold = false,
    wxStaticText** name_nn = nullptr
) {
    const wxFont font = is_bold ? win->GetFont().Bold() : win->GetFont();
    wxStaticText* name = new wxStaticText(win, wxID_STATIC, text);
    name->SetFont(font);
    if (name_nn)
        *name_nn = name;
    grid->Add(name, wxSizerFlags().CentreVertical().Border(wxALL, 3));
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, "-",
        wxDefaultPosition, win->FromDIP(wxSize(110, -1)), wxALIGN_RIGHT | wxST_NO_AUTORESIZE
    );
    label->SetFont(font);
    grid->Add(label, wxSizerFlags()
        .Align(wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL).Border(wxALL, 3)
    );
    return label;
}

// The same for a sum, on a panel that gets a colour.
static wxStaticText* add_sum_row(
    wxWindow* win, wxSizer* sizer, const wxString& text, wxPanel*& panel
) {
    panel = new wxPanel(win, wxID_STATIC);
    sizer->Add(panel, wxSizerFlags().Expand().Border(wxTOP | wxBOTTOM, 2));
    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1, 1);
    panel->SetSizer(grid);
    return add_amount_row(panel, grid, text, true);
}

// The theme has set other colours before. The text is black or white.
static void colour_panel(wxPanel* panel, const wxColour& colour)
{
    const wxColour text_colour = *mmUserColor::bestFontColor(colour);
    panel->SetBackgroundColour(colour);
    for (wxWindow* child : panel->GetChildren()) {
        child->SetBackgroundColour(colour);
        child->SetForegroundColour(text_colour);
    }
    panel->Refresh();
}

// Add a piece of jewellery or a coin: bought (also with a gold plan), received
// as a gift, or made of digital gold. It also changes the details and the
// payments of a piece.
class GoldPieceDialog : public wxDialog
{
public:
    enum MODE { MODE_NEW = 0, MODE_EDIT, MODE_MINT, MODE_GIVE };

private:
    // MODE_GIVE is a new piece that begins with HOW_GIVE
    enum { HOW_BOUGHT = 0, HOW_GIFT, HOW_GIVE };

    const MODE m_mode;
    AssetData m_asset_d = AssetData();
    GoldPiece m_piece = GoldPiece();
    std::vector<GoldPayment> m_old_payment_a;   // as they are saved
    std::vector<GoldPayment> m_payment_a;
    wxString m_old_name;
    int m_how = HOW_BOUGHT;
    bool m_is_qty_auto   = false;   // the quantity follows the type

    wxArrayInt64 m_gold_id_a;
    std::vector<mmTextCtrl*> m_number_a;    // the fields that may be blank
    bool m_is_att_opened = false;
    // the recovery of the stones is worked out, until it is typed
    bool m_is_diamond_auto = true;
    bool m_is_stone_auto   = true;
    double m_received = 0.0;                // when it was sold or returned
    wxString m_round_hint;                  // the round off if none is typed

    // the window: two columns of boxes, which are scrolled
    wxScrolledWindow* w_body       = nullptr;
    wxBoxSizer*   m_column_sizer   = nullptr;
    wxBoxSizer*   m_left_sizer     = nullptr;
    wxBoxSizer*   m_right_sizer    = nullptr;
    // what has its own colour in all themes
    std::vector<std::pair<wxPanel*, wxColour>> m_colour_a;

    // piece
    wxTextCtrl*   w_name_text      = nullptr;
    wxComboBox*   w_category_combo = nullptr;
    wxComboBox*   w_owner_combo    = nullptr;
    wxSpinCtrl*   w_qty_spin       = nullptr;
    // the two sides of each row in the first box, see alignPurchaseBox()
    std::vector<wxBoxSizer*> m_left_a, m_right_a;
    std::vector<wxStaticText*> m_date_label_a;
    // beside the date, if it is made of digital gold
    wxStaticText* w_digital_label  = nullptr;
    wxStaticText* w_digital_cost   = nullptr;
    wxStaticText* w_date_label     = nullptr;
    mmDatePicker* w_date_picker    = nullptr;
    wxChoice*     w_metal_choice   = nullptr;
    wxChoice*     w_purity_choice  = nullptr;
    mmTextCtrl*   w_weight_text    = nullptr;
    mmTextCtrl*   w_gross_text     = nullptr;
    wxChoice*     w_diamond_choice = nullptr;
    mmTextCtrl*   w_diamond_ct     = nullptr;
    mmTextCtrl*   w_diamond_text   = nullptr;
    mmTextCtrl*   w_diamond_back   = nullptr;
    mmTextCtrl*   w_stone_ct       = nullptr;
    mmTextCtrl*   w_stone_text     = nullptr;
    mmTextCtrl*   w_stone_back     = nullptr;
    wxComboBox*   w_stone_combo    = nullptr;
    wxComboBox*   w_kept_combo     = nullptr;
    wxStaticText* w_stone_back_label = nullptr;
    wxTextCtrl*   w_notes_text     = nullptr;
    wxListCtrl*   w_att_list       = nullptr;
    wxButton*     w_att_open_btn   = nullptr;
    std::vector<int64> m_att_id_a;          // the rows of the list
    // bill
    wxComboBox*   w_shop_combo     = nullptr;
    wxTextCtrl*   w_bill_no_text   = nullptr;
    wxComboBox*   w_billing_combo  = nullptr;
    mmTextCtrl*   w_rate_text      = nullptr;
    mmTextCtrl*   w_making_text    = nullptr;
    mmTextCtrl*   w_extra_text     = nullptr;
    mmTextCtrl*   w_discount_text  = nullptr;
    mmTextCtrl*   w_gst_text       = nullptr;
    mmTextCtrl*   w_round_text     = nullptr;
    mmTextCtrl*   w_total_text     = nullptr;
    wxStaticText* w_gold_label     = nullptr;
    wxStaticText* w_diamond_label  = nullptr;
    wxStaticText* w_stone_label    = nullptr;
    wxStaticText* w_making_label   = nullptr;
    wxStaticText* w_extra_label    = nullptr;
    wxStaticText* w_subtotal_label = nullptr;
    wxStaticText* w_discount_label = nullptr;
    wxStaticText* w_taxable_label  = nullptr;
    wxStaticText* w_gst_name       = nullptr;   // with the percent
    wxStaticText* w_gst_label      = nullptr;
    wxStaticText* w_round_label    = nullptr;
    wxStaticText* w_final_label    = nullptr;
    // how it was got
    wxChoice*     w_how_choice     = nullptr;
    // a gift that was received
    wxPanel*      w_gift_panel     = nullptr;
    wxComboBox*   w_from_combo     = nullptr;
    wxComboBox*   w_gift_occasion  = nullptr;
    // bought for somebody
    wxPanel*      w_give_panel     = nullptr;
    wxComboBox*   w_given_to_combo = nullptr;
    wxComboBox*   w_give_occasion  = nullptr;
    // the user's own piece that was given to somebody
    wxPanel*      w_out_panel      = nullptr;
    wxComboBox*   w_out_to_combo   = nullptr;
    wxComboBox*   w_out_occasion   = nullptr;
    mmDatePicker* w_out_date_picker = nullptr;
    // what was paid
    wxPanel*      w_pay_panel      = nullptr;
    wxStaticText* w_no_pay_label   = nullptr;
    wxChoice*     w_gold_choice    = nullptr;
    mmTextCtrl*   w_grams_text     = nullptr;
    wxListCtrl*   w_payment_list   = nullptr;
    wxButton*     w_add_btn        = nullptr;
    wxButton*     w_change_btn     = nullptr;
    wxButton*     w_remove_btn     = nullptr;
    wxStaticText* w_total_label    = nullptr;
    wxStaticText* w_credit_label   = nullptr;
    wxStaticText* w_net_label      = nullptr;
    wxStaticText* w_paid_label     = nullptr;
    wxStaticText* w_left_label     = nullptr;
    wxPanel*      w_status_panel   = nullptr;
    wxStaticText* w_status_label   = nullptr;
    wxPanel*      w_exchange_panel = nullptr;   // only if there is an exchange
    wxStaticText* w_exchange_label = nullptr;
    wxCheckBox*   w_outside_check  = nullptr;
    // the value today
    wxStaticText* w_rate_label     = nullptr;
    wxStaticText* w_metal_label    = nullptr;
    wxStaticText* w_back_label     = nullptr;
    wxStaticText* w_value_label    = nullptr;
    wxStaticText* w_gain_label     = nullptr;
    wxStaticText* w_return_label   = nullptr;

public:
    // id: plan (new), asset (edit), or digital gold account (mint); or -1
    GoldPieceDialog(wxWindow* parent_win, MODE mode, int64 id);
    // the attachments may have changed, also if the window was cancelled
    bool is_att_opened() const { return m_is_att_opened; }

private:
    void loadPayments();
    void addPlanPayment(int64 plan_id);
    void createControls(int64 id);
    // the boxes, in the order of their numbers
    void createPurchaseBox(int64 id);
    void createPieceBox();
    void addPurchaseRow(wxSizer* sizer);
    void alignPurchaseBox();
    void priceToStones();
    void createStoneBox();
    void createNotesBox();
    void createBillBox();
    void createPaymentBox();
    void createValueBox();
    // one or two columns, for a width of the body
    void setColumns(int width);
    void fitWindow();
    void onWheel(wxMouseEvent& event);
    bool is_gift() const { return m_how == HOW_GIFT; }
    void onHow();
    void updateHow();
    auto metal() const -> Metal::ID;
    void fillPurities(double purity);
    void suggestQty();
    auto typedPiece() const -> GoldPiece;
    void updateBill();
    void updateStatus(bool is_known, double paid, double left);
    // The estimates of the last box. They are not saved as a value of the piece.
    void updateValue(const GoldPiece& piece, const GoldPiece::Bill& b);
    // of the digital gold that it is made of
    double digitalCost() const;

    // the payments
    static double sum(
        const std::vector<GoldPayment>& payment_a, GoldPayment::KIND kind, int64 source_id
    );
    // the most that a plan or a piece can give, without its other payments
    double available(GoldPayment::KIND kind, int64 source_id, int without) const;
    auto sources(int without) const -> std::vector<GoldSourceA>;
    double left(const GoldPiece& piece, const GoldPiece::Bill& b) const;
    int  selectedPayment() const;
    void showPayments();
    void updateButtons();
    void onAddPayment();
    void onChangePayment();
    void onRemovePayment();
    // what the shop gives for old jewellery
    double exchangeCredit(const GoldPiece& piece) const;
    // the files of a new item have the id 0
    int64 attachmentRefId() const { return m_mode == MODE_EDIT ? m_asset_d.m_id : int64(0); }
    void showAttachments();
    void onAttachments();
    void onOpenAttachment();
    void onCancel(wxCommandEvent& event);
    auto old_n(const GoldPayment& payment) const -> const GoldPayment*;

    void onOk(wxCommandEvent& event);
    bool checkBill(const GoldPiece& piece);
    bool checkPayments(const mmDate& date);
    bool checkPlan(int64 plan_id);
    bool checkDigital(const mmDate& date, int64& gold_id, double& grams);
    bool save(GoldPiece& piece, int64 gold_id, double grams);
    bool saveMint(GoldPiece& piece, int64 gold_id, double grams);
    bool savePayments(GoldPiece& piece);
};


GoldPieceDialog::GoldPieceDialog(wxWindow* parent_win, MODE mode, int64 id) :
    m_mode(mode)
{
    if (m_mode == MODE_EDIT) {
        m_asset_d = *AssetModel::instance().get_idN_data_n(id);
        m_piece = GoldPiece::find(id);
        m_old_name = m_asset_d.m_name;
        loadPayments();
        // an earlier version had a cost without a bill; now it is the total
        if (!m_piece.m_is_gift && !m_piece.m_is_minted && !m_piece.bill().is_known &&
            m_old_payment_a.empty()
        ) {
            const double cost = m_piece.cost(m_asset_d);
            if (cost >= s_cent) {
                m_piece.m_total = cost;
                m_piece.m_is_paid_outside = true;
            }
        }
        // It is only in the list that is shown. It has no date of its own.
        if (!m_piece.m_is_gift && m_piece.m_old_gold > 0) {
            GoldPayment payment;
            payment.kind         = GoldPayment::OLD_JEWELLERY;
            payment.source_id    = 0;
            payment.date         = m_asset_d.m_start_date;
            payment.is_date_auto = true;
            payment.amount       = m_piece.m_old_gold;
            m_payment_a.push_back(payment);
        }
        m_piece.m_typed_cost = 0.0;
        priceToStones();
        if (m_piece.is_out())
            m_received = m_piece.m_is_melted
                ? m_piece.m_melt_value : GoldPiece::linked(m_asset_d).received;
    }
    m_piece.m_is_minted = m_piece.m_is_minted || m_mode == MODE_MINT;

    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_mode == MODE_NEW  ? _t("Add Jewellery") :
        m_mode == MODE_EDIT ? (m_piece.is_given() ? _t("Edit Gift") : _t("Edit Jewellery")) :
        m_mode == MODE_GIVE ? _t("Buy a Gift for Someone") :
                              _t("Make Coin or Jewellery"),
        wxDefaultPosition, wxDefaultSize,
        wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX
    );
    createControls(id);
    SetIcon(mmPath::getProgramIcon());
    mmThemeAutoColour(this);
    for (const auto& colour : m_colour_a)
        colour_panel(colour.first, colour.second);
    // also the colour of the status
    updateBill();
    fitWindow();
    Centre();
    if (m_mode == MODE_EDIT)
        w_name_text->SetFocus();
    else
        w_date_picker->SetFocus();
}

// The columns are side by side if there is space for both.
void GoldPieceDialog::setColumns(int width)
{
    // both have the same width
    const int needed = 2 * std::max(
        m_left_sizer->GetMinSize().x, m_right_sizer->GetMinSize().x
    ) + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
    const bool is_wide = (width >= needed);
    if ((m_column_sizer->GetOrientation() == wxHORIZONTAL) == is_wide)
        return;
    m_column_sizer->SetOrientation(is_wide ? wxHORIZONTAL : wxVERTICAL);
    for (wxSizer* sizer : { m_left_sizer, m_right_sizer })
        m_column_sizer->GetItem(sizer)->SetProportion(is_wide ? 1 : 0);
}

// As large as its boxes, but not larger than the screen. The rest is scrolled.
void GoldPieceDialog::fitWindow()
{
    const wxSize area  = wxDisplay(GetParent()).GetClientArea().GetSize();
    const wxSize frame = GetSize() - GetClientSize();
    const wxSize most  = area - frame;
    const wxSize body_min = FromDIP(wxSize(480, 220));
    w_body->SetMinSize(body_min);
    const wxSize least = GetSizer()->GetMinSize();

    setColumns(most.x);
    const wxSize body = w_body->GetSizer()->GetMinSize();
    const int bar = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
    SetMinClientSize(wxSize(std::min(least.x, most.x), std::min(least.y, most.y)));
    SetClientSize(
        std::min(std::max(body.x + bar, least.x), most.x),
        std::min(body.y + least.y - body_min.y, most.y)
    );
    Layout();
    layout_body(w_body);
}

// The payments that were saved, also those that were changed in the accounts.
// The digital gold of a piece is not a payment that can be changed.
void GoldPieceDialog::loadPayments()
{
    const int64 base_id = CurrencyModel::instance().get_base_data_n()->m_id;
    std::vector<int64> trx_id_a = m_piece.m_give_trx_a;
    if (!m_piece.m_to_give) {
        for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
            AssetModel::s_ref_type, m_asset_d.m_id
        ))
            trx_id_a.push_back(tl_d.m_trx_id);
    }
    for (const int64& trx_id : trx_id_a) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(trx_id);
        if (!trx_n || !trx_n->is_valid() || trx_n->is_deposit() || trx_n->is_transfer() ||
            DigitalGold::is_gold(trx_n->m_account_id)
        )
            continue;
        const TrxData trx_d = *trx_n;
        const AccountData* account_n = AccountModel::instance().get_idN_data_n(trx_d.m_account_id);
        if (!account_n)
            continue;
        const int64 currency_id = account_n->m_currency_id;
        GoldPayment payment;
        payment.kind = GoldPlan::is_plan(trx_d.m_account_id)
            ? GoldPayment::PLAN : GoldPayment::ACCOUNT;
        payment.source_id  = trx_d.m_account_id;
        payment.date       = trx_d.m_date();
        payment.trx_id     = trx_d.m_id;
        payment.is_foreign = (currency_id != base_id);
        payment.amount     = trx_d.m_amount *
            CurrencyHistoryModel::instance().get_id_date_rate(currency_id, trx_d.m_date());
        m_old_payment_a.push_back(payment);
    }
    for (const GoldPiece::Melt& melt : m_piece.m_melt_a) {
        GoldPayment payment;
        payment.kind      = GoldPayment::MELTED;
        payment.source_id = melt.m_asset_id;
        payment.date      = mmDate(melt.m_date);
        payment.amount    = melt.m_amount;
        m_old_payment_a.push_back(payment);
    }
    if (std::abs(m_piece.m_round_off) >= s_cent) {
        GoldPayment payment;
        payment.kind      = GoldPayment::ROUND_OFF;
        payment.source_id = 0;
        payment.date      = m_piece.m_round_off_date.empty()
            ? m_asset_d.m_start_date : mmDate(m_piece.m_round_off_date);
        payment.amount    = m_piece.m_round_off;
        m_old_payment_a.push_back(payment);
    }
    std::stable_sort(m_old_payment_a.begin(), m_old_payment_a.end(),
        [](const GoldPayment& x, const GoldPayment& y) { return x.date < y.date; }
    );
    m_payment_a = m_old_payment_a;
}

// The piece is bought with this plan. The amount follows the bill.
void GoldPieceDialog::addPlanPayment(int64 plan_id)
{
    GoldPlan plan;
    if (!GoldPlan::find(plan_id, plan))
        return;
    const AccountData account_d = *plan.account_n();
    if (clean(w_shop_combo).empty())
        w_shop_combo->SetValue(account_d.m_held_at);
    if (account_d.m_currency_id != CurrencyModel::instance().get_base_data_n()->m_id)
        return;
    GoldPayment payment;
    payment.kind         = GoldPayment::PLAN;
    payment.source_id    = plan_id;
    payment.is_auto      = true;
    payment.is_date_auto = true;
    m_payment_a.push_back(payment);
}

void GoldPieceDialog::createControls(int64 id)
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);
    wxBoxSizer* title_sizer = new wxBoxSizer(wxHORIZONTAL);
    main_sizer->Add(title_sizer, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 5));
    title_sizer->Add(new wxStaticBitmap(this, wxID_ANY,
        mmImage::bitmapBundle(mmImage::png::JEWELLERY, 24)
    ), g_flagsH);
    wxStaticText* title = new wxStaticText(this, wxID_STATIC,
        m_mode == MODE_NEW ? wxString(_t("Jewellery Purchase Entry")) : GetTitle()
    );
    title->SetFont(GetFont().Larger().Bold());
    title_sizer->Add(title, g_flagsH);

    w_body = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxHSCROLL | wxVSCROLL | wxTAB_TRAVERSAL
    );
    w_body->SetScrollRate(FromDIP(10), FromDIP(10));
    main_sizer->Add(w_body, wxSizerFlags(1).Expand());
    wxBoxSizer* body_sizer = new wxBoxSizer(wxVERTICAL);
    w_body->SetSizer(body_sizer);
    m_column_sizer = new wxBoxSizer(wxHORIZONTAL);
    body_sizer->Add(m_column_sizer, wxSizerFlags().Expand());
    m_left_sizer = new wxBoxSizer(wxVERTICAL);
    m_column_sizer->Add(m_left_sizer, wxSizerFlags(1).Expand());
    m_right_sizer = new wxBoxSizer(wxVERTICAL);
    m_column_sizer->Add(m_right_sizer, wxSizerFlags(1).Expand());
    w_body->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        // with the scroll bar, so that it does not depend on whether there is one
        setColumns(w_body->GetSize().x);
        event.Skip();
    });

    // the key Tab follows this order
    createPurchaseBox(id);
    createPieceBox();
    alignPurchaseBox();
    createStoneBox();
    createNotesBox();
    createBillBox();
    createPaymentBox();
    createValueBox();
    add_buttons(this, main_sizer);

    // The wheel scrolls the boxes. It must not change a value by accident.
    for (wxWindow* field : std::vector<wxWindow*>{
        w_how_choice, w_gold_choice, w_shop_combo, w_billing_combo, w_from_combo,
        w_gift_occasion, w_given_to_combo, w_give_occasion, w_out_to_combo, w_out_occasion,
        w_category_combo, w_owner_combo, w_qty_spin, w_metal_choice, w_purity_choice,
        w_diamond_choice, w_stone_combo, w_kept_combo
    }) {
        if (field)
            field->Bind(wxEVT_MOUSEWHEEL, &GoldPieceDialog::onWheel, this);
    }

    for (mmTextCtrl* text : {
        w_weight_text, w_gross_text, w_diamond_ct, w_diamond_text, w_stone_ct, w_stone_text,
        w_diamond_back, w_stone_back,
        w_rate_text, w_making_text, w_extra_text, w_discount_text, w_gst_text,
        w_round_text, w_total_text
    }) {
        if (text)
            m_number_a.push_back(text);
    }
    for (mmTextCtrl* text : m_number_a) {
        text->Bind(wxEVT_TEXT, [this, text](wxCommandEvent& event) {
            // a bill has a typed total or a typed round off; the last one counts
            if (text == w_round_text && !clean(text).empty())
                w_total_text->ChangeValue("");
            else if (text == w_total_text && !clean(text).empty())
                w_round_text->ChangeValue("");
            // a blank recovery is filled in again when the field is left
            if (text == w_diamond_back)
                m_is_diamond_auto = clean(text).empty();
            else if (text == w_stone_back)
                m_is_stone_auto = clean(text).empty();
            updateBill();
            event.Skip();
        });
        // a formula is worked out when the field is left
        text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
            CallAfter(&GoldPieceDialog::updateBill);
            event.Skip();
        });
    }
    w_metal_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        fillPurities(Metal::usual_purity(metal()));
        updateBill();
    });
    w_purity_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateBill(); });
    if (w_gold_choice) {
        w_gold_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateBill(); });
        w_grams_text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
            updateBill();
            event.Skip();
        });
    }
    m_is_qty_auto = (m_mode != MODE_EDIT);
    w_category_combo->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        suggestQty();
        event.Skip();
    });
    w_category_combo->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent& event) {
        CallAfter(&GoldPieceDialog::suggestQty);
        event.Skip();
    });
    w_qty_spin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent& event) {
        m_is_qty_auto = false;
        event.Skip();
    });
    w_outside_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { updateBill(); });
    if (w_how_choice) {
        w_how_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { onHow(); });
    }
    // a new payment has the date of the piece
    w_date_picker->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent& event) {
        CallAfter(&GoldPieceDialog::updateBill);
        event.Skip();
    });

    w_add_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onAddPayment(); });
    w_change_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onChangePayment(); });
    w_remove_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onRemovePayment(); });
    w_payment_list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) { onChangePayment(); });
    w_payment_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { updateButtons(); });
    w_payment_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { updateButtons(); });
    Bind(wxEVT_BUTTON, &GoldPieceDialog::onOk, this, wxID_OK);
    Bind(wxEVT_BUTTON, &GoldPieceDialog::onCancel, this, wxID_CANCEL);
    if (m_mode == MODE_NEW)
        addPlanPayment(id);
    updateHow();
    updateBill();
}

// The files of a new item are kept with the id 0 until it is saved, as in the
// other windows. If the window is cancelled, they are deleted.
void GoldPieceDialog::onAttachments()
{
    AttachmentDialog dlg(this, AssetModel::s_ref_type, attachmentRefId());
    dlg.ShowModal();
    m_is_att_opened = true;
    showAttachments();
}

void GoldPieceDialog::showAttachments()
{
    m_att_id_a.clear();
    w_att_list->DeleteAllItems();
    for (const AttachmentData& att_d : AttachmentModel::instance().find_ref_data_a(
        AssetModel::s_ref_type, attachmentRefId()
    )) {
        const long row = w_att_list->InsertItem(w_att_list->GetItemCount(), att_d.m_description);
        w_att_list->SetItem(row, 1, att_d.m_filename);
        m_att_id_a.push_back(att_d.m_id);
    }
    w_att_open_btn->Enable(false);
}

void GoldPieceDialog::onOpenAttachment()
{
    const long i = w_att_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (i < 0 || i >= static_cast<long>(m_att_id_a.size()))
        return;
    const AttachmentData* att_n = AttachmentModel::instance().get_idN_data_n(m_att_id_a[i]);
    // it says if the file is not there
    if (att_n)
        mmAttachment::openFile(AttachmentModel::instance().get_data_file(*att_n));
}

// Also for the key Escape, and if the window is closed.
void GoldPieceDialog::onCancel(wxCommandEvent& event)
{
    if (m_mode != MODE_EDIT)
        AttachmentModel::instance().purge_ref_all(AssetModel::s_ref_type, 0);
    event.Skip();
}

void GoldPieceDialog::onHow()
{
    const int how = w_how_choice->GetSelection();
    wxString message;
    if (how == HOW_GIFT && !m_payment_a.empty())
        message = _t("Nothing is paid for a gift that you received. Remove the payments first.");
    else if (how == HOW_GIVE && m_piece.is_out())
        message = m_piece.m_given
            ? _t("This item was yours before you gave it. The person and the date are shown below.")
            : _t("This item was sold, exchanged or returned. Undo that first.");
    if (!message.empty()) {
        w_how_choice->SetSelection(m_how);
        return warn(this, message);
    }
    m_how = how;
    updateHow();
    updateBill();
    layout_body(w_body);
}

// Show only the fields that are needed.
void GoldPieceDialog::updateHow()
{
    if (w_gift_panel)
        w_gift_panel->Show(m_how == HOW_GIFT);
    if (w_give_panel)
        w_give_panel->Show(m_how == HOW_GIVE);
    w_pay_panel->Show(m_how != HOW_GIFT);
    w_no_pay_label->Show(m_how == HOW_GIFT);
    w_date_label->SetLabelText(m_how == HOW_GIFT ? _t("Date Received") : _t("Purchase Date"));
}

void GoldPieceDialog::onWheel(wxMouseEvent& event)
{
    if (event.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL)
        return;
    int x = 0, y = 0;
    w_body->GetViewStart(&x, &y);
    w_body->Scroll(x, std::max(y + (event.GetWheelRotation() > 0 ? -5 : 5), 0));
}

Metal::ID GoldPieceDialog::metal() const
{
    const int i = w_metal_choice->GetSelection();
    return (i > 0 && i < Metal::COUNT) ? static_cast<Metal::ID>(i) : Metal::GOLD;
}

// The purities of the metal that is chosen now.
void GoldPieceDialog::fillPurities(double purity)
{
    w_purity_choice->Clear();
    for (double value : Metal::purities(metal())) {
        const int i = w_purity_choice->Append(value > 0
            ? Metal::purity_name(metal(), value) : wxString(_t("Not Gold"))
        );
        if (value == purity)
            w_purity_choice->SetSelection(i);
    }
}

// Earrings and bangles are usually two, until the user enters a number.
void GoldPieceDialog::suggestQty()
{
    if (!m_is_qty_auto)
        return;
    const wxString type = clean(w_category_combo).Lower();
    const bool is_pair = type.StartsWith("earring") || type.StartsWith("bangle") ||
        type == wxString(_t("Earrings")).Lower() || type == wxString(_t("Bangle")).Lower();
    w_qty_spin->SetValue(is_pair ? 2 : 1);
}

void GoldPieceDialog::createPurchaseBox(int64 id)
{
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_left_sizer, "1.  " + wxString(_t("Purchase Details")), content);

    // it was made of digital gold before
    const bool is_minted = m_mode != MODE_MINT && m_piece.m_is_minted;
    wxBoxSizer* date_row = new wxBoxSizer(wxHORIZONTAL);
    content->Add(date_row, wxSizerFlags().Expand());
    wxBoxSizer* date_sizer = new wxBoxSizer(wxHORIZONTAL);
    date_row->Add(date_sizer, wxSizerFlags(3).Expand());
    w_date_label = add_label(panel, date_sizer, _t("Purchase Date"));
    m_date_label_a = { w_date_label };
    w_date_picker = new mmDatePicker(panel, wxID_ANY);
    date_sizer->Add(w_date_picker->mmGetLayout(false), wxSizerFlags().CentreVertical());

    if (is_minted) {
        wxBoxSizer* cost_sizer = new wxBoxSizer(wxHORIZONTAL);
        date_row->Add(cost_sizer, wxSizerFlags(2).Expand());
        w_digital_label = add_label(panel, cost_sizer, _t("Cost of the Digital Gold"));
        w_digital_cost = new wxStaticText(panel, wxID_STATIC, CurrencyModel::instance().toCurrency(digitalCost()),
            wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT
        );
        cost_sizer->Add(w_digital_cost, wxSizerFlags(g_flagsH).Proportion(1));
    }

    // on the first row, beside the purchase type if there is one
    auto add_kept = [&]() {
        add_label(panel, m_right_a.back(), _t("Where It's Kept"));
        w_kept_combo = add_combo(panel, m_right_a.back(), m_piece.m_kept_at, GoldPiece::places());
        mmToolTip(w_kept_combo, _t("Choose a place, or type a new one, e.g., the bank and the number of the locker. It is then in the list the next time."));
    };
    if (m_mode == MODE_EDIT) {
        mmDate date = m_asset_d.m_start_date;
        w_date_picker->setValue(date.dateTime());
        // the digital gold left on this date
        w_date_picker->Enable(!m_piece.m_is_minted);
    }

    addPurchaseRow(content);
    if (m_mode == MODE_MINT) {
        add_label(panel, m_left_a.back(), _t("Digital Gold"));
        w_gold_choice = add_digital(panel, m_left_a.back(), m_gold_id_a, id);
        add_kept();
        addPurchaseRow(content);
        add_label(panel, m_left_a.back(), _t("Digital Gold Used (Grams)"), true);
        w_grams_text = add_grams(panel, m_left_a.back(), 0.0);
        mmToolTip(w_grams_text, _t("These grams leave the digital gold at their average cost"));
    }
    else if (is_minted) {
        // it cannot be anything else, and it is not saved
        add_label(panel, m_left_a.back(), _t("Purchase Type"));
        wxChoice* type_choice = new wxChoice(panel, wxID_ANY);
        type_choice->Append(_t("Bought"));
        type_choice->SetSelection(0);
        type_choice->Disable();
        m_left_a.back()->Add(type_choice, g_flagsExpand);
        add_kept();
    }
    else {
        add_label(panel, m_left_a.back(), _t("Purchase Type"));
        w_how_choice = new wxChoice(panel, wxID_ANY);
        w_how_choice->Append(_t("Bought"));
        w_how_choice->Append(_t("Gift Received or Inherited"));
        w_how_choice->Append(_t("Bought to Give as a Gift"));
        mmToolTip(w_how_choice,
            _t("What you buy to give as a gift is an expense. It is not counted as your jewellery.")
        );
        // an earlier version did not keep it, but a gift had no cost
        const bool is_old_gift = m_mode == MODE_EDIT && !m_piece.m_has_origin &&
            m_piece.cost(m_asset_d) < s_cent;
        m_how = (m_mode == MODE_GIVE || m_piece.m_to_give) ? HOW_GIVE :
            m_payment_a.empty() && (m_piece.m_is_gift || is_old_gift) ? HOW_GIFT : HOW_BOUGHT;
        w_how_choice->SetSelection(m_how);
        m_left_a.back()->Add(w_how_choice, g_flagsExpand);
        add_kept();
    }

    addPurchaseRow(content);
    // a piece bought with a plan comes from its jeweller, see addPlanPayment()
    add_label(panel, m_left_a.back(), _t("Shop / Jeweller"));
    w_shop_combo = add_combo(panel, m_left_a.back(), m_piece.m_shop,
        GoldNames::find_all(GoldNames::SHOPS)
    );
    mmToolTip(w_shop_combo, _t("Choose a shop, or type a new one. It is then in the list the next time."));
    addPurchaseRow(content);
    add_label(panel, m_left_a.back(), _t("Billing Name"));
    w_billing_combo = add_combo(panel, m_left_a.back(), m_piece.m_billing_name,
        GoldNames::find_all(GoldNames::PERSONS)
    );
    mmToolTip(w_billing_combo, _t("The person whose name is on the bill"));
    add_label(panel, m_right_a.back(), _t("Bill Number"));
    w_bill_no_text = add_text(panel, m_right_a.back(), m_piece.m_bill_no);

    const wxArrayString person_a = GoldNames::find_all(GoldNames::PERSONS);
    const wxArrayString occasion_a = GoldPiece::occasions();
    if (w_how_choice) {
        // a gift that was received
        w_gift_panel = add_rows(panel, content);
        addPurchaseRow(w_gift_panel->GetSizer());
        add_label(w_gift_panel, m_left_a.back(), _t("Gift From"));
        w_from_combo = add_combo(w_gift_panel, m_left_a.back(), m_piece.m_gift_from, person_a);
        add_label(w_gift_panel, m_right_a.back(), _t("Occasion"));
        w_gift_occasion = add_combo(w_gift_panel, m_right_a.back(), m_piece.m_gift_occasion, occasion_a);

        // bought for somebody
        w_give_panel = add_rows(panel, content);
        addPurchaseRow(w_give_panel->GetSizer());
        const bool is_give = m_piece.m_to_give;
        add_label(w_give_panel, m_left_a.back(), _t("Given To"));
        w_given_to_combo = add_combo(w_give_panel, m_left_a.back(),
            is_give ? m_piece.m_given_to : wxString(""), person_a
        );
        add_label(w_give_panel, m_right_a.back(), _t("Occasion"));
        w_give_occasion = add_combo(w_give_panel, m_right_a.back(),
            is_give ? m_piece.m_given_occasion : wxString(""), occasion_a
        );
    }

    if (m_piece.is_out() && m_piece.m_given) {
        w_out_panel = add_rows(panel, content);
        addPurchaseRow(w_out_panel->GetSizer());
        add_label(w_out_panel, m_left_a.back(), _t("Given To"), true);
        w_out_to_combo = add_combo(w_out_panel, m_left_a.back(), m_piece.m_given_to, person_a);
        add_label(w_out_panel, m_right_a.back(), _t("Occasion"));
        w_out_occasion = add_combo(w_out_panel, m_right_a.back(), m_piece.m_given_occasion, occasion_a);
        // not in the rows above, because it is wider than the other fields
        wxBoxSizer* out_date_sizer = new wxBoxSizer(wxHORIZONTAL);
        content->Add(out_date_sizer, wxSizerFlags().Expand());
        m_date_label_a.push_back(add_label(panel, out_date_sizer, _t("Date Given")));
        w_out_date_picker = new mmDatePicker(panel, wxID_ANY);
        out_date_sizer->Add(w_out_date_picker->mmGetLayout(false), wxSizerFlags().CentreVertical());
        mmDate out_date = mmDate(m_piece.m_out_date);
        w_out_date_picker->setValue(out_date.dateTime());
    }
}

// One more row of the first box. It has a label and a field on each side; the right
// side may stay empty. The sides have the same share as those of the second box.
void GoldPieceDialog::addPurchaseRow(wxSizer* sizer)
{
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(row_sizer, wxSizerFlags().Expand());
    m_left_a.push_back(new wxBoxSizer(wxHORIZONTAL));
    row_sizer->Add(m_left_a.back(), wxSizerFlags(3).Expand());
    m_right_a.push_back(new wxBoxSizer(wxHORIZONTAL));
    row_sizer->Add(m_right_a.back(), wxSizerFlags(2).Expand());
}

// The labels and the fields of the first box get the widths of the second box, so
// that they line up in a window of any size.
void GoldPieceDialog::alignPurchaseBox()
{
    auto widths = [](wxWindow* field) {
        wxFlexGridSizer* grid = static_cast<wxFlexGridSizer*>(field->GetContainingSizer());
        // it works out the widths, with the borders
        grid->GetMinSize();
        return grid->GetColWidths();
    };
    const int border = g_flagsH.GetBorderInPixels();
    // a longer label may use the space before its field, or it gets two lines
    auto set_label = [border](wxStaticText* label, int width) {
        wxSizerItem* item = label->GetContainingSizer()->GetItem(label);
        item->SetFlag(item->GetFlag() & ~wxRIGHT);
        if (label->GetBestSize().x > width)
            label->Wrap(width);
        label->SetMinSize(wxSize(std::max(width, label->GetBestSize().x), -1));
    };
    auto align = [&](const std::vector<wxBoxSizer*>& side_a, const wxArrayInt& width_a) {
        for (wxBoxSizer* side : side_a) {
            if (side->IsEmpty())
                side->AddSpacer(0);
            side->SetMinSize(wxSize(width_a[0] + width_a[1], -1));
            if (side->GetItemCount() < 2)
                continue;
            set_label(wxDynamicCast(side->GetItem(size_t(0))->GetWindow(), wxStaticText),
                width_a[0] - border
            );
            wxSizerItem* item = side->GetItem(size_t(1));
            item->SetProportion(1);
            item->GetWindow()->SetMinSize(wxSize(width_a[1] - 2 * border, -1));
        }
    };
    const wxArrayInt left_a = widths(w_name_text);
    align(m_left_a, left_a);
    const wxArrayInt right_a = widths(w_metal_choice);
    align(m_right_a, right_a);
    // a date picker has one more border of its own
    for (wxStaticText* label : m_date_label_a)
        set_label(label, left_a[0] - 2 * border);
    if (w_digital_cost) {
        const int cost_width = w_digital_cost->GetBestSize().x;
        w_date_label->GetContainingSizer()->SetMinSize(wxSize(left_a[0] + left_a[1], -1));
        w_digital_cost->GetContainingSizer()->SetMinSize(wxSize(right_a[0] + right_a[1], -1));
        w_digital_cost->SetMinSize(wxSize(cost_width, -1));
        // the label gets two lines if the amount is so long that they do not fit
        set_label(w_digital_label, right_a[0] + right_a[1] - cost_width - 3 * border);
        w_digital_label->SetMinSize(wxDefaultSize);
    }
}

void GoldPieceDialog::createPieceBox()
{
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_left_sizer, "2.  " + wxString(_t("Jewellery Details")), content);
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    content->Add(row_sizer, wxSizerFlags().Expand());
    wxFlexGridSizer* grid = add_fields(row_sizer, 3);

    add_label(panel, grid, _t("Item Name"), true);
    w_name_text = add_text(panel, grid, m_asset_d.m_name);
    make_narrow(w_name_text, 150);

    add_label(panel, grid, _t("Jewellery Type"));
    w_category_combo = add_combo(panel, grid, m_piece.m_category,
        GoldNames::find_all(GoldNames::TYPES)
    );
    make_narrow(w_category_combo, 150);
    mmToolTip(w_category_combo, _t("Choose a type, or type a new one. It is then in the list the next time."));
    add_label(panel, grid, _t("Belongs To"));
    w_owner_combo = add_combo(panel, grid, m_piece.m_owner,
        GoldNames::find_all(GoldNames::PERSONS)
    );
    make_narrow(w_owner_combo, 150);
    add_label(panel, grid, _t("Quantity"));
    w_qty_spin = new wxSpinCtrl(panel, wxID_ANY, "",
        wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 9999, m_piece.m_qty
    );
    mmToolTip(w_qty_spin, _t("How many items this entry has, e.g., 2 for a pair of earrings. The weights, the bill and the values are for all of them together."));
    grid->Add(w_qty_spin, g_flagsExpand);

    grid = add_fields(row_sizer, 2);
    add_label(panel, grid, _t("Metal"));
    w_metal_choice = new wxChoice(panel, wxID_ANY);
    for (int i = 0; i < Metal::COUNT; ++i)
        w_metal_choice->Append(Metal::name(static_cast<Metal::ID>(i)));
    w_metal_choice->SetSelection(m_piece.m_metal);
    // it is made of digital gold
    w_metal_choice->Enable(!m_piece.m_is_minted);
    // also for the longer names of the purities
    make_narrow(w_metal_choice, 105);
    grid->Add(w_metal_choice, g_flagsExpand);
    add_label(panel, grid, _t("Purity"));
    w_purity_choice = new wxChoice(panel, wxID_ANY);
    make_narrow(w_purity_choice, 105);
    fillPurities(m_mode == MODE_EDIT ? m_piece.purity() :
        m_mode == MODE_MINT ? 24.0 : Metal::usual_purity(metal())
    );
    grid->Add(w_purity_choice, g_flagsExpand);

    add_label(panel, grid, _t("Gross Weight (g)"));
    w_gross_text = add_grams(panel, grid, m_piece.m_gross);
    make_narrow(w_gross_text, 105);
    mmToolTip(w_gross_text, _t("The whole piece, with its stones"));
    add_label(panel, grid, _t("Net Weight (g)"), true);
    w_weight_text = add_grams(panel, grid, m_piece.m_weight);
    make_narrow(w_weight_text, 105);
    mmToolTip(w_weight_text, _t("Only the gold, silver or platinum, without stones. Its value is worked out from it."));
}

// An earlier version had a price before the discount, and the stones were what is
// left of it. Now they have only a cost. The bill stays the same.
void GoldPieceDialog::priceToStones()
{
    GoldPiece& piece = m_piece;
    const GoldPiece::Bill old = piece.bill();
    // a gift without a rate or a total does not use its bill, see received_value()
    if (piece.m_price <= 0 || piece.m_is_minted || !old.has_parts ||
        (piece.m_is_gift && piece.m_rate <= 0 && piece.m_total <= 0)
    )
        return;
    const std::pair<double, double> cost = piece.stone_costs(old);
    piece.m_diamond_cost = std::round(100.0 * cost.first) / 100.0;
    piece.m_stone_cost   = std::round(100.0 * cost.second) / 100.0;
    piece.m_price = 0.0;
    // the cost has two decimals; that must not round the bill to another amount
    const GoldPiece::Bill b = piece.bill();
    if (old.is_known && std::abs(b.total - old.total) >= s_cent) {
        piece.m_has_bill_round = true;
        piece.m_bill_round = old.total - std::round(100.0 * (b.taxable + b.gst)) / 100.0;
    }
}

void GoldPieceDialog::createStoneBox()
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_left_sizer,
        "3.  " + wxString(_t("Diamond and Other Stone Details")), content
    );

    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    content->Add(row_sizer, wxSizerFlags().Expand());

    // the same rows for both
    wxBoxSizer* column = new wxBoxSizer(wxVERTICAL);
    row_sizer->Add(column, wxSizerFlags(1).Expand());
    add_heading(panel, column, _t("Diamond Details"));
    wxFlexGridSizer* grid = add_fields(column, 0);
    add_label(panel, grid, _t("Diamond Type"));
    w_diamond_choice = new wxChoice(panel, wxID_ANY);
    // in the order of GoldPiece::DIAMOND; the first is blank
    for (int i = 0; i < GoldPiece::DIAMOND_SIZE; ++i)
        w_diamond_choice->Append(GoldPiece::diamond_name(static_cast<GoldPiece::DIAMOND>(i)));
    w_diamond_choice->SetSelection(m_piece.m_diamond_type);
    make_narrow(w_diamond_choice, 95);
    mmToolTip(w_diamond_choice, _t("Leave it blank if there are no diamonds, or if you do not know it."));
    grid->Add(w_diamond_choice, g_flagsExpand);
    add_label(panel, grid, _t("Weight (Carat)"));
    w_diamond_ct = add_number(panel, grid, m_piece.m_diamond_ct, 3);
    make_narrow(w_diamond_ct, 95);
    add_label(panel, grid, _t("Cost"));
    w_diamond_text = add_amount(panel, grid, currency_n, m_piece.m_diamond_cost);
    make_narrow(w_diamond_text, 95);
    add_label(panel, grid, _t("Est. Diamond Recovery"));
    w_diamond_back = add_amount(panel, grid, currency_n, 0.0);
    // also 0; if it was not typed, updateBill() fills it in
    m_is_diamond_auto = !m_piece.m_has_diamond_recovery;
    if (!m_is_diamond_auto)
        w_diamond_back->SetValue(m_piece.m_diamond_recovery, currency_n);
    make_narrow(w_diamond_back, 95);
    mmToolTip(w_diamond_back,
        wxString::Format(
            _t("What you think the diamonds would bring if you sold them. It is a part of the estimated resale value, and of the value in all lists and totals. It is filled in as %d%% of the cost, which is set with the metal rates. You can change it; clear it to have it filled in again."),
            GoldPiece::recovery_percent(true)
        )
    );

    row_sizer->Add(new wxStaticLine(panel, wxID_ANY,
        wxDefaultPosition, wxDefaultSize, wxLI_VERTICAL
    ), wxSizerFlags().Expand().Border(wxALL, 5));
    column = new wxBoxSizer(wxVERTICAL);
    row_sizer->Add(column, wxSizerFlags(1).Expand());
    add_heading(panel, column, _t("Other Stone Details"));
    grid = add_fields(column, 0);
    add_label(panel, grid, _t("Stone Type"));
    w_stone_combo = add_combo(panel, grid, m_piece.m_stone_type, GoldPiece::stone_types());
    make_narrow(w_stone_combo, 95);
    mmToolTip(w_stone_combo, _t("Choose a type, or type a new one. It is then in the list the next time."));
    add_label(panel, grid, _t("Weight (Carat)"));
    w_stone_ct = add_number(panel, grid, m_piece.m_stone_ct, 3);
    make_narrow(w_stone_ct, 95);
    add_label(panel, grid, _t("Cost"));
    w_stone_text = add_amount(panel, grid, currency_n, m_piece.m_stone_cost);
    make_narrow(w_stone_text, 95);
    add_label(panel, grid, _t("Est. Stone Recovery"));
    w_stone_back = add_amount(panel, grid, currency_n, 0.0);
    m_is_stone_auto = !m_piece.m_has_stone_recovery;
    if (!m_is_stone_auto)
        w_stone_back->SetValue(m_piece.m_stone_recovery, currency_n);
    make_narrow(w_stone_back, 95);
    mmToolTip(w_stone_back,
        wxString::Format(
            _t("What you think the other stones would bring if you sold them. It is a part of the estimated resale value, and of the value in all lists and totals. It is filled in as %d%% of the cost, which is set with the metal rates. You can change it; clear it to have it filled in again."),
            GoldPiece::recovery_percent(false)
        )
    );
}

// All files of the item are in one list, of its bill and others.
void GoldPieceDialog::createNotesBox()
{
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_left_sizer, _t("Notes and Attachments"), content);
    add_heading(panel, content, _t("Notes"));
    w_notes_text = new wxTextCtrl(panel, wxID_ANY, m_asset_d.m_notes,
        wxDefaultPosition, FromDIP(wxSize(220, 60)), wxTE_MULTILINE
    );
    content->Add(w_notes_text, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));

    add_heading(panel, content, _t("Attachments"));
    wxBoxSizer* att_sizer = new wxBoxSizer(wxHORIZONTAL);
    content->Add(att_sizer, wxSizerFlags().Expand());
    w_att_list = new wxListCtrl(panel, wxID_ANY, wxDefaultPosition,
        FromDIP(wxSize(300, 85)), wxLC_REPORT | wxLC_SINGLE_SEL
    );
    w_att_list->InsertColumn(0, _t("Description"), wxLIST_FORMAT_LEFT, FromDIP(160));
    w_att_list->InsertColumn(1, _t("File"), wxLIST_FORMAT_LEFT, FromDIP(170));
    mmToolTip(w_att_list, _t("Double-click a file to open it."));
    att_sizer->Add(w_att_list, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxVERTICAL);
    att_sizer->Add(btn_sizer, wxSizerFlags().Border(wxRIGHT | wxBOTTOM, 5));
    const wxSizerFlags btn_flags = wxSizerFlags().Expand().Border(wxBOTTOM, 3);
    wxButton* att_btn = new wxButton(panel, wxID_ANY, _tu("Attachments…"));
    att_btn->SetBitmap(mmImage::bitmapBundle(mmImage::png::CLIP, mmImage::bitmapButtonSize));
    mmToolTip(att_btn, _t("Add, rename or delete files of this item, e.g., its bill, a certificate or a photo"));
    btn_sizer->Add(att_btn, btn_flags);
    w_att_open_btn = new wxButton(panel, wxID_ANY, _t("Open"));
    mmToolTip(w_att_open_btn, _t("Open the selected file"));
    btn_sizer->Add(w_att_open_btn, btn_flags);

    att_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onAttachments(); });
    w_att_open_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onOpenAttachment(); });
    w_att_list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) { onOpenAttachment(); });
    w_att_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) {
        w_att_open_btn->Enable(true);
    });
    w_att_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) {
        w_att_open_btn->Enable(false);
    });
    showAttachments();
}

void GoldPieceDialog::createBillBox()
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const bool is_minted = m_piece.m_is_minted;
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_right_sizer, "4.  " + wxString(is_minted
        ? _t("Bill for the Charges") : _t("Purchase Cost Calculation")
    ), content);
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    content->Add(row_sizer, wxSizerFlags().Expand());

    // what is typed
    wxFlexGridSizer* grid = add_fields(row_sizer, 1);
    if (!is_minted) {
        add_label(panel, grid, _t("Rate per Gram"));
        w_rate_text = add_amount(panel, grid, currency_n, m_piece.m_rate);
        make_narrow(w_rate_text, 110);
        mmToolTip(w_rate_text, _t("The rate on the bill for 1 gram, for the purity of this piece and not for the pure metal"));
    }
    add_label(panel, grid, _t("Making Charges"));
    w_making_text = add_amount(panel, grid, currency_n, m_piece.m_making);
    make_narrow(w_making_text, 110);
    add_label(panel, grid, _t("Extra Charges"));
    w_extra_text = add_amount(panel, grid, currency_n, m_piece.m_extra);
    make_narrow(w_extra_text, 110);
    mmToolTip(w_extra_text, is_minted
        ? _t("Delivery, hallmark and other charges") : _t("Hallmark and other charges")
    );
    add_label(panel, grid, _t("Discount"));
    w_discount_text = add_amount(panel, grid, currency_n, m_piece.m_discount);
    make_narrow(w_discount_text, 110);
    add_label(panel, grid, _t("GST %"));
    w_gst_text = add_number(panel, grid, m_piece.m_gst, 2);
    make_narrow(w_gst_text, 110);
    add_label(panel, grid, _t("Round Off"));
    w_round_text = add_amount(panel, grid, currency_n, 0.0);
    // also 0, which is not the same as blank
    if (m_piece.m_has_bill_round && m_piece.m_total <= 0)
        w_round_text->SetValue(m_piece.m_bill_round, currency_n);
    make_narrow(w_round_text, 110);
    mmToolTip(w_round_text, _t("Leave it blank to round the bill up to the next whole amount; that round off is shown in gray. Or enter the round off of the bill, with a minus if it makes the bill less. It takes the place of a typed total."));
    add_label(panel, grid, _t("Bill Total or Cost"));
    w_total_text = add_amount(panel, grid, currency_n, m_piece.m_total);
    make_narrow(w_total_text, 110);
    mmToolTip(w_total_text, _t("You can enter only this amount, if you do not have the details of the bill. With the details, leave it blank to work it out. If you enter it, it takes the place of a typed round off."));

    // what is worked out
    row_sizer->Add(new wxStaticLine(panel, wxID_ANY,
        wxDefaultPosition, wxDefaultSize, wxLI_VERTICAL
    ), wxSizerFlags().Expand().Border(wxALL, 5));
    wxBoxSizer* sum_sizer = new wxBoxSizer(wxVERTICAL);
    row_sizer->Add(sum_sizer, wxSizerFlags(1).Expand());
    grid = add_fields(sum_sizer, 0);
    if (!is_minted)
        w_gold_label = add_amount_row(panel, grid, _t("Metal Cost"));
    w_diamond_label  = add_amount_row(panel, grid, _t("Diamond Cost"));
    w_stone_label    = add_amount_row(panel, grid, _t("Other Stone Cost"));
    w_making_label   = add_amount_row(panel, grid, _t("Making Charges"));
    w_extra_label    = add_amount_row(panel, grid, _t("Extra Charges"));
    w_subtotal_label = add_amount_row(panel, grid, _t("Subtotal"), true);
    w_discount_label = add_amount_row(panel, grid, _t("Discount"));
    w_taxable_label  = add_amount_row(panel, grid, _t("Taxable Amount"));
    w_gst_label      = add_amount_row(panel, grid, gst_name(100.0), false, &w_gst_name);
    // the widest text; a change of the percent does not move the fields
    w_gst_name->SetMinSize(w_gst_name->GetBestSize());
    w_round_label    = add_amount_row(panel, grid, _t("Round Off"));
    mmToolTip(w_round_label,
        _t("The difference to the bill total. What the shop did not ask for when you paid is another round off: add it with the payments.")
    );
    wxPanel* sum_panel = nullptr;
    w_final_label = add_sum_row(panel, sum_sizer, _t("Final Bill Amount"), sum_panel);
    m_colour_a.push_back({ sum_panel, wxColour(187, 214, 255) });
}

void GoldPieceDialog::createPaymentBox()
{
    wxSizer* content = nullptr;
    wxPanel* box_panel = add_section(w_body, m_right_sizer,
        "5.  " + wxString(_t("Payment Details")), content
    );
    w_no_pay_label = new wxStaticText(box_panel, wxID_STATIC, _t("Nothing is paid for a gift that you received."));
    mmToolTip(w_no_pay_label,
        _t("The gain or loss of a gift is counted from its value on the day you received it: the bill, or else the metal with the rate of that day and the cost of the stones.")
    );
    content->Add(w_no_pay_label, g_flagsV);

    w_pay_panel = new wxPanel(box_panel, wxID_STATIC);
    content->Add(w_pay_panel, wxSizerFlags().Expand());
    wxBoxSizer* pay_sizer = new wxBoxSizer(wxVERTICAL);
    w_pay_panel->SetSizer(pay_sizer);

    // the payments, with their buttons
    add_heading(w_pay_panel, pay_sizer, _t("Payment History"));
    wxBoxSizer* list_sizer = new wxBoxSizer(wxHORIZONTAL);
    pay_sizer->Add(list_sizer, wxSizerFlags().Expand());
    w_payment_list = new wxListCtrl(w_pay_panel, wxID_ANY, wxDefaultPosition,
        FromDIP(wxSize(410, 95)), wxLC_REPORT | wxLC_SINGLE_SEL
    );
    w_payment_list->InsertColumn(0, _t("Date"), wxLIST_FORMAT_LEFT, FromDIP(80));
    w_payment_list->InsertColumn(1, _t("Paid From"), wxLIST_FORMAT_LEFT, FromDIP(130));
    w_payment_list->InsertColumn(2, _t("Mode"), wxLIST_FORMAT_LEFT, FromDIP(85));
    w_payment_list->InsertColumn(3, _t("Amount"), wxLIST_FORMAT_RIGHT, FromDIP(90));
    list_sizer->Add(w_payment_list, wxSizerFlags(1).Expand().Border(wxALL, 5));
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxVERTICAL);
    list_sizer->Add(btn_sizer, wxSizerFlags().Border(wxTOP | wxBOTTOM | wxRIGHT, 5));
    const wxSizerFlags btn_flags = wxSizerFlags().Expand().Border(wxBOTTOM, 3);
    w_add_btn = new wxButton(w_pay_panel, wxID_ANY, _tu("&Add…"));
    mmToolTip(w_add_btn, _t("Add a payment from an account, a gold savings plan, or exchanged or returned jewellery, or add a round off. To pay with old jewellery, first mark it in your list as exchanged or returned."));
    btn_sizer->Add(w_add_btn, btn_flags);
    w_change_btn = new wxButton(w_pay_panel, wxID_ANY, _tu("&Edit…"));
    mmToolTip(w_change_btn, _t("Change the selected payment"));
    btn_sizer->Add(w_change_btn, btn_flags);
    w_remove_btn = new wxButton(w_pay_panel, wxID_ANY, _t("&Remove"));
    mmToolTip(w_remove_btn, _t("Remove the selected payment, also from its account"));
    btn_sizer->Add(w_remove_btn, btn_flags);

    // the sums
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    pay_sizer->Add(row_sizer, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT, 5));
    wxBoxSizer* sum_sizer = new wxBoxSizer(wxVERTICAL);
    row_sizer->Add(sum_sizer, wxSizerFlags(1).Expand());
    wxFlexGridSizer* grid = add_fields(sum_sizer, 0);
    w_total_label  = add_amount_row(w_pay_panel, grid, _t("Final Bill Amount"));
    w_credit_label = add_amount_row(w_pay_panel, grid, _t("Exchange Credit"));
    mmToolTip(w_credit_label, _t("The old jewellery, and the payments with exchanged or returned jewellery"));
    w_net_label    = add_amount_row(w_pay_panel, grid, _t("Net Amount Payable"), true);
    w_paid_label   = add_amount_row(w_pay_panel, grid, _t("Total Paid"));
    mmToolTip(w_paid_label, _t("The payments from accounts and plans, the round off, and what is marked as paid"));
    wxPanel* left_panel = nullptr;
    w_left_label = add_sum_row(w_pay_panel, sum_sizer, _t("Balance Due"), left_panel);
    mmToolTip(w_left_label, _t("It is taken off your total financial worth until you add the payment here."));
    m_colour_a.push_back({ left_panel, wxColour(187, 214, 255) });

    // beside them
    wxBoxSizer* status_sizer = new wxBoxSizer(wxVERTICAL);
    row_sizer->Add(status_sizer, wxSizerFlags().CentreVertical().Border(wxLEFT, 10));
    add_heading(w_pay_panel, status_sizer, _t("Payment Status"));
    w_status_panel = new wxPanel(w_pay_panel, wxID_STATIC);
    status_sizer->Add(w_status_panel, wxSizerFlags().Expand().Border(wxALL, 5));
    wxBoxSizer* badge_sizer = new wxBoxSizer(wxVERTICAL);
    w_status_panel->SetSizer(badge_sizer);
    w_status_label = new wxStaticText(w_status_panel, wxID_STATIC, "-",
        wxDefaultPosition, FromDIP(wxSize(120, -1)),
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE
    );
    badge_sizer->Add(w_status_label, wxSizerFlags().Expand().Border(wxALL, 5));
    w_exchange_panel = new wxPanel(w_pay_panel, wxID_STATIC);
    status_sizer->Add(w_exchange_panel, wxSizerFlags().Expand().Border(wxALL, 5));
    wxBoxSizer* exchange_sizer = new wxBoxSizer(wxVERTICAL);
    w_exchange_panel->SetSizer(exchange_sizer);
    exchange_sizer->Add(new wxStaticText(w_exchange_panel, wxID_STATIC, _t("Exchange Used"),
        wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE_HORIZONTAL
    ), wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, 5));
    w_exchange_label = new wxStaticText(w_exchange_panel, wxID_STATIC, "",
        wxDefaultPosition, FromDIP(wxSize(120, -1)),
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE
    );
    w_exchange_label->SetFont(GetFont().Bold());
    exchange_sizer->Add(w_exchange_label, wxSizerFlags().Expand().Border(wxALL, 5));
    mmToolTip(w_exchange_panel, _t("Old jewellery pays a part of this bill. See the payments with the mode Exchange."));
    m_colour_a.push_back({ w_exchange_panel, wxColour(227, 216, 252) });
    w_exchange_panel->Hide();
    w_outside_check = new wxCheckBox(w_pay_panel, wxID_ANY, _t("Mark as Paid"));
    w_outside_check->SetValue(m_piece.m_is_paid_outside);
    mmToolTip(w_outside_check,
        _t("Tick it if you paid this before you kept records here. No account changes.")
    );
    status_sizer->Add(w_outside_check, g_flagsV);
}

void GoldPieceDialog::createValueBox()
{
    wxSizer* content = nullptr;
    wxPanel* panel = add_section(w_body, m_right_sizer,
        "6.  " + wxString(_t("Current Financial Value")), content
    );
    // the lines that add up to the resale value
    wxFlexGridSizer* grid = add_fields(content, 0);
    w_rate_label = add_amount_row(panel, grid, _t("Current Rate per Gram"));
    mmToolTip(w_rate_label,
        _t("Today's rate for the purity of this item. It comes from the rates of the pure metals; change them with the button on the Jewellery page.")
    );
    w_metal_label = add_amount_row(panel, grid, _t("Current Metal Value"));
    w_back_label  = add_amount_row(panel, grid, _t("Est. Diamond Recovery"));
    mmToolTip(w_back_label, _t("It is entered with the details of the diamonds."));
    w_stone_back_label = add_amount_row(panel, grid, _t("Est. Stone Recovery"));
    mmToolTip(w_stone_back_label, _t("It is entered with the details of the other stones."));
    wxPanel* sum_panel = nullptr;
    // what is not owned any more has the amount that was received
    const bool is_out = m_piece.is_out();
    const bool is_realized = is_out && !m_piece.m_given;
    w_value_label = add_sum_row(panel, content,
        !is_out                ? _t("Estimated Resale Value") :
        m_piece.m_given        ? _t("Value When Given") :
        m_piece.m_is_returned  ? _t("Refund") :
        m_piece.is_exchanged() ? _t("Exchange Value") : _t("Amount Received"),
        sum_panel
    );
    m_colour_a.push_back({ sum_panel, wxColour(217, 247, 208) });
    if (!is_out)
        mmToolTip(w_value_label,
            _t("The metal value and the estimated recovery of the diamonds and other stones. The lists and the totals use it too.")
        );
    grid = add_fields(content, 0);
    w_gain_label = add_amount_row(panel, grid,
        is_realized ? _t("Realized Gain / Loss") : _t("Unrealized Gain / Loss"), true
    );
    mmToolTip(w_gain_label, m_piece.m_is_returned
        ? _t("The refund, less what you have paid")
        : _t("The amount above, less the cost. For a gift that you received, the cost is its value on that day.")
    );
    w_return_label = add_amount_row(panel, grid, _t("Estimated Return (%)"), true);
    mmToolTip(w_return_label, _t("The gain or loss as a percentage of the cost"));
}

// The piece as it is typed now. The fields that do not exist are blank.
GoldPiece GoldPieceDialog::typedPiece() const
{
    GoldPiece piece = m_piece;
    const int purity_i = w_purity_choice->GetSelection();
    // an asset added before may have no details yet
    const double purity  = (purity_i >= 0) ? Metal::purities(metal())[purity_i] : 0.0;
    piece.m_qty          = std::max(w_qty_spin->GetValue(), 1);
    piece.m_metal        = metal();
    piece.m_karat        = (piece.m_metal == Metal::GOLD) ? purity : 0.0;
    piece.m_fineness     = (piece.m_metal == Metal::GOLD) ? 0.0 : purity;
    piece.m_weight       = (purity > 0) ? live(w_weight_text) : 0.0;
    piece.m_gross        = live(w_gross_text);
    piece.m_category     = clean(w_category_combo);
    piece.m_owner        = clean(w_owner_combo);
    piece.m_kept_at      = clean(w_kept_combo);
    piece.m_is_gift      = is_gift();
    piece.m_shop         = clean(w_shop_combo);
    piece.m_bill_no      = clean(w_bill_no_text);
    piece.m_billing_name = clean(w_billing_combo);
    piece.m_rate         = live(w_rate_text);
    piece.m_diamond_ct   = live(w_diamond_ct);
    piece.m_diamond_cost = live(w_diamond_text);
    piece.m_stone_type   = clean(w_stone_combo);
    piece.m_stone_ct     = live(w_stone_ct);
    piece.m_stone_cost   = live(w_stone_text);
    piece.m_diamond_type = static_cast<GoldPiece::DIAMOND>(
        std::max(w_diamond_choice->GetSelection(), 0)
    );
    piece.m_has_diamond_recovery = !m_is_diamond_auto;
    piece.m_diamond_recovery     = m_is_diamond_auto ? 0.0 : live(w_diamond_back);
    piece.m_has_stone_recovery   = !m_is_stone_auto;
    piece.m_stone_recovery       = m_is_stone_auto ? 0.0 : live(w_stone_back);
    piece.m_making       = live(w_making_text);
    piece.m_extra        = live(w_extra_text);
    piece.m_discount     = std::abs(live(w_discount_text));
    piece.m_gst          = live(w_gst_text);
    // from an earlier version; it is lost when there is a rate, see priceToStones()
    if (piece.m_rate > 0)
        piece.m_price    = 0.0;
    piece.m_total        = live(w_total_text);
    piece.m_has_bill_round = !clean(w_round_text).empty();
    piece.m_bill_round   = live(w_round_text);
    piece.m_is_paid_outside = !piece.m_is_gift && w_outside_check->GetValue();
    piece.m_gift_from     = is_gift() ? clean(w_from_combo) : wxString("");
    piece.m_gift_occasion = is_gift() ? clean(w_gift_occasion) : wxString("");
    // these are only kept, see received_value()
    piece.m_gift_gold     = is_gift() ? m_piece.m_gift_gold : 0.0;
    piece.m_gift_value    = is_gift() ? m_piece.m_gift_value : 0.0;
    if (w_out_panel) {
        piece.m_given_to       = clean(w_out_to_combo);
        piece.m_given_occasion = clean(w_out_occasion);
        piece.m_out_date       = mmDate(w_out_date_picker->GetValue()).isoDate();
    }
    piece.m_to_give = (m_how == HOW_GIVE);
    if (piece.m_to_give) {
        piece.m_given_to       = clean(w_given_to_combo);
        piece.m_given_occasion = clean(w_give_occasion);
    }
    else if (m_piece.m_to_give) {
        piece.m_given_to       = "";
        piece.m_given_occasion = "";
        piece.m_give_trx_a.clear();
    }
    piece.m_melt_a.clear();
    piece.m_old_gold       = 0.0;
    piece.m_round_off      = 0.0;
    piece.m_round_off_date = "";
    for (const GoldPayment& payment : m_payment_a) {
        if (payment.kind == GoldPayment::ROUND_OFF && !piece.m_is_gift) {
            piece.m_round_off      = payment.amount;
            piece.m_round_off_date = payment.date.isoDate();
        }
        if (payment.kind == GoldPayment::OLD_JEWELLERY && !piece.m_is_gift)
            piece.m_old_gold += payment.amount;
        if (payment.kind == GoldPayment::MELTED)
            piece.m_melt_a.push_back({
                payment.source_id, payment.amount, payment.date.isoDate()
            });
    }
    return piece;
}

double GoldPieceDialog::left(const GoldPiece& piece, const GoldPiece::Bill& b) const
{
    GoldPiece::Linked l;
    for (const GoldPayment& payment : m_payment_a) {
        // the others are in the piece
        if (payment.has_entry())
            l.paid += payment.amount;
    }
    return piece.left(b, l);
}

// Work out the bill and what is left to pay.
void GoldPieceDialog::updateBill()
{
    const mmDate date = mmDate(w_date_picker->GetValue());
    for (GoldPayment& payment : m_payment_a) {
        if (payment.is_date_auto)
            payment.date = date;
    }
    GoldPiece piece = typedPiece();
    const GoldPiece::Bill b = piece.bill();
    // the payment that was suggested takes what is left
    for (size_t i = 0; i < m_payment_a.size(); ++i) {
        GoldPayment& payment = m_payment_a[i];
        if (!payment.is_auto)
            continue;
        payment.amount = 0.0;
        const double most = std::max(
            available(payment.kind, payment.source_id, static_cast<int>(i)), 0.0
        );
        payment.amount = std::round(100.0 * (
            b.is_known ? std::clamp(left(piece, b), 0.0, most) : most
        )) / 100.0;
    }

    // the recovery of the stones, if it was not typed
    const std::pair<double, double> stone_cost = piece.stone_costs(b);
    auto fill = [](mmTextCtrl* text, double cost, double value) {
        const wxString filled = (cost > 0) ? CurrencyModel::instance().toString(value,
            CurrencyModel::instance().get_base_data_n()
        ) : wxString("");
        // not while the user is about to type an amount
        if (!text->HasFocus() && text->GetValue() != filled)
            text->ChangeValue(filled);
    };
    if (m_is_diamond_auto)
        fill(w_diamond_back, stone_cost.first, piece.diamond_recovery(b));
    if (m_is_stone_auto)
        fill(w_stone_back, stone_cost.second, piece.stone_recovery(b));

    // not -0.00
    const double round_off = std::round(100.0 * b.round_off) / 100.0 + 0.0;
    if (!piece.m_has_bill_round) {
        const wxString hint = (b.has_parts && b.is_known)
            ? CurrencyModel::instance().toString(round_off, CurrencyModel::instance().get_base_data_n())
            : wxString("");
        if (hint != m_round_hint) {
            m_round_hint = hint;
            w_round_text->SetHint(hint);
        }
    }
    // there is nothing to round if only the total is known
    w_round_text->Enable(b.has_parts || piece.m_has_bill_round || w_round_text->HasFocus());
    set_result(w_gst_name, gst_name(piece.m_gst));

    show_result(w_gold_label,     b.has_parts && b.gold > 0, b.gold);
    show_result(w_diamond_label,  piece.m_diamond_cost > 0, piece.m_diamond_cost);
    show_result(w_stone_label,    piece.m_stone_cost > 0, piece.m_stone_cost);
    show_result(w_making_label,   piece.m_making > 0, piece.m_making);
    show_result(w_extra_label,    piece.m_extra > 0, piece.m_extra);
    show_result(w_subtotal_label, b.has_parts, b.subtotal);
    show_result(w_discount_label, b.discount > 0, b.discount);
    show_result(w_taxable_label,  b.has_parts, b.taxable);
    show_result(w_gst_label,      b.has_parts, b.gst);
    show_result(w_round_label,    b.has_parts && b.is_known, round_off);
    show_result(w_final_label,    b.is_known, b.total);
    show_result(w_total_label,    b.is_known, b.total);

    // also the old jewellery
    double paid = 0.0;
    for (const GoldPayment& payment : m_payment_a)
        paid += payment.amount;
    const bool has_left = !piece.m_is_gift && b.is_known;
    // the rest was not paid from an account
    if (has_left && piece.m_is_paid_outside)
        paid = std::max(paid, b.total);
    // the exchange is a part of what was paid, but it has a row of its own
    const double credit = exchangeCredit(piece);
    if (credit > 0)
        show_result(w_exchange_label, true, credit);
    if (w_exchange_panel->IsShown() != (credit > 0)) {
        w_exchange_panel->Show(credit > 0);
        layout_body(w_body);
    }
    show_result(w_credit_label, !piece.m_is_gift, credit);
    show_result(w_net_label, has_left, b.total - credit);
    show_result(w_paid_label, !piece.m_is_gift, paid - credit);
    show_result(w_left_label, has_left, b.total - paid);
    updateStatus(has_left, paid, b.total - paid);

    showPayments();
    updateValue(piece, b);
}

void GoldPieceDialog::updateStatus(bool is_known, double paid, double left)
{
    wxString text = "-";
    wxColour colour(220, 220, 220);
    if (is_known && left <= -1.0 + s_cent) {
        text = _t("Paid Too Much");
        colour = wxColour(255, 205, 200);
    }
    // less than 1 is only a different rounding, as in GoldPiece::unpaid()
    else if (is_known && left < 1.0 - s_cent) {
        text = _t("Paid");
        colour = wxColour(200, 240, 200);
    }
    else if (is_known && paid >= s_cent) {
        text = _t("Partially Paid");
        colour = wxColour(255, 226, 160);
    }
    else if (is_known) {
        text = _t("Not Paid");
        colour = wxColour(255, 205, 200);
    }
    if (w_status_label->GetLabelText() != text)
        w_status_label->SetLabelText(text);
    if (w_status_panel->GetBackgroundColour() != colour)
        colour_panel(w_status_panel, colour);
}

double GoldPieceDialog::digitalCost() const
{
    if (m_mode != MODE_MINT)
        return m_piece.m_is_minted ? GoldPiece::linked(m_asset_d).digital : 0.0;
    // the same as in saveMint()
    DigitalGold gold;
    gold.m_account_id = chosen_id(w_gold_choice, m_gold_id_a);
    if (!gold.account_n())
        return 0.0;
    const DigitalGold::Held now = gold.held();
    return (now.grams > 0)
        ? std::round(now.cost * std::min(live(w_grams_text) / now.grams, 1.0) * 100.0) / 100.0
        : 0.0;
}

void GoldPieceDialog::updateValue(const GoldPiece& piece, const GoldPiece::Bill& b)
{
    const double rate = piece.rate_on(mmDate::today());
    GoldPiece gram = piece;
    gram.m_weight = 1.0;
    const double gram_rate = gram.metal_value(rate);
    const double metal_value = piece.metal_value(rate);
    const bool has_metal = piece.pure_grams() > 0;
    show_result(w_rate_label, gram_rate > 0, gram_rate);
    const double diamonds = piece.diamond_recovery(b);
    const double stones   = piece.stone_recovery(b);
    // these do not add up to what was received
    const bool is_out = piece.is_out();
    show_result(w_metal_label, !is_out && has_metal && rate > 0, metal_value);
    show_result(w_back_label, !is_out && (diamonds > 0 || piece.m_diamond_cost > 0), diamonds);
    show_result(w_stone_back_label, !is_out && (stones > 0 || piece.m_stone_cost > 0), stones);

    // what it did cost, as in GoldPiece::cost()
    double cost = digitalCost();
    if (piece.m_is_gift)
        cost = piece.received_value(b, mmDate(w_date_picker->GetValue()));
    else if (b.is_known)
        cost += b.total - piece.m_round_off;
    else {
        for (const GoldPayment& payment : m_payment_a) {
            if (payment.kind != GoldPayment::ROUND_OFF)
                cost += payment.amount;
        }
    }
    const bool has_cost = cost > 0;
    // The value and the gain are the same as in GoldPiece::figures().
    double value = metal_value + diamonds + stones;
    // without a rate of its metal, nothing can be said
    bool is_known = has_metal ? rate > 0 : (b.stones > 0 || diamonds + stones > 0);
    if (is_out) {
        value    = piece.m_given ? piece.given_value(b) : m_received;
        is_known = !piece.m_given || value > 0;
    }
    // for a returned piece, only what was paid
    if (piece.m_is_returned && !piece.m_is_gift) {
        const mmDate today = mmDate::today();
        GoldPiece::Linked now;
        for (const GoldPayment& payment : m_payment_a) {
            if (payment.has_entry() && payment.date <= today)
                now.paid += payment.amount;
        }
        const double outside = (b.is_known && piece.m_is_paid_outside)
            ? std::max(piece.left(b, now, today), 0.0) : 0.0;
        cost = std::max(cost - piece.unpaid(b, now, today, outside), 0.0);
    }
    if (!is_out && has_metal && rate <= 0)
        set_result(w_value_label, _t("No rate yet"));
    else
        show_result(w_value_label, is_known, value);

    const bool has_gain = is_known && has_cost && !piece.is_given();
    const double gain = has_gain ? value - cost : 0.0;
    // as in the list, the sign of a gain is shown
    const wxString plus = (gain >= s_cent) ? "+" : "";
    set_result(w_gain_label, has_gain
        ? plus + CurrencyModel::instance().toCurrency(gain) : wxString("-")
    );
    set_result(w_return_label, has_gain && cost > 0
        ? plus + wxString::Format("%.2f%%", gain / cost * 100.0) : wxString("-")
    );
    const wxColour colour =
        (gain >= s_cent)  ? mmImage::themeMetaColour(mmImage::COLOR_REPORT_CREDIT) :
        (gain <= -s_cent) ? mmImage::themeMetaColour(mmImage::COLOR_REPORT_DEBIT) :
                            w_rate_label->GetForegroundColour();
    for (wxStaticText* label : { w_gain_label, w_return_label }) {
        label->SetForegroundColour(colour);
        label->Refresh();
    }
}

double GoldPieceDialog::sum(
    const std::vector<GoldPayment>& payment_a, GoldPayment::KIND kind, int64 source_id
) {
    double amount = 0.0;
    for (const GoldPayment& payment : payment_a) {
        if (payment.is_from(kind, source_id))
            amount += payment.amount;
    }
    return amount;
}

double GoldPieceDialog::available(GoldPayment::KIND kind, int64 source_id, int without) const
{
    double amount = 0.0;
    if (kind == GoldPayment::MELTED)
        amount = GoldPiece::find(source_id).melted_left();
    else {
        GoldPlan plan;
        if (kind == GoldPayment::PLAN && GoldPlan::find(source_id, plan))
            amount = plan.state().balance;
    }
    // what was saved for this piece is taken off already
    amount += sum(m_old_payment_a, kind, source_id) - sum(m_payment_a, kind, source_id);
    if (without >= 0 && m_payment_a[without].is_from(kind, source_id))
        amount += m_payment_a[without].amount;
    return amount;
}

// What can be chosen for a payment; also what it has now.
std::vector<GoldSourceA> GoldPieceDialog::sources(int without) const
{
    const int64 base_id = CurrencyModel::instance().get_base_data_n()->m_id;
    std::vector<GoldSourceA> source_aa(GoldPayment::KIND_SIZE);
    for (const AccountData& account_d : AccountModel::instance().find_data_a(
        TableClause::ORDERBY(AccountCol::NAME_ACCOUNTNAME)
    )) {
        const bool is_now = without >= 0 &&
            m_payment_a[without].is_from(GoldPayment::ACCOUNT, account_d.m_id);
        if (!is_now && !can_be_from(account_d, base_id))
            continue;
        source_aa[GoldPayment::ACCOUNT].push_back({ account_d.m_id, account_d.m_name, 0.0 });
    }
    for (const GoldPlan& plan : GoldPlan::find_all()) {
        const AccountData account_d = *plan.account_n();
        // a plan that was used up by this piece can be used again
        const bool is_old = sum(m_old_payment_a, GoldPayment::PLAN, account_d.m_id) > 0;
        if (account_d.m_currency_id != base_id || (account_d.is_closed() && !is_old))
            continue;
        source_aa[GoldPayment::PLAN].push_back({
            account_d.m_id, account_d.m_name,
            std::max(available(GoldPayment::PLAN, account_d.m_id, without), 0.0)
        });
    }
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        if (asset_d.m_id == m_asset_d.m_id || !GoldPiece::find(asset_d.m_id).m_is_melted)
            continue;
        // a piece cannot pay for what has paid for it
        if (GoldPiece::is_paid_with(asset_d.m_id, m_asset_d.m_id))
            continue;
        const double most = available(GoldPayment::MELTED, asset_d.m_id, without);
        if (most >= s_cent)
            source_aa[GoldPayment::MELTED].push_back({ asset_d.m_id, asset_d.m_name, most });
    }
    // once for a bill
    const bool is_now = without >= 0 && m_payment_a[without].kind == GoldPayment::ROUND_OFF;
    const bool has_round_off = std::any_of(m_payment_a.begin(), m_payment_a.end(),
        [](const GoldPayment& payment) { return payment.kind == GoldPayment::ROUND_OFF; }
    );
    if (is_now || (!has_round_off && typedPiece().bill().is_known))
        source_aa[GoldPayment::ROUND_OFF].push_back({ int64(0), _t("Round Off"), 0.0 });
    return source_aa;
}

int GoldPieceDialog::selectedPayment() const
{
    const long i = w_payment_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return (i >= 0 && i < static_cast<long>(m_payment_a.size())) ? static_cast<int>(i) : -1;
}

void GoldPieceDialog::showPayments()
{
    while (w_payment_list->GetItemCount() > static_cast<int>(m_payment_a.size()))
        w_payment_list->DeleteItem(w_payment_list->GetItemCount() - 1);
    for (size_t i = 0; i < m_payment_a.size(); ++i) {
        const GoldPayment& payment = m_payment_a[i];
        const long row = static_cast<long>(i);
        const wxString text_a[] = {
            mmGetDateForDisplay(payment.date.isoDate()),
            payment.source_name(),
            payment.mode_name(),
            CurrencyModel::instance().toCurrency(payment.amount)
        };
        if (row >= w_payment_list->GetItemCount())
            w_payment_list->InsertItem(row, text_a[0]);
        for (int col = 0; col < 4; ++col) {
            // this is called while the user is typing
            if (w_payment_list->GetItemText(row, col) != text_a[col])
                w_payment_list->SetItem(row, col, text_a[col]);
        }
    }
    updateButtons();
}

void GoldPieceDialog::updateButtons()
{
    const bool is_bought = !is_gift();
    const int i = selectedPayment();
    const bool has_payment = i >= 0;
    w_payment_list->Enable(is_bought);
    w_add_btn->Enable(is_bought);
    w_change_btn->Enable(is_bought && has_payment &&
        m_payment_a[i].kind != GoldPayment::OLD_JEWELLERY
    );
    w_remove_btn->Enable(is_bought && has_payment);
}

double GoldPieceDialog::exchangeCredit(const GoldPiece& piece) const
{
    if (piece.m_is_gift)
        return 0.0;
    double credit = piece.m_old_gold;
    for (const GoldPayment& payment : m_payment_a) {
        if (payment.kind == GoldPayment::MELTED)
            credit += payment.amount;
    }
    return credit;
}

void GoldPieceDialog::onAddPayment()
{
    const GoldPiece piece = typedPiece();
    const GoldPiece::Bill b = piece.bill();
    GoldPayment payment;
    payment.date = mmDate(w_date_picker->GetValue());
    const auto source_aa = sources(-1);
    if (std::all_of(source_aa.begin(), source_aa.end(), [](const GoldSourceA& source_a) {
        return source_a.empty();
    }))
        return warn(this, _t("There is no open account in your base currency."));

    GoldPaymentDialog dlg(this, payment, true, source_aa, b.is_known, left(piece, b));
    if (dlg.ShowModal() != wxID_OK)
        return;
    const bool is_date_auto = (dlg.payment().date == payment.date);
    payment = dlg.payment();
    payment.is_date_auto = is_date_auto;
    m_payment_a.push_back(payment);
    updateBill();
}

void GoldPieceDialog::onChangePayment()
{
    const int i = selectedPayment();
    if (i < 0)
        return;
    const GoldPayment old = m_payment_a[i];
    if (old.kind == GoldPayment::OLD_JEWELLERY)
        return warn(this, _t("This is old jewellery that is not in your list. It can only be removed."));
    if (old.is_foreign)
        return warn(this, _t("This account has another currency. Change the payment in the account."));
    const GoldPiece piece = typedPiece();
    const GoldPiece::Bill b = piece.bill();
    GoldPaymentDialog dlg(this, old, false, sources(i), b.is_known, left(piece, b) + old.amount);
    if (dlg.ShowModal() != wxID_OK)
        return;
    GoldPayment payment = dlg.payment();
    if (old.trx_id > 0 && std::abs(payment.amount - old.amount) >= s_cent &&
        !TrxModel::instance().find_id_tp_a(old.trx_id).empty()
    )
        return warn(this, _t("This payment is split into several categories. Change its amount in the account."));
    payment.is_date_auto = old.is_date_auto && payment.date == old.date;
    m_payment_a[i] = payment;
    updateBill();
}

void GoldPieceDialog::onRemovePayment()
{
    const int i = selectedPayment();
    if (i < 0)
        return;
    if (m_payment_a[i].kind == GoldPayment::OLD_JEWELLERY && !confirm(this,
        _t("This is old jewellery that is not in your list. If you remove it, it cannot be added again.")
    ))
        return;
    m_payment_a.erase(m_payment_a.begin() + i);
    updateBill();
}

// The payment as it was saved, or null if it is new.
const GoldPayment* GoldPieceDialog::old_n(const GoldPayment& payment) const
{
    for (const GoldPayment& old : m_old_payment_a) {
        if (payment.trx_id > 0 ? old.trx_id == payment.trx_id : old.is_same(payment))
            return &old;
    }
    return nullptr;
}

bool GoldPieceDialog::checkBill(const GoldPiece& piece)
{
    if (piece.purity() > 0 && piece.m_weight < s_gram) {
        warn(this, _t("Enter the net weight."));
        return false;
    }
    if (piece.m_gross > 0 && piece.m_weight > piece.m_gross + s_gram) {
        warn(this, _t("The net weight is more than the gross weight."));
        return false;
    }
    if (piece.m_gst > 100) {
        warn(this, _t("The GST is more than 100%."));
        return false;
    }
    const GoldPiece::Bill b = piece.bill();
    if (b.has_parts && b.taxable < 0) {
        warn(this, _t("The discount is more than the bill."));
        return false;
    }
    if (piece.m_has_bill_round && !b.is_known) {
        warn(this, _t("There is a round off, but no bill amount to round. Enter the details of the bill, or clear the round off."));
        return false;
    }
    return true;
}

// Check the payments that are new, changed or removed. The others stay as they
// are, also if they would not be allowed now.
bool GoldPieceDialog::checkPayments(const mmDate& date)
{
    std::map<int64, double> account_m;  // what an account pays more than before
    std::map<int64, double> plan_m;
    std::map<int64, std::vector<int64>> plan_old_m;
    std::map<int64, std::vector<std::pair<mmDate, double>>> plan_new_m;

    // The entries become expenses, or they are no expenses any more.
    const bool is_converted = m_mode == MODE_EDIT &&
        (m_how == HOW_GIVE) != m_piece.m_to_give;
    for (const GoldPayment& old : m_old_payment_a) {
        const AccountData* account_n = (is_converted && old.trx_id > 0)
            ? AccountModel::instance().get_idN_data_n(old.source_id) : nullptr;
        if (account_n && account_n->is_locked_for(old.date)) {
            warn(this, wxString::Format(
                _t("The payment from the account \"%s\" must be changed too, but the account is locked for its date."),
                account_n->m_name
            ));
            return false;
        }
    }
    for (const GoldPayment& old : m_old_payment_a) {
        const bool is_kept = std::any_of(m_payment_a.begin(), m_payment_a.end(),
            [&old](const GoldPayment& payment) { return payment.is_same(old); }
        );
        if (is_kept || !old.has_entry())
            continue;
        const AccountData account_d = *AccountModel::instance().get_idN_data_n(old.source_id);
        if (account_d.is_locked_for(old.date)) {
            warn(this, wxString::Format(
                _t("The account \"%s\" is locked for this date."), account_d.m_name
            ));
            return false;
        }
        if (old.kind == GoldPayment::PLAN) {
            plan_m[old.source_id] -= old.amount;
            plan_old_m[old.source_id].push_back(old.trx_id);
        }
        else
            account_m[old.source_id] -= old.amount;
    }

    bool is_early = false;
    const bool is_date_changed = m_mode == MODE_EDIT && date != m_asset_d.m_start_date;
    for (const GoldPayment& payment : m_payment_a) {
        // it can only be removed, and it has the date of the piece
        if (payment.kind == GoldPayment::OLD_JEWELLERY)
            continue;
        const GoldPayment* old = old_n(payment);
        const bool is_kept = old && old->is_same(payment);
        is_early = is_early || (payment.date < date && (!is_kept || is_date_changed));
        if (is_kept)
            continue;
        if (payment.kind != GoldPayment::ROUND_OFF && payment.amount < s_cent) {
            warn(this, wxString::Format(
                _t("Enter the amount paid from \"%s\"."), payment.source_name()
            ));
            return false;
        }
        if (payment.date > mmDate::today() && !(old && old->date == payment.date)) {
            warn(this, _t("The date of a payment is in the future."));
            return false;
        }
        if (payment.kind == GoldPayment::ROUND_OFF)
            continue;
        if (payment.kind == GoldPayment::MELTED) {
            if (payment.date.isoDate() < GoldPiece::find(payment.source_id).m_out_date) {
                warn(this, wxString::Format(
                    _t("The payment from \"%s\" is before the day it went to the shop."),
                    payment.source_name()
                ));
                return false;
            }
            if (available(payment.kind, payment.source_id, -1) < -s_cent) {
                warn(this, wxString::Format(
                    _t("The payments from \"%s\" are more than what is left of it."),
                    payment.source_name()
                ));
                return false;
            }
            continue;
        }
        const AccountData account_d = *AccountModel::instance().get_idN_data_n(payment.source_id);
        if (!is_date_allowed(this, account_d, payment.date))
            return false;
        if (payment.kind == GoldPayment::PLAN) {
            plan_m[payment.source_id] += payment.amount;
            plan_new_m[payment.source_id].push_back({ payment.date, -payment.amount });
        }
        else
            account_m[payment.source_id] += payment.amount;
    }

    for (const auto& plan : plan_m) {
        if (!is_balance_kept(plan.first, plan_old_m[plan.first], plan_new_m[plan.first])) {
            warn(this, _t("The plan does not have this much money on this date. If the jeweller gives more than the balance, first add it with Add Gain or Loss."));
            return false;
        }
        if (plan.second >= s_cent && !checkPlan(plan.first))
            return false;
    }
    if (is_early && !confirm(this, _t("A payment is before the date of this item.")))
        return false;
    for (const auto& account : account_m) {
        // asks the user
        if (account.second >= s_cent && !is_limit_kept(account.first, account.second))
            return false;
    }
    return true;
}

bool GoldPieceDialog::checkPlan(int64 plan_id)
{
    GoldPlan plan;
    if (!GoldPlan::find(plan_id, plan))
        return false;
    const GoldPlan::State s = plan.state();
    // after money was taken out, no more instalments are asked for
    if (s.is_due() && !confirm(this, _t("Not all instalments of this plan are paid.")))
        return false;
    // with a gain or loss, the final value is known
    return s.has_gain || s.bonus_in + s_cent >= plan.m_bonus || confirm(this,
        _t("The jeweller's bonus has not been added. If it pays for this item, add it first.")
    );
}

bool GoldPieceDialog::checkDigital(const mmDate& date, int64& gold_id, double& grams)
{
    DigitalGold gold;
    gold_id = chosen_id(w_gold_choice, m_gold_id_a);
    gold.m_account_id = gold_id;
    if (!gold.account_n()) {
        warn(this, _t("Choose the digital gold."));
        return false;
    }
    if (!w_grams_text->checkValue(grams))
        return false;
    if (grams < s_gram) {
        warn(this, _t("Enter the digital gold used."));
        return false;
    }
    const AccountData account_d = *gold.account_n();
    if (!is_date_allowed(this, account_d, date) || !check_grams(this, gold, date, grams))
        return false;
    // the cost that leaves is the average on the last entry
    const auto entry_a = gold.entries();
    if (!entry_a.empty() && entry_a.back().trx_d.m_date() > date) {
        warn(this, _t("There are later entries in this digital gold. Use a later date."));
        return false;
    }
    return true;
}

void GoldPieceDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const wxString name = clean(w_name_text);
    if (name.empty())
        return mmErrorDialogs::InvalidName(w_name_text);

    for (mmTextCtrl* text : m_number_a) {
        double value = 0.0;
        // a discount may be typed with a minus, and a round off can be negative
        if (!text->IsShownOnScreen() || !text->IsEnabled())
            continue;
        if (!check_optional(text, value, text != w_discount_text && text != w_round_text))
            return;
    }
    updateBill();
    GoldPiece piece = typedPiece();
    if (!checkBill(piece))
        return;
    // for what was bought as a gift, the person is optional
    if (piece.is_given() && !piece.m_to_give && piece.m_given_to.empty())
        return warn(this, _t("Enter the person who gets this gift."));

    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date > mmDate::today() && (m_mode != MODE_EDIT || date != m_asset_d.m_start_date))
        return warn(this, _t("The date is in the future."));
    if (w_out_panel && piece.m_out_date != m_piece.m_out_date &&
        piece.m_out_date > mmDate::today().isoDate()
    )
        return warn(this, _t("The date is in the future."));
    if (piece.is_out() && date.isoDate() > piece.m_out_date)
        return warn(this, _t("The date is after the item was sold, exchanged, given or returned."));

    const GoldPiece::Bill b = piece.bill();
    if (!b.is_known && std::abs(piece.m_round_off) >= s_cent)
        return warn(this, _t("There is a round off, but the bill has no total. Enter the total, or remove the round off."));
    if (!piece.m_is_gift && b.is_known && left(piece, b) <= -1.0 + s_cent)
        return warn(this, wxString::Format(
            _t("The payments (%s) are more than the bill (%s)."),
            CurrencyModel::instance().toCurrency(b.total - left(piece, b)),
            CurrencyModel::instance().toCurrency(b.total)
        ));
    if (piece.m_has_bill_round && std::abs(piece.m_bill_round) >= s_large_round_off &&
        !(m_piece.m_has_bill_round && std::abs(piece.m_bill_round - m_piece.m_bill_round) < s_cent) &&
        !confirm(this, _t("This is a large round off. It changes the final amount of the bill."))
    )
        return;
    int64 gold_id = -1;
    double grams = 0.0;
    if (m_mode == MODE_MINT && !checkDigital(date, gold_id, grams))
        return;
    if (!checkPayments(date))
        return;

    const AssetData old_asset_d = m_asset_d;
    m_asset_d.m_type       = AssetType(AssetType::e_jewellery);
    m_asset_d.m_name       = name;
    m_asset_d.m_start_date = date;
    m_asset_d.m_notes      = clean(w_notes_text);
    if (!save(piece, gold_id, grams)) {
        m_asset_d = old_asset_d;
        return save_failed(this);
    }
    if (m_mode != MODE_EDIT)
        mmAttachment::relocate_ref_all(
            AssetModel::s_ref_type, 0,
            AssetModel::s_ref_type, m_asset_d.m_id
        );
    EndModal(wxID_OK);
}

bool GoldPieceDialog::save(GoldPiece& piece, int64 gold_id, double grams)
{
    // the balance of the plans before the change
    std::map<int64, double> plan_m;
    for (const auto* payment_a : { &m_old_payment_a, &m_payment_a }) {
        for (const GoldPayment& payment : *payment_a) {
            GoldPlan plan;
            if (payment.kind == GoldPayment::PLAN && GoldPlan::find(payment.source_id, plan))
                plan_m[payment.source_id] = plan.state().balance;
        }
    }
    piece.m_category = GoldNames::known(GoldNames::TYPES, piece.m_category);
    piece.m_shop     = GoldNames::known(GoldNames::SHOPS, piece.m_shop);
    // as it is in the list, with its upper and lower case letters
    auto listed = [](const wxArrayString& text_a, wxString& text) {
        const int i = text_a.Index(text, false);
        if (i != wxNOT_FOUND)
            text = text_a[i];
    };
    listed(GoldPiece::stone_types(), piece.m_stone_type);
    listed(GoldPiece::places(), piece.m_kept_at);
    for (wxString* name_n : {
        &piece.m_owner, &piece.m_billing_name, &piece.m_gift_from, &piece.m_given_to
    })
        *name_n = GoldNames::known(GoldNames::PERSONS, *name_n);
    // what was bought for somebody is not in the user's possession
    if (piece.m_to_give)
        m_asset_d.m_status = AssetStatus(AssetStatus::e_closed);
    else if (m_piece.m_to_give)
        m_asset_d.m_status = AssetStatus(AssetStatus::e_open);

    begin_save();
    bool ok = (m_mode == MODE_EDIT)
        ? AssetModel::instance().save_data_n(m_asset_d) != nullptr
        : AssetModel::instance().add_data_n(m_asset_d) != nullptr;
    piece.m_asset_id = m_asset_d.m_id;
    if (ok && gold_id > 0)
        ok = saveMint(piece, gold_id, grams);
    // the piece is saved now, because linked() looks at it to find its payments
    ok = ok && savePayments(piece) && piece.save();

    // The value of an asset with payments is what was paid, as in the accounts.
    // Otherwise only the total that was typed is stored.
    const GoldPiece::Linked l = GoldPiece::linked(m_asset_d);
    if (piece.m_to_give)
        m_asset_d.m_value = 0.0;
    else if (l.paid + l.digital > 0 || l.received > 0)
        m_asset_d.m_value = l.paid + l.digital - l.received;
    else if (piece.m_is_gift) {
        // a value from the metal rate is never stored, so it does not count here
        if (!m_old_payment_a.empty() || m_piece.m_to_give ||
            m_piece.bill().is_known || piece.received_value(piece.bill(), mmDate::min()) > 0
        )
            m_asset_d.m_value = 0.0;
    }
    else
        m_asset_d.m_value = (piece.m_total > 0) ? piece.m_total - piece.m_round_off : 0.0;
    ok = ok && AssetModel::instance().save_data_n(m_asset_d) && piece.save();
    ok = ok && GoldNames::add(GoldNames::TYPES, piece.m_category) &&
        GoldNames::add(GoldNames::SHOPS, piece.m_shop);
    for (const wxString* name_n : {
        &piece.m_owner, &piece.m_billing_name, &piece.m_gift_from, &piece.m_given_to
    })
        ok = ok && GoldNames::add(GoldNames::PERSONS, *name_n);

    for (const auto& it : plan_m) {
        GoldPlan plan;
        if (!ok || !GoldPlan::find(it.first, plan))
            continue;
        const double balance = plan.state().balance;
        AccountData account_d = *plan.account_n();
        if (account_d.is_open() && it.second >= s_cent && balance < s_cent) {
            // nothing is left in the plan: it is finished
            account_d.m_status = AccountStatus(AccountStatus::e_closed);
            ok = AccountModel::instance().save_data_n(account_d) != nullptr;
        }
        else if (account_d.is_closed() && it.second < s_cent && balance >= s_cent) {
            // it was used up, and it has money again
            account_d.m_status = AccountStatus(AccountStatus::e_open);
            ok = AccountModel::instance().save_data_n(account_d) != nullptr;
        }
        // if the plan is not used any more, the next instalment is asked for again
        ok = ok && plan.update_schedule();
    }
    return end_save(ok);
}

// The grams leave at their cost, and the same money pays for the item: there is
// no gain, and no money is left in the account.
bool GoldPieceDialog::saveMint(GoldPiece& piece, int64 gold_id, double grams)
{
    DigitalGold gold;
    gold.m_account_id = gold_id;
    const DigitalGold::Held now = gold.held();
    const double cost = (now.grams > 0)
        ? std::round(now.cost * std::min(grams / now.grams, 1.0) * 100.0) / 100.0
        : 0.0;
    const mmDate date = m_asset_d.m_start_date;
    TrxData out_d = new_trx(TrxType::e_deposit, date, gold_id, cost, m_asset_d.m_notes);
    out_d.m_payee_id_n    = GoldPlan::payee(piece.m_shop.empty() ? _t("Jeweller") : piece.m_shop);
    out_d.m_category_id_n = GoldPlan::purchase_category();
    out_d.m_number        = m_asset_d.m_name;
    if (cost <= 0 || out_d.m_payee_id_n <= 0 || out_d.m_category_id_n <= 0)
        return false;
    TrxData in_d = new_trx(TrxType::e_withdrawal, date, gold_id, cost, m_asset_d.m_notes);
    in_d.m_payee_id_n    = out_d.m_payee_id_n;
    in_d.m_category_id_n = out_d.m_category_id_n;
    in_d.m_number        = out_d.m_number;
    if (!gold.add_entry(out_d, -grams))
        return false;
    piece.m_mint_trx_id = out_d.m_id;
    return save_asset_trx(in_d, m_asset_d.m_id);
}

// The payments with other pieces are saved with the piece.
//
// A payment for the user's own piece is linked to the asset, and it is not an
// expense. A payment for a gift to somebody is an ordinary expense without a
// link; the piece keeps its id.
bool GoldPieceDialog::savePayments(GoldPiece& piece)
{
    const bool is_give = piece.m_to_give;
    const bool was_give = m_piece.m_to_give;
    const wxString note = gift_note(piece);
    const wxString old_note = gift_note(m_piece);
    auto add_give_trx = [&piece](int64 trx_id) {
        auto& id_a = piece.m_give_trx_a;
        if (std::find(id_a.begin(), id_a.end(), trx_id) == id_a.end())
            id_a.push_back(trx_id);
    };
    bool ok = true;
    for (const GoldPayment& old : m_old_payment_a) {
        const bool is_kept = old.trx_id <= 0 || std::any_of(
            m_payment_a.begin(), m_payment_a.end(),
            [&old](const GoldPayment& payment) { return payment.trx_id == old.trx_id; }
        );
        if (!is_kept)
            ok = ok && delete_trx(old.trx_id);
    }

    const wxString payee = piece.m_shop.empty() ? _t("Jeweller") : piece.m_shop;
    const wxString old_payee = m_piece.m_shop.empty() ? _t("Jeweller") : m_piece.m_shop;
    for (const GoldPayment& payment : m_payment_a) {
        if (!ok || !payment.has_entry())
            continue;
        const GoldPayment* old = old_n(payment);
        if (!old) {
            const wxString separator = (note.empty() || m_asset_d.m_notes.empty()) ? "" : "\n";
            TrxData trx_d = new_trx(TrxType::e_withdrawal,
                payment.date, payment.source_id, payment.amount,
                note + separator + m_asset_d.m_notes
            );
            trx_d.m_payee_id_n    = GoldPlan::payee(payee);
            trx_d.m_category_id_n = is_give
                ? GoldPlan::gift_category() : GoldPlan::purchase_category();
            trx_d.m_number        = m_asset_d.m_name;
            ok = trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0;
            if (ok && is_give) {
                ok = TrxModel::instance().save_trx_n(trx_d) != nullptr;
                add_give_trx(trx_d.m_id);
            }
            else
                ok = ok && save_asset_trx(trx_d, m_asset_d.m_id);
            continue;
        }

        // change the entry, and keep what the user has changed in the account
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(payment.trx_id);
        if (!trx_n)
            return false;
        const TrxData old_d = *trx_n;
        TrxData trx_d = old_d;
        if (payment.source_id != old->source_id) {
            if (trx_d.m_to_account_id_n == trx_d.m_account_id)
                trx_d.m_to_account_id_n = payment.source_id;
            trx_d.m_account_id = payment.source_id;
        }
        if (payment.date != old->date)
            trx_d.m_datetime = mmDateTime(payment.date);
        if (std::abs(payment.amount - old->amount) >= s_cent) {
            trx_d.m_amount    = payment.amount;
            trx_d.m_to_amount = payment.amount;
        }
        const AccountData* account_n = AccountModel::instance().get_idN_data_n(payment.source_id);
        const bool is_locked = account_n && account_n->is_locked_for(payment.date);
        if (!is_locked && payee != old_payee &&
            PayeeModel::instance().get_id_name(trx_d.m_payee_id_n) == old_payee
        ) {
            trx_d.m_payee_id_n = GoldPlan::payee(payee);
            ok = trx_d.m_payee_id_n > 0;
        }
        if (!is_locked && trx_d.m_number == m_old_name)
            trx_d.m_number = m_asset_d.m_name;

        // the person or the occasion in the notes, unless the user has changed it
        wxString rest;
        if (!is_locked && was_give && trx_d.m_notes.StartsWith(old_note, &rest))
            trx_d.m_notes = is_give ? wxString(note + rest) : rest.Trim(false);
        else if (!is_locked && is_give && !was_give)
            trx_d.m_notes = note + (trx_d.m_notes.empty() ? "" : "\n") + trx_d.m_notes;

        // an expense or not; checkPayments() has checked that it is not locked
        if (is_give != was_give) {
            const int64 give_id = GoldPlan::gift_category();
            const int64 own_id = GoldPlan::purchase_category();
            ok = ok && give_id > 0 && own_id > 0;
            if (trx_d.m_category_id_n == (is_give ? own_id : give_id))
                trx_d.m_category_id_n = is_give ? give_id : own_id;
            trx_d.m_to_account_id_n = is_give ? int64(-1) : trx_d.m_account_id;
            if (is_give)
                ok = ok && TrxLinkModel::instance().purge_trxId_all(trx_d.m_id);
        }
        if (ok && !trx_d.equals(&old_d))
            ok = TrxModel::instance().save_trx_n(trx_d) != nullptr;
        if (ok && !is_give && was_give)
            ok = save_asset_trx(trx_d, m_asset_d.m_id);
        if (is_give)
            add_give_trx(trx_d.m_id);
    }
    // forget what was deleted for good
    auto& id_a = piece.m_give_trx_a;
    id_a.erase(std::remove_if(id_a.begin(), id_a.end(), [](int64 trx_id) {
        return !TrxModel::instance().get_idN_data_n(trx_id);
    }), id_a.end());
    return ok;
}

// -- GoldPieceOutDialog


// Sell a piece, exchange it, give it away, or return it. The
// details can be changed if the shop has a balance for it.
class GoldPieceOutDialog : public wxDialog
{
private:
    // in the order of the choices
    enum HOW { HOW_SOLD = 0, HOW_EXCHANGED, HOW_GIVEN, HOW_RETURNED };

    AssetData m_asset_d;
    const GoldPiece m_piece;
    const GoldPiece::Figures m_figures;
    const bool m_is_edit;       // the shop has a balance for it

    bool m_has_shop_balance = false;    // the last choice where the money went
    wxArrayInt64 m_to_id_a;

    wxChoice*     w_how_choice   = nullptr;
    mmDatePicker* w_date_picker  = nullptr;
    wxStaticText* w_amount_label = nullptr;
    mmTextCtrl*   w_amount_text  = nullptr;
    wxChoice*     w_to_choice    = nullptr;
    wxStaticText* w_whom_label   = nullptr;
    wxComboBox*   w_whom_combo   = nullptr;
    wxComboBox*   w_occasion_combo = nullptr;
    wxStaticText* w_cost_label   = nullptr;
    wxStaticText* w_profit_label = nullptr;
    wxTextCtrl*   w_notes_text   = nullptr;

public:
    GoldPieceOutDialog(wxWindow* parent_win, const AssetData& asset_d);

private:
    // the cost, or what was paid if it is returned before the bill was paid
    double cost() const {
        return selectedHow() == HOW_RETURNED ? m_figures.return_base : m_figures.full_cost;
    }
    HOW selectedHow() const {
        return static_cast<HOW>(std::max(w_how_choice->GetSelection(), 0));
    }
    // the shop keeps the money, until it is used for other jewellery
    bool isShopBalance() const;
    void updateHow();
    void updateProfit();
    void onOk(wxCommandEvent& event);
};

GoldPieceOutDialog::GoldPieceOutDialog(wxWindow* parent_win, const AssetData& asset_d) :
    m_asset_d(asset_d),
    m_piece(GoldPiece::find(asset_d.m_id)),
    m_figures(m_piece.figures(asset_d)),
    m_is_edit(m_piece.is_out())
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_piece.m_is_returned ? _t("Edit Return") :
        m_piece.is_exchanged() ? _t("Edit Exchange") :
        _t("Sell, Exchange or Give")
    );
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, add_box_row(this),
        m_piece.m_is_returned ? _t("Return Details") :
        m_piece.is_exchanged() ? _t("Exchange Details") :
        _t("Details")
    );
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Item Name"), m_asset_d.m_name);
    add_label(panel, grid, _t("What Happened"));
    w_how_choice = new wxChoice(panel, wxID_ANY);
    w_how_choice->Append(_t("Sold"));
    w_how_choice->Append(_t("Exchanged"));
    w_how_choice->Append(_t("Given as a Gift"));
    w_how_choice->Append(_t("Returned to the Shop"));
    w_how_choice->SetSelection(m_piece.m_is_returned ? HOW_RETURNED :
        m_piece.is_exchanged() ? HOW_EXCHANGED : HOW_SOLD
    );
    w_how_choice->Enable(!m_is_edit);
    mmToolTip(w_how_choice, _t("Exchanged: the shop takes it for other jewellery. Then add it as a payment of the new item."));
    grid->Add(w_how_choice, g_flagsExpand);
    w_date_picker = add_date(panel, grid, _t("Date"));
    if (m_is_edit) {
        mmDate date = mmDate(m_piece.m_out_date);
        w_date_picker->setValue(date.dateTime());
    }
    // the longer text of the two labels is there while the size is worked out
    w_amount_label = new wxStaticText(panel, wxID_STATIC, _t("Amount Received"));
    grid->Add(w_amount_label, g_flagsH);
    w_amount_text = add_amount(panel, grid, currency_n, m_piece.m_melt_value);
    add_label(panel, grid, _t("Received In"));
    w_to_choice = add_from(panel, grid, m_to_id_a, -1, -1, currency_n->m_id);
    w_whom_label = new wxStaticText(panel, wxID_STATIC, _t("To Whom"));
    grid->Add(w_whom_label, g_flagsH);
    w_whom_combo = add_combo(panel, grid,
        m_piece.m_melt_shop, wxArrayString()
    );
    add_label(panel, grid, _t("Occasion"));
    w_occasion_combo = add_combo(panel, grid, m_piece.m_given_occasion, GoldPiece::occasions());
    w_cost_label = add_result(panel, grid, _t("Cost"));
    mmToolTip(w_cost_label, _t("For a gift that you received, it is the value on that day. For a returned item, it is only what you have paid."));
    w_profit_label = add_result(panel, grid, _t("Profit/Loss"), true);
    const wxString used_by = GoldPiece::used_by(m_asset_d.m_id);
    if (!used_by.empty())
        add_fixed(panel, grid, _t("Used For"), used_by);
    if (!m_is_edit)
        w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    w_how_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateHow(); });
    w_amount_text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        updateProfit();
        event.Skip();
    });
    w_amount_text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
        CallAfter(&GoldPieceOutDialog::updateProfit);
        event.Skip();
    });
    Bind(wxEVT_BUTTON, &GoldPieceOutDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    updateHow();
}

bool GoldPieceOutDialog::isShopBalance() const
{
    const HOW how = selectedHow();
    return how == HOW_EXCHANGED || (how == HOW_RETURNED && m_has_shop_balance &&
        w_to_choice->GetSelection() == static_cast<int>(w_to_choice->GetCount()) - 1
    );
}

void GoldPieceOutDialog::updateHow()
{
    const HOW how = selectedHow();
    // only a refund can stay in the shop; it is the last choice
    if (how == HOW_RETURNED && !m_has_shop_balance) {
        w_to_choice->Append(_t("Balance Kept by the Shop"));
        m_has_shop_balance = true;
        if (m_piece.m_is_melted)
            w_to_choice->SetSelection(static_cast<int>(w_to_choice->GetCount()) - 1);
    }
    else if (how != HOW_RETURNED && m_has_shop_balance) {
        const int last = static_cast<int>(w_to_choice->GetCount()) - 1;
        if (w_to_choice->GetSelection() == last)
            w_to_choice->SetSelection(wxNOT_FOUND);
        w_to_choice->Delete(last);
        m_has_shop_balance = false;
    }
    w_amount_label->SetLabelText(how == HOW_EXCHANGED
        ? _t("Exchange Value") :
        how == HOW_RETURNED ? _t("Refund") : _t("Amount Received")
    );
    mmToolTip(w_amount_text, how == HOW_EXCHANGED
        ? _t("No account changes. The shop owes you this value until you use it for other jewellery.") :
        how == HOW_RETURNED
        ? _t("What the shop gave back, to an account or as a balance for other jewellery. Leave it blank if nothing was paid.")
        : _t("What came to your account")
    );
    w_whom_label->SetLabelText((how == HOW_EXCHANGED || how == HOW_RETURNED) ? _t("Shop") :
        how == HOW_GIVEN ? _t("Given To") : _t("To Whom")
    );
    // the list is changed, and the text stays
    wxString whom = w_whom_combo->GetValue();
    if (how == HOW_RETURNED && whom.empty())
        whom = m_piece.m_shop;
    else if (how == HOW_GIVEN && whom == m_piece.m_shop)
        whom = "";
    w_whom_combo->Set(GoldNames::find_all(
        how == HOW_GIVEN ? GoldNames::PERSONS : GoldNames::SHOPS
    ));
    w_whom_combo->SetValue(whom);
    w_occasion_combo->Enable(how == HOW_GIVEN);
    w_amount_text->Enable(how != HOW_GIVEN);
    w_to_choice->Enable(how == HOW_SOLD || (how == HOW_RETURNED && !m_is_edit));
    show_result(w_cost_label, m_figures.full_cost > 0, cost());
    updateProfit();
}

void GoldPieceOutDialog::updateProfit()
{
    double amount = 0.0;
    const bool is_known = selectedHow() != HOW_GIVEN &&
        w_amount_text->GetDouble(amount);
    // without a cost, there is no gain
    show_result(w_profit_label,
        is_known && amount > 0 && m_figures.full_cost > 0, amount - cost()
    );
}

void GoldPieceOutDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const HOW how = selectedHow();
    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date < m_asset_d.m_start_date)
        return warn(this, _t("The date is before you got this item."));
    if (date > mmDate::today())
        return warn(this, _t("The date is in the future."));

    double amount = 0.0;
    const int64 to_id = chosen_id(w_to_choice, m_to_id_a);
    if (how == HOW_RETURNED) {
        if (!check_optional(w_amount_text, amount))
            return;
        // nothing to give back only if nothing was paid
        if (amount < s_cent && m_figures.return_base >= s_cent &&
            !confirm(this, _t("No refund is entered."))
        )
            return;
    }
    else if (how != HOW_GIVEN) {
        if (!w_amount_text->checkValue(amount))
            return;
        if (amount < s_cent)
            return warn(this, _t("Enter the amount."));
    }
    const bool is_balance = isShopBalance() && (how == HOW_EXCHANGED || amount >= s_cent);
    const bool is_deposit = (how == HOW_SOLD) ||
        (how == HOW_RETURNED && !isShopBalance() && amount >= s_cent);
    if (is_deposit) {
        if (to_id <= 0)
            return warn(this, _t("Choose the account."));
        const AccountData to_d = *AccountModel::instance().get_idN_data_n(to_id);
        if (!is_date_allowed(this, to_d, date))
            return;
    }
    if (isShopBalance()) {
        double used = 0.0;
        bool is_late = false;
        for (const GoldPiece::Melt& use : GoldPiece::uses(m_asset_d.m_id)) {
            used += use.m_amount;
            is_late = is_late || use.m_date < date.isoDate();
        }
        if (amount < used - s_cent)
            return warn(this, wxString::Format(
                _t("%s of this value was already used for %s. The value cannot be less."),
                CurrencyModel::instance().toCurrency(used), GoldPiece::used_by(m_asset_d.m_id)
            ));
        if (is_late)
            return warn(this, wxString::Format(
                _t("It was already used for %s before this date."), GoldPiece::used_by(m_asset_d.m_id)
            ));
    }
    wxString whom = clean(w_whom_combo);
    const wxString notes = w_notes_text ? clean(w_notes_text) : wxString("");
    if (how == HOW_GIVEN && whom.empty())
        return warn(this, _t("Enter the person who gets this gift."));
    if (how != HOW_SOLD)
        whom = GoldNames::known(how == HOW_GIVEN ? GoldNames::PERSONS : GoldNames::SHOPS, whom);

    begin_save();
    bool ok = true;
    if (is_deposit) {
        TrxData trx_d = new_trx(TrxType::e_deposit, date, to_id, amount, notes);
        trx_d.m_payee_id_n    = GoldPlan::payee(whom.empty() ? _t("Jeweller") : whom);
        trx_d.m_category_id_n = GoldPlan::purchase_category();
        trx_d.m_number        = m_asset_d.m_name;
        ok = trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
            save_asset_trx(trx_d, m_asset_d.m_id);
    }
    if (!notes.empty())
        m_asset_d.m_notes += (m_asset_d.m_notes.empty() ? "" : "\n") + notes;
    m_asset_d.m_status = AssetStatus(AssetStatus::e_closed);
    ok = ok && AssetModel::instance().save_data_n(m_asset_d);

    GoldPiece piece = m_piece;
    piece.m_out_date   = date.isoDate();
    piece.m_given      = (how == HOW_GIVEN);
    piece.m_is_returned = (how == HOW_RETURNED);
    piece.m_is_melted  = is_balance;

    piece.m_melt_value = piece.m_is_melted ? amount : 0.0;
    piece.m_melt_shop  = (how == HOW_EXCHANGED || how == HOW_RETURNED) ? whom : wxString("");
    piece.m_given_to       = piece.m_given ? whom : wxString("");
    piece.m_given_occasion = piece.m_given ? clean(w_occasion_combo) : wxString("");
    ok = ok && piece.save();
    if (how != HOW_SOLD)
        ok = ok && GoldNames::add(how == HOW_GIVEN ? GoldNames::PERSONS : GoldNames::SHOPS, whom);
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// -- GoldListsDialog

// The names that can be chosen for the type of a piece, its shop, and persons.
class GoldListsDialog : public wxDialog
{
private:
    struct NameList
    {
        wxListBox* w_list       = nullptr;
        wxButton*  w_rename_btn = nullptr;
        wxButton*  w_delete_btn = nullptr;
    };
    NameList m_list_a[GoldNames::KIND_SIZE];
    bool m_changed = false;

public:
    explicit GoldListsDialog(wxWindow* parent_win);
    bool is_changed() const { return m_changed; }

private:
    void createList(wxSizer* row_sizer, GoldNames::KIND kind);
    void fillList(GoldNames::KIND kind, const wxString& name = "");
    void updateButtons(GoldNames::KIND kind);
    // ask for a name that is not in the list; empty if it was cancelled
    auto askName(GoldNames::KIND kind, const wxString& old_name) -> wxString;
    void onAdd(GoldNames::KIND kind);
    void onRename(GoldNames::KIND kind);
    void onDelete(GoldNames::KIND kind);
    void save(GoldNames::KIND kind, const wxString& name, bool ok);
};

GoldListsDialog::GoldListsDialog(wxWindow* parent_win)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Manage Lists"));
    wxSizer* row_sizer = add_box_row(this);
    createList(row_sizer, GoldNames::TYPES);
    createList(row_sizer, GoldNames::SHOPS);
    createList(row_sizer, GoldNames::PERSONS);
    GetSizer()->Add(new wxStaticLine(this, wxID_ANY), 0, wxEXPAND | wxALL, 1);
    GetSizer()->Add(
        new wxButton(this, wxID_CANCEL, wxGetTranslation(g_CloseLabel)),
        wxSizerFlags(g_flagsV).Center()
    );
    fillList(GoldNames::TYPES);
    fillList(GoldNames::SHOPS);
    fillList(GoldNames::PERSONS);
    finish_dialog(this);
}

void GoldListsDialog::createList(wxSizer* row_sizer, GoldNames::KIND kind)
{
    wxStaticBox* frame = new wxStaticBox(this, wxID_ANY,
        kind == GoldNames::TYPES ? _t("Jewellery Types") :
        kind == GoldNames::SHOPS ? _t("Shops") : _t("Persons")
    );
    wxStaticBoxSizer* sizer = new wxStaticBoxSizer(frame, wxVERTICAL);
    row_sizer->Add(sizer, wxSizerFlags(g_flagsV).Expand());

    NameList& list = m_list_a[kind];
    list.w_list = new wxListBox(frame, wxID_ANY,
        wxDefaultPosition, FromDIP(wxSize(260, 260)), 0, nullptr, wxLB_SINGLE
    );
    sizer->Add(list.w_list, g_flagsExpand);
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    wxButton* add_btn = new wxButton(frame, wxID_ANY, _tu("Add…"));
    btn_sizer->Add(add_btn, g_flagsH);
    list.w_rename_btn = new wxButton(frame, wxID_ANY, _tu("Rename…"));
    mmToolTip(list.w_rename_btn, _t("Change the selected name, also in your jewellery"));
    btn_sizer->Add(list.w_rename_btn, g_flagsH);
    list.w_delete_btn = new wxButton(frame, wxID_ANY, _t("Delete"));
    mmToolTip(list.w_delete_btn, _t("Delete the selected name, if no jewellery uses it"));
    btn_sizer->Add(list.w_delete_btn, g_flagsH);

    list.w_list->Bind(wxEVT_LISTBOX, [this, kind](wxCommandEvent&) { updateButtons(kind); });
    list.w_list->Bind(wxEVT_LISTBOX_DCLICK, [this, kind](wxCommandEvent&) { onRename(kind); });
    add_btn->Bind(wxEVT_BUTTON, [this, kind](wxCommandEvent&) { onAdd(kind); });
    list.w_rename_btn->Bind(wxEVT_BUTTON, [this, kind](wxCommandEvent&) { onRename(kind); });
    list.w_delete_btn->Bind(wxEVT_BUTTON, [this, kind](wxCommandEvent&) { onDelete(kind); });
}

void GoldListsDialog::fillList(GoldNames::KIND kind, const wxString& name)
{
    wxListBox* w_list = m_list_a[kind].w_list;
    const wxArrayString name_a = GoldNames::find_all(kind);
    w_list->Clear();
    for (const wxString& a_name : name_a)
        w_list->Append(a_name);
    const int i = name.empty() ? wxNOT_FOUND : name_a.Index(name);
    if (i != wxNOT_FOUND)
        w_list->SetSelection(i);
    updateButtons(kind);
}

void GoldListsDialog::updateButtons(GoldNames::KIND kind)
{
    const bool has_name = m_list_a[kind].w_list->GetSelection() != wxNOT_FOUND;
    m_list_a[kind].w_rename_btn->Enable(has_name);
    m_list_a[kind].w_delete_btn->Enable(has_name);
}

wxString GoldListsDialog::askName(GoldNames::KIND kind, const wxString& old_name)
{
    wxTextEntryDialog dlg(this,
        kind == GoldNames::TYPES ? _t("Name of the jewellery type:") :
        kind == GoldNames::SHOPS ? _t("Name of the shop:") : _t("Name of the person:"),
        old_name.empty() ? _t("Add Name") : _t("Rename"), old_name
    );
    if (dlg.ShowModal() != wxID_OK)
        return "";
    const wxString name = dlg.GetValue().Trim().Trim(false);
    if (name.empty() || name == old_name)
        return "";
    // only upper and lower case letters may be changed
    if (!name.IsSameAs(old_name, false) &&
        GoldNames::find_all(kind).Index(name, false) != wxNOT_FOUND
    ) {
        warn(this, _t("This name is already in the list."));
        return "";
    }
    return name;
}

void GoldListsDialog::save(GoldNames::KIND kind, const wxString& name, bool ok)
{
    if (!end_save(ok))
        save_failed(this);
    else
        m_changed = true;
    fillList(kind, name);
}

void GoldListsDialog::onAdd(GoldNames::KIND kind)
{
    const wxString name = askName(kind, "");
    if (name.empty())
        return;
    begin_save();
    save(kind, name, GoldNames::add(kind, name));
}

void GoldListsDialog::onRename(GoldNames::KIND kind)
{
    const wxString old_name = m_list_a[kind].w_list->GetStringSelection();
    if (old_name.empty())
        return;
    const wxString name = askName(kind, old_name);
    if (name.empty())
        return;
    begin_save();
    save(kind, name, GoldNames::rename(kind, old_name, name));
}

void GoldListsDialog::onDelete(GoldNames::KIND kind)
{
    const wxString name = m_list_a[kind].w_list->GetStringSelection();
    if (name.empty())
        return;
    const int count = GoldNames::use_count(kind, name);
    if (count > 0)
        return warn(this, wxString::Format(
            wxPLURAL("\"%s\" cannot be deleted: %d item uses it.",
                "\"%s\" cannot be deleted: %d items use it.", count
            ),
            name, count
        ));
    begin_save();
    save(kind, "", GoldNames::remove(kind, name));
}

// -- GoldRateDialog

// The rates of gold, silver and platinum that the user has entered. There is no
// download.
class GoldRateDialog : public wxDialog
{
private:
    std::vector<int64> m_id_a;
    bool m_changed = false;

    wxChoice*     w_metal_choice = nullptr;
    mmDatePicker* w_date_picker = nullptr;
    wxStaticText* w_rate_label  = nullptr;
    mmTextCtrl*   w_rate_text   = nullptr;
    wxStaticText* w_unit_label  = nullptr;
    wxListCtrl*   w_list        = nullptr;
    wxButton*     w_delete_btn  = nullptr;
    wxSpinCtrl*   w_diamond_spin = nullptr;
    wxSpinCtrl*   w_stone_spin   = nullptr;

public:
    explicit GoldRateDialog(wxWindow* parent_win);
    bool is_changed() const { return m_changed; }
    // after the dialog was closed
    void savePercents();

private:
    auto metal() const -> Metal::ID;
    // the purities in the list
    static auto shown_purities(Metal::ID id) -> std::pair<double, double>;
    void onMetal();
    void updateUnit();
    void fillList();
    void onAdd();
    void onDelete();
};

GoldRateDialog::GoldRateDialog(wxWindow* parent_win)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Metal Rates"));
    const Box box = add_box(this, add_box_row(this), _t("Rate History"));
    wxFlexGridSizer* grid = box.grid;
    wxWindow* panel = box.panel;

    // the list is above the fields, as for the prices of a stock
    w_list = new wxListCtrl(box.frame, wxID_ANY, wxDefaultPosition,
        FromDIP(wxSize(320, 220)), wxLC_REPORT | wxLC_SINGLE_SEL
    );
    w_list->InsertColumn(0, _t("Date"), wxLIST_FORMAT_LEFT, FromDIP(100));
    w_list->InsertColumn(1, "", wxLIST_FORMAT_RIGHT, FromDIP(98));
    w_list->InsertColumn(2, "", wxLIST_FORMAT_RIGHT, FromDIP(98));
    box.sizer->Insert(0, w_list, g_flagsExpand);
    w_list->MoveBeforeInTabOrder(box.panel);
    w_metal_choice = new wxChoice(box.frame, wxID_ANY);
    for (int i = 0; i < Metal::COUNT; ++i)
        w_metal_choice->Append(Metal::name(static_cast<Metal::ID>(i)));
    w_metal_choice->SetSelection(Metal::GOLD);
    mmToolTip(w_metal_choice, _t("The metal of these rates"));
    box.sizer->Insert(0, w_metal_choice, wxSizerFlags(g_flagsV).Expand());
    w_metal_choice->MoveBeforeInTabOrder(w_list);

    w_date_picker = add_date(panel, grid, _t("Date"));
    w_rate_label = new wxStaticText(panel, wxID_STATIC, _t("Pure Platinum (999), 1 Gram"));
    w_rate_label->SetFont(GetFont().Bold());
    // the longest text, so that the others fit
    w_rate_label->SetMinSize(w_rate_label->GetBestSize());
    grid->Add(w_rate_label, g_flagsH);
    w_rate_text = add_amount(panel, grid, CurrencyModel::instance().get_base_data_n(), 0.0);
    mmToolTip(w_rate_text, _t("The rate of 1 gram of the pure metal. Other purities are worked out from it."));
    // it has the size of this text, also when the amounts are shown
    w_unit_label = new wxStaticText(box.frame, wxID_STATIC,
        _t("Enter the rate of 1 gram, not of 10 grams or 1 kg."),
        wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE
    );
    box.sizer->Add(w_unit_label, wxSizerFlags(g_flagsV).Expand());

    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    box.sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    w_delete_btn = new wxButton(box.frame, wxID_ANY, _t("&Delete "));
    mmToolTip(w_delete_btn, _t("Delete the selected rate"));
    btn_sizer->Add(w_delete_btn, g_flagsH);
    wxButton* add_btn = new wxButton(box.frame, wxID_ANY, _t("&Add "));
    mmToolTip(add_btn, _t("Save the rate of this date"));
    btn_sizer->Add(add_btn, g_flagsH);

    const Box stone_box = add_box(this, GetSizer(), _t("Est. Recovery (% of Cost)"));
    auto add_percent = [&stone_box](const wxString& name, bool is_diamond) {
        add_label(stone_box.panel, stone_box.grid, name);
        wxSpinCtrl* spin = new wxSpinCtrl(stone_box.panel, wxID_ANY, "",
            wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100,
            GoldPiece::recovery_percent(is_diamond)
        );
        mmToolTip(spin,
            _t("How much of their cost these stones would bring today. It is used for all jewellery where you did not change the estimated recovery.")
        );
        stone_box.grid->Add(spin, g_flagsExpand);
        return spin;
    };
    w_diamond_spin = add_percent(_t("Diamonds"), true);
    w_stone_spin   = add_percent(_t("Other Stones"), false);

    GetSizer()->Add(new wxStaticLine(this, wxID_ANY), 0, wxEXPAND | wxALL, 1);
    GetSizer()->Add(
        new wxButton(this, wxID_CANCEL, wxGetTranslation(g_CloseLabel)),
        wxSizerFlags(g_flagsV).Center()
    );

    auto enable_delete = [this](wxListEvent&) {
        w_delete_btn->Enable(w_list->GetSelectedItemCount() > 0);
    };
    w_list->Bind(wxEVT_LIST_ITEM_SELECTED, enable_delete);
    w_list->Bind(wxEVT_LIST_ITEM_DESELECTED, enable_delete);
    add_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onAdd(); });
    w_delete_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onDelete(); });
    w_metal_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { onMetal(); });
    w_rate_text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        updateUnit();
        event.Skip();
    });
    onMetal();
    finish_dialog(this);
    w_rate_text->SetFocus();
}

Metal::ID GoldRateDialog::metal() const
{
    const int i = w_metal_choice->GetSelection();
    return (i > 0 && i < Metal::COUNT) ? static_cast<Metal::ID>(i) : Metal::GOLD;
}

std::pair<double, double> GoldRateDialog::shown_purities(Metal::ID id)
{
    return { Metal::purities(id).front(), Metal::usual_purity(id) };
}

void GoldRateDialog::onMetal()
{
    const Metal::ID id = metal();
    w_rate_label->SetLabelText(
        id == Metal::SILVER   ? _t("Pure Silver (999), 1 Gram") :
        id == Metal::PLATINUM ? _t("Pure Platinum (999), 1 Gram") : _t("24K Gold, 1 Gram")
    );
    const std::pair<double, double> purity = shown_purities(id);
    for (int col = 1; col <= 2; ++col) {
        wxListItem item;
        item.SetMask(wxLIST_MASK_TEXT);
        item.SetText(Metal::purity_name(id, col == 1 ? purity.first : purity.second) + " / g");
        w_list->SetColumn(col, item);
    }
    const double rate = GoldRate::today(id);
    if (rate > 0)
        w_rate_text->SetValue(rate, CurrencyModel::instance().get_base_data_n());
    else
        w_rate_text->ChangeValue("");
    fillList();
    updateUnit();
}

// Silver is often quoted for a kilogram, so both are shown.
void GoldRateDialog::updateUnit()
{
    const double rate = live(w_rate_text);
    w_unit_label->SetLabelText(rate < s_cent
        ? wxString(_t("Enter the rate of 1 gram, not of 10 grams or 1 kg."))
        : wxString::Format(_t("10 g = %s, 1 kg = %s"),
            CurrencyModel::instance().toCurrency(rate * 10.0),
            CurrencyModel::instance().toCurrency(rate * 1000.0)
        )
    );
}

void GoldRateDialog::savePercents()
{
    const int diamond = w_diamond_spin->GetValue();
    const int stone   = w_stone_spin->GetValue();
    const bool is_diamond_new = diamond != GoldPiece::recovery_percent(true);
    const bool is_stone_new   = stone != GoldPiece::recovery_percent(false);
    if (!is_diamond_new && !is_stone_new)
        return;
    begin_save();
    bool ok = !is_diamond_new || GoldPiece::save_recovery_percent(true, diamond);
    ok = ok && (!is_stone_new || GoldPiece::save_recovery_percent(false, stone));
    if (!end_save(ok))
        return save_failed(this);
    m_changed = true;
}

void GoldRateDialog::fillList()
{
    w_list->DeleteAllItems();
    m_id_a.clear();
    for (const StockHistoryData& sh_d : StockHistoryModel::instance().find_data_a(
        StockHistoryCol::WHERE_SYMBOL(OP_EQ, Metal::symbol(metal())),
        TableClause::ORDERBY(StockHistoryCol::NAME_DATE, true)
    )) {
        const long row = static_cast<long>(m_id_a.size());
        w_list->InsertItem(row, mmGetDateForDisplay(sh_d.m_date.isoDate()));
        w_list->SetItem(row, 1, CurrencyModel::instance().toCurrency(sh_d.m_price));
        const double part = shown_purities(metal()).second /
            (metal() == Metal::GOLD ? 24.0 : 1000.0);
        w_list->SetItem(row, 2, CurrencyModel::instance().toCurrency(sh_d.m_price * part));
        m_id_a.push_back(sh_d.m_id);
    }
    w_delete_btn->Enable(false);
}

void GoldRateDialog::onAdd()
{
    double rate = 0.0;
    if (!w_rate_text->checkValue(rate))
        return;
    if (rate < s_cent)
        return warn(this, _t("Enter the rate."));
    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date > mmDate::today())
        return warn(this, _t("The date is in the future."));
    // the rate of 1 kg was typed
    const double gold = GoldRate::on(date);
    const double last = GoldRate::on(date, metal());
    if (metal() == Metal::SILVER && (
        (gold > 0 && rate > gold) || (last > 0 && rate > last * 50.0)
    ) && !confirm(this, _t("This rate is very high for 1 gram of silver. It may be the rate of 1 kg.")))
        return;
    begin_save();
    if (!end_save(GoldRate::save(date, rate, metal())))
        return save_failed(this);
    m_changed = true;
    fillList();
}

void GoldRateDialog::onDelete()
{
    const long i = w_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (i < 0 || i >= static_cast<long>(m_id_a.size()))
        return warn(this, _t("Select a rate in the list."));
    if (!confirm(this, _t("The selected rate will be deleted.")))
        return;
    begin_save();
    if (!end_save(GoldRate::remove(m_id_a[i])))
        return save_failed(this);
    m_changed = true;
    fillList();
}

// -- actions without a dialog

static bool delete_digital_entry(wxWindow* win, int64 trx_id)
{
    const TrxLinkData* tl_n = TrxLinkModel::instance().get_trx_data_n(trx_id);
    const StockData* stock_n = tl_n
        ? StockModel::instance().get_idN_data_n(tl_n->m_ref_id) : nullptr;
    if (!stock_n)
        return false;
    const int64 stock_id = stock_n->m_id;
    DigitalGold gold;
    gold.m_account_id = stock_n->m_account_id_n;

    double held = 0.0;
    bool is_short = false;
    DigitalGold::Entry found;
    for (const DigitalGold::Entry& entry : gold.entries()) {
        if (entry.trx_d.m_id == trx_id) {
            found = entry;
            continue;
        }
        held += entry.grams;
        is_short = is_short || held < -s_gram;
    }
    if (found.trx_d.m_id != trx_id)
        return false;
    if (found.kind == DigitalGold::KIND_MINT) {
        warn(win, _t("This gold was made into jewellery. Delete that item in Jewellery to get the gold back."));
        return false;
    }
    if (is_short) {
        warn(win, _t("This gold was sold or used later. Delete those entries first."));
        return false;
    }
    const AccountData paid_d = *AccountModel::instance().get_idN_data_n(found.trx_d.m_account_id);
    if (paid_d.is_locked_for(found.trx_d.m_date())) {
        warn(win, wxString::Format(
            _t("The account \"%s\" is locked for this date."), paid_d.m_name
        ));
        return false;
    }
    if (!confirm(win, _t("The entry will be deleted. Its money goes back to the account.")))
        return false;

    begin_save();
    bool ok = TrxModel::instance().purge_id(trx_id);
    if (ok && found.kind == DigitalGold::KIND_HELD) {
        // its money came from outside
        AccountData account_d = *gold.account_n();
        account_d.m_open_balance -= found.trx_d.m_amount;
        ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    }
    ok = ok && DigitalGold::update(stock_id);
    if (!end_save(ok)) {
        save_failed(win);
        return false;
    }
    return true;
}

// A piece whose value has paid for others must stay as it is.
static bool is_not_used(wxWindow* win, int64 asset_id)
{
    const wxString names = GoldPiece::used_by(asset_id);
    if (names.empty())
        return true;
    warn(win, wxString::Format(
        _t("The value that the shop gave for this item was used for %s. Remove that payment first."), names
    ));
    return false;
}

// Undo a sale, an exchange, a gift or a return.
static bool own_piece_again(wxWindow* win, int64 asset_id)
{
    if (!is_not_used(win, asset_id))
        return false;
    const GoldPiece old_piece = GoldPiece::find(asset_id);
    if (!confirm(win,
        old_piece.m_given
        ? _t("The gift is undone. The item is in your jewellery again.") :
        old_piece.m_is_melted
        ? _t("This is undone, and the item is yours again. The balance kept by the shop is removed.")
        : _t("This is undone, and the item is yours again. The money received is removed from the account.")
    ))
        return false;
    begin_save();
    bool ok = true;
    for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
        AssetModel::s_ref_type, asset_id
    )) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(tl_d.m_trx_id);
        if (trx_n && trx_n->is_deposit())
            ok = ok && TrxModel::instance().purge_id(tl_d.m_trx_id);
    }
    GoldPiece piece = GoldPiece::find(asset_id);
    piece.m_out_date   = "";
    piece.m_given      = false;
    piece.m_given_to       = "";
    piece.m_given_occasion = "";
    piece.m_is_melted  = false;

    piece.m_is_returned = false;
    piece.m_melt_value = 0.0;
    piece.m_melt_shop  = "";
    AssetData asset_d = *AssetModel::instance().get_idN_data_n(asset_id);
    asset_d.m_status = AssetStatus(AssetStatus::e_open);
    const GoldPiece::Linked l = GoldPiece::linked(asset_d);
    if (l.paid + l.digital > 0)
        asset_d.m_value = l.paid + l.digital;
    else if (piece.m_typed_cost > 0)
        asset_d.m_value = piece.m_typed_cost;
    else if (piece.m_total > 0)
        asset_d.m_value = piece.m_total - piece.m_round_off;
    else
        asset_d.m_value = std::max(asset_d.m_value, 0.0);
    ok = ok && AssetModel::instance().save_data_n(asset_d) && piece.save();
    if (!end_save(ok)) {
        save_failed(win);
        return false;
    }
    return true;
}

static bool delete_piece(wxWindow* win, int64 asset_id)
{
    const GoldPiece piece = GoldPiece::find(asset_id);
    if (!is_not_used(win, asset_id))
        return false;
    if (piece.is_out()) {
        warn(win,
            piece.m_given
            ? _t("This item was yours before you gave it, so it cannot be deleted here. First use Take Back into My Jewellery.") :
            piece.m_is_returned
            ? _t("This item was returned to the shop. First use Undo Return.") :
            piece.is_exchanged()
            ? _t("This item was exchanged. First use Undo Exchange.")
            : _t("This item was sold. First use Undo Sale.")
        );
        return false;
    }
    // the payments for a gift have no link
    std::vector<int64> trx_id_a = piece.m_give_trx_a;
    for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
        AssetModel::s_ref_type, asset_id
    ))
        trx_id_a.push_back(tl_d.m_trx_id);
    std::vector<int64> plan_id_a;
    for (const int64& trx_id : trx_id_a) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(trx_id);
        if (!trx_n)
            continue;
        const AccountData* account_n = AccountModel::instance().get_idN_data_n(trx_n->m_account_id);
        if (account_n && account_n->is_locked_for(trx_n->m_date())) {
            warn(win, wxString::Format(
                _t("The account \"%s\" is locked for this date."), account_n->m_name
            ));
            return false;
        }
        if (trx_n->is_valid() && GoldPlan::is_plan(trx_n->m_account_id))
            plan_id_a.push_back(trx_n->m_account_id);
    }
    wxString message = trx_id_a.empty() && piece.m_melt_a.empty()
        ? _t("The item will be deleted.")
        : _t("The item will be deleted. What was paid for it goes back to the accounts, the gold savings plan, the digital gold, or the balance with the shop.");
    if (AttachmentModel::instance().find_ref_c(AssetModel::s_ref_type, asset_id) > 0)
        message += "\n" + _t("Its attachments are deleted too.");
    if (!confirm(win, message))
        return false;

    begin_save();
    bool ok = AssetModel::instance().purge_id_dep(asset_id) &&
        AssetModel::instance().purge_id(asset_id) &&
        GoldPiece::remove(asset_id);
    for (const int64& trx_id : piece.m_give_trx_a) {
        if (ok && TrxModel::instance().get_idN_data_n(trx_id))
            ok = TrxModel::instance().purge_id(trx_id);
    }
    if (ok && piece.m_mint_trx_id > 0) {
        const TrxLinkData* tl_n = TrxLinkModel::instance().get_trx_data_n(piece.m_mint_trx_id);
        const int64 stock_id = tl_n ? tl_n->m_ref_id : int64(-1);
        if (stock_id > 0)
            ok = TrxModel::instance().purge_id(piece.m_mint_trx_id) &&
                DigitalGold::update(stock_id);
    }
    // a plan that was used up has money again
    for (int64 plan_id : plan_id_a) {
        AccountData account_d = *AccountModel::instance().get_idN_data_n(plan_id);
        account_d.m_status = AccountStatus(AccountStatus::e_open);
        ok = ok && AccountModel::instance().save_data_n(account_d);
        GoldPlan plan;
        if (ok && GoldPlan::find(plan_id, plan))
            ok = plan.update_schedule();
    }
    if (!end_save(ok)) {
        save_failed(win);
        return false;
    }
    return true;
}

bool mark_gold_paid(wxWindow* win, const std::vector<int64>& asset_id_a)
{
    std::vector<GoldPiece> piece_a;
    double sum = 0.0;
    for (const int64& asset_id : asset_id_a) {
        const AssetData* asset_n = AssetModel::instance().get_idN_data_n(asset_id);
        if (!asset_n)
            continue;
        const AssetData asset_d = *asset_n;
        const GoldPiece piece = GoldPiece::find(asset_id);
        const double to_mark = piece.figures(asset_d).to_mark;
        if (to_mark <= 0)
            continue;
        piece_a.push_back(piece);
        sum += to_mark;
    }
    if (piece_a.empty()) {
        warn(win, _t("Nothing is left to pay for the selected entries."));
        return false;
    }
    const int count = static_cast<int>(piece_a.size());
    if (!confirm(win, wxString::Format(
        wxPLURAL(
            "%d entry (%s) will be marked as paid. No account changes.",
            "%d entries (%s in total) will be marked as paid. No account changes.",
            count
        ),
        count, CurrencyModel::instance().toCurrency(sum)
    )))
        return false;

    begin_save();
    bool ok = true;
    for (GoldPiece& piece : piece_a) {
        piece.m_is_paid_outside = true;
        ok = ok && piece.save();
    }
    if (!end_save(ok)) {
        save_failed(win);
        return false;
    }
    return true;
}

// -- run_gold_action

static bool edit_piece(wxWindow* win, int64 asset_id)
{
    GoldPieceDialog dlg(win, GoldPieceDialog::MODE_EDIT, asset_id);
    return dlg.ShowModal() == wxID_OK || dlg.is_att_opened();
}

static bool edit_digital_entry(wxWindow* win, int64 trx_id)
{
    const TrxLinkData* tl_n = TrxLinkModel::instance().get_trx_data_n(trx_id);
    const StockData* stock_n = tl_n
        ? StockModel::instance().get_idN_data_n(tl_n->m_ref_id) : nullptr;
    if (!stock_n)
        return false;
    DigitalGold gold;
    gold.m_account_id = stock_n->m_account_id_n;
    for (const DigitalGold::Entry& entry : gold.entries()) {
        if (entry.trx_d.m_id != trx_id)
            continue;
        if (entry.kind != DigitalGold::KIND_MINT)
            return DigitalGoldEntryDialog(win, gold.m_account_id, entry).ShowModal() == wxID_OK;
        // the details are with the item that was made
        for (const AssetData& asset_d : GoldPiece::find_all()) {
            if (GoldPiece::find(asset_d.m_id).m_mint_trx_id == trx_id)
                return edit_piece(win, asset_d.m_id);
        }
        warn(win, _t("The jewellery that was made of this gold was not found."));
        return false;
    }
    return false;
}

static bool run_plan(wxWindow* win, GoldAction action, const GoldPlan& plan)
{
    if (plan.account_n()->is_closed()) {
        warn(win, _t("This plan is closed."));
        return false;
    }
    const GoldPlan::State s = plan.state();
    switch (action) {
    case GoldAction::PLAN_EDIT:
        return GoldPlanEditDialog(win, &plan).ShowModal() == wxID_OK;
    case GoldAction::PLAN_PAY:
        if (s.complete) {
            warn(win, _t("All instalments of this plan are paid."));
            return false;
        }
        // one that was paid before may still have to be added
        if (s.is_used() && !confirm(win,
            _t("Money was taken out of this plan already, so no more instalments are asked for.")
        ))
            return false;
        return GoldPlanEntryDialog(win, plan, false).ShowModal() == wxID_OK;
    case GoldAction::PLAN_BONUS:
        return GoldPlanEntryDialog(win, plan, true).ShowModal() == wxID_OK;
    case GoldAction::PLAN_GAIN:
        if (s.paid_in + s.bonus_in < s_cent) {
            warn(win, _t("Nothing was paid into this plan yet."));
            return false;
        }
        return GoldPlanGainDialog(win, plan).ShowModal() == wxID_OK;
    default:
        if (s.balance < s_cent) {
            warn(win, _t("There is no money in this plan."));
            return false;
        }
        return GoldPieceDialog(win, GoldPieceDialog::MODE_NEW, plan.m_account_id)
            .ShowModal() == wxID_OK;
    }
}

bool run_gold_action(wxWindow* win, GoldAction action, int64 id)
{
    switch (action) {
    case GoldAction::PLAN_NEW:
        return GoldPlanEditDialog(win, nullptr).ShowModal() == wxID_OK;
    case GoldAction::PLAN_EDIT:
    case GoldAction::PLAN_PAY:
    case GoldAction::PLAN_BONUS:
    case GoldAction::PLAN_GAIN:
    case GoldAction::PLAN_BUY: {
        GoldPlan plan;
        return GoldPlan::find(id, plan) && run_plan(win, action, plan);
    }
    case GoldAction::DIGITAL_NEW:
        return DigitalGoldDialog(win).ShowModal() == wxID_OK;
    case GoldAction::DIGITAL_BUY:
    case GoldAction::DIGITAL_SELL:
    case GoldAction::DIGITAL_MINT: {
        bool has_open = false;
        for (const DigitalGold& gold : DigitalGold::find_all())
            has_open = has_open || gold.account_n()->is_open();
        if (!has_open) {
            warn(win, _t("Add your digital gold first."));
            return false;
        }
        if (action == GoldAction::DIGITAL_MINT)
            return GoldPieceDialog(win, GoldPieceDialog::MODE_MINT, id).ShowModal() == wxID_OK;
        return DigitalGoldEntryDialog(win, id, action == GoldAction::DIGITAL_SELL)
            .ShowModal() == wxID_OK;
    }
    case GoldAction::DIGITAL_EDIT:
        return edit_digital_entry(win, id);
    case GoldAction::DIGITAL_DELETE:
        return delete_digital_entry(win, id);
    case GoldAction::PIECE_NEW:
        return GoldPieceDialog(win, GoldPieceDialog::MODE_NEW, -1).ShowModal() == wxID_OK;
    case GoldAction::PIECE_GIVE:
        return GoldPieceDialog(win, GoldPieceDialog::MODE_GIVE, -1).ShowModal() == wxID_OK;
    case GoldAction::LISTS: {
        GoldListsDialog dlg(win);
        dlg.ShowModal();
        return dlg.is_changed();
    }
    case GoldAction::RATE: {
        GoldRateDialog dlg(win);
        dlg.ShowModal();
        dlg.savePercents();
        return dlg.is_changed();
    }
    default:
        break;
    }

    // an item that exists
    const AssetData* asset_n = AssetModel::instance().get_idN_data_n(id);
    if (!asset_n)
        return false;
    const AssetData asset_d = *asset_n;
    const GoldPiece piece = GoldPiece::find(id);
    const bool is_out = piece.is_out();
    switch (action) {
    case GoldAction::PIECE_EDIT:
        return edit_piece(win, id);
    case GoldAction::PIECE_OUT:
        if (piece.m_to_give) {
            warn(win, _t("This item was bought as a gift for someone. Edit it to change the person."));
            return false;
        }
        // the person and the date are with the other details
        if (is_out && piece.m_given)
            return edit_piece(win, id);
        // the details can be changed if the shop keeps the value
        if (is_out && !piece.m_is_melted) {
            warn(win, _t("This item was sold or returned already. To change it, undo that first."));
            return false;
        }
        return GoldPieceOutDialog(win, asset_d).ShowModal() == wxID_OK;
    case GoldAction::PIECE_OWNED:
        if (!is_out) {
            warn(win, piece.m_to_give
                ? _t("This item was bought as a gift for someone. To keep it, edit it and choose Bought.")
                : _t("This item is yours already.")
            );
            return false;
        }
        return own_piece_again(win, id);
    case GoldAction::PIECE_DELETE:
        return delete_piece(win, id);
    default:
        return false;
    }
}
