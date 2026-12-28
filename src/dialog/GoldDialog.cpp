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

#include "base/_constants.h"
#include "util/_simple.h"
#include "util/_util.h"
#include "util/mmDatePicker.h"
#include "util/mmNavigatorList.h"
#include "util/mmPath.h"
#include "util/mmTextCtrl.h"
#include "model/AssetModel.h"
#include "model/CategoryModel.h"
#include "model/Gold.h"
#include "model/GoldPlan.h"
#include "model/InfoModel.h"
#include "model/PayeeModel.h"
#include "model/SchedModel.h"
#include "model/StockHistoryModel.h"
#include "model/StockModel.h"
#include "model/TrxLinkModel.h"
#include "model/TrxModel.h"
#include "model/TrxShareModel.h"

static const wxString s_savepoint = "GOLD";
static const double s_cent = 0.005;
static const double s_gram = 0.00005;
static const int s_gram_precision = 4;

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
static void add_label(
    wxWindow* win, wxSizer* sizer, const wxString& text, bool is_needed = false
) {
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, text);
    if (is_needed)
        label->SetFont(win->GetFont().Bold());
    sizer->Add(label, g_flagsH);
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

// The notes are below the other fields of a box, over its whole width.
static wxTextCtrl* add_notes(const Box& box, const wxString& value = "")
{
    add_label(box.panel, box.grid, _t("Notes"));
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

// The accounts that can pay for gold: open money accounts of the currency.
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
        const auto type_id = AccountModel::type_id(account_d);
        if (account_d.m_id == plan_id || account_d.is_closed() ||
            GoldPlan::is_plan(account_d.m_id) ||
            account_d.m_currency_id != currency_id ||
            type_id == mmNavigatorItem::TYPE_ID_INVESTMENT ||
            type_id == mmNavigatorItem::TYPE_ID_ASSET ||
            type_id == mmNavigatorItem::TYPE_ID_SHARES
        )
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

// Check the date and the limits of an account that pays.
static bool can_pay(wxWindow* win, int64 account_id, const mmDate& date, double amount)
{
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(account_id);
    if (!account_n)
        return false;
    const AccountData account_d = *account_n;
    if (!is_date_allowed(win, account_d, date))
        return false;
    // asks the user, if the account goes below its limit
    SchedData limit_d = SchedData();
    limit_d.m_type       = TrxType(TrxType::e_withdrawal);
    limit_d.m_account_id = account_id;
    limit_d.m_amount     = amount;
    return SchedModel::instance().is_data_allowed(limit_d);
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

// Buy or sell digital gold.
class DigitalGoldEntryDialog : public wxDialog
{
private:
    const bool m_is_sell;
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

private:
    void onOk(wxCommandEvent& event);
};

DigitalGoldEntryDialog::DigitalGoldEntryDialog(
    wxWindow* parent_win, int64 account_id, bool is_sell
) :
    m_is_sell(is_sell)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_is_sell ? _t("Sell Digital Gold") : _t("Buy Digital Gold")
    );
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, add_box_row(this),
        m_is_sell ? _t("Sale Details") : _t("Purchase Details")
    );
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_label(panel, grid, _t("Digital Gold"));
    w_gold_choice = add_digital(panel, grid, m_gold_id_a, account_id);
    w_date_picker = add_date(panel, grid, _t("Date"));
    add_label(panel, grid, m_is_sell ? _t("Amount Received") : _t("Amount Paid"), true);
    w_amount_text = add_amount(panel, grid, currency_n, 0.0);
    mmToolTip(w_amount_text, m_is_sell
        ? _t("What came to your account")
        : _t("The total, with GST")
    );
    add_label(panel, grid, _t("Grams"), true);
    w_grams_text = add_grams(panel, grid, 0.0);
    add_label(panel, grid, m_is_sell ? _t("Received In") : _t("Pay From"));
    w_from_choice = add_from(panel, grid, m_from_id_a, -1, -1, currency_n->m_id);
    w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DigitalGoldEntryDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_amount_text->SetFocus();
}

void DigitalGoldEntryDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    DigitalGold gold;
    gold.m_account_id = chosen_id(w_gold_choice, m_gold_id_a);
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
    const int64 from_id = chosen_id(w_from_choice, m_from_id_a);
    if (from_id <= 0)
        return warn(this, _t("Choose the account."));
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

// Add the texts used in other pieces to a list.
static wxArrayString with_used(wxArrayString text_a, wxString GoldPiece::* field)
{
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const wxString text = GoldPiece::find(asset_d.m_id).*field;
        if (!text.empty() && text_a.Index(text, false) == wxNOT_FOUND)
            text_a.Add(text);
    }
    return text_a;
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

static void set_result(wxStaticText* label, const wxString& text)
{
    label->SetLabelText(text);
    // a long text makes the dialog wider, it is not cut off
    const int width = label->GetTextExtent(text).x + label->FromDIP(4);
    if (width > label->GetMinSize().x) {
        label->SetMinSize(wxSize(width, -1));
        label->InvalidateBestSize();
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
    bool isBalanceKept(const mmDate& date, double gain) const;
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

// The balance must not go below zero on any day because of the change.
bool GoldPlanGainDialog::isBalanceKept(const mmDate& date, double gain) const
{
    // date -> change before and after
    std::map<wxString, std::pair<double, double>> flow_m;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(m_plan.m_account_id)) {
        const double flow = trx_d.account_flow(m_plan.m_account_id);
        const bool is_entry = std::any_of(m_entry_a.begin(), m_entry_a.end(),
            [&trx_d](const TrxData& entry_d) { return entry_d.m_id == trx_d.m_id; }
        );
        std::pair<double, double>& day = flow_m[trx_d.m_date().isoDate()];
        day.first += flow;
        if (!is_entry)
            day.second += flow;
    }
    flow_m[date.isoDate()].second += gain;

    double before = m_plan.account_n()->m_open_balance;
    double after = before;
    for (const auto& day : flow_m) {
        before += day.second.first;
        after  += day.second.second;
        if (after < -s_cent && after < before - s_cent)
            return false;
    }
    return true;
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
    if (!isBalanceKept(date, gain))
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

// -- GoldPieceDialog

// Add a piece of jewellery or a coin: bought (also with a gold plan), received
// as a gift, or made of digital gold. It also changes the details of a piece.
class GoldPieceDialog : public wxDialog
{
public:
    enum MODE { MODE_NEW = 0, MODE_EDIT, MODE_MINT };

private:
    enum { HOW_BOUGHT = 0, HOW_GIFT };
    enum { PAY_PLAN = 0, PAY_ACCOUNT, PAY_SIZE = PAY_ACCOUNT + 3 };

    // One payment: a gold plan or an account, and an amount.
    struct Pay
    {
        wxArrayInt64 id_a;
        wxChoice*    w_choice = nullptr;
        mmTextCtrl*  w_text   = nullptr;
        bool         is_typed = false;  // otherwise the amount is suggested
    };

    const MODE m_mode;
    AssetData m_asset_d = AssetData();
    GoldPiece m_piece = GoldPiece();
    bool m_is_linked = false;       // it has payments from accounts
    double m_linked_paid = 0.0;     // without the digital gold
    double m_plan_balance = 0.0;
    wxArrayInt64 m_gold_id_a;
    Pay m_pay_a[PAY_SIZE];
    std::vector<mmTextCtrl*> m_number_a;    // the fields that may be blank

    // piece
    wxTextCtrl*   w_name_text      = nullptr;
    wxComboBox*   w_category_combo = nullptr;
    wxComboBox*   w_owner_combo    = nullptr;
    mmDatePicker* w_date_picker    = nullptr;
    wxChoice*     w_karat_choice   = nullptr;
    mmTextCtrl*   w_weight_text    = nullptr;
    mmTextCtrl*   w_gross_text     = nullptr;
    mmTextCtrl*   w_diamond_ct     = nullptr;
    mmTextCtrl*   w_diamond_text   = nullptr;
    mmTextCtrl*   w_stone_ct       = nullptr;
    mmTextCtrl*   w_stone_text     = nullptr;
    wxTextCtrl*   w_notes_text     = nullptr;
    // bill
    wxComboBox*   w_shop_combo     = nullptr;
    wxTextCtrl*   w_bill_no_text   = nullptr;
    mmTextCtrl*   w_rate_text      = nullptr;
    mmTextCtrl*   w_making_text    = nullptr;
    mmTextCtrl*   w_extra_text     = nullptr;
    mmTextCtrl*   w_discount_text  = nullptr;
    mmTextCtrl*   w_gst_text       = nullptr;
    mmTextCtrl*   w_price_text     = nullptr;
    mmTextCtrl*   w_total_text     = nullptr;
    wxStaticText* w_gold_label     = nullptr;
    wxStaticText* w_stones_label   = nullptr;
    wxStaticText* w_subtotal_label = nullptr;
    wxStaticText* w_taxable_label  = nullptr;
    wxStaticText* w_gst_label      = nullptr;
    wxStaticText* w_round_label    = nullptr;
    wxStaticText* w_total_label    = nullptr;
    // payment
    wxChoice*     w_how_choice     = nullptr;
    wxChoice*     w_gold_choice    = nullptr;
    mmTextCtrl*   w_grams_text     = nullptr;
    mmTextCtrl*   w_old_gold_text  = nullptr;
    mmTextCtrl*   w_cost_text      = nullptr;
    wxStaticText* w_left_label     = nullptr;
    wxStaticText* w_value_label    = nullptr;

public:
    // id: plan (new), asset (edit), or digital gold account (mint); or -1
    GoldPieceDialog(wxWindow* parent_win, MODE mode, int64 id);

private:
    void createControls(int64 id);
    void createPieceBox(wxSizer* row_sizer);
    void createBillBox(wxSizer* row_sizer);
    void createPaymentBox(wxSizer* row_sizer, int64 id);
    bool is_gift() const {
        return w_how_choice && w_how_choice->GetSelection() == HOW_GIFT;
    }
    auto typedPiece() const -> GoldPiece;
    void updatePlan();
    void updateBill();
    void onOk(wxCommandEvent& event);
    bool checkBill(const GoldPiece& piece);
    bool checkPlan(const mmDate& date, int64 plan_id, double amount);
    bool checkDigital(const mmDate& date, int64& gold_id, double& grams);
    bool saveNew(
        const mmDate& date, int64 plan_id, int64 gold_id, double grams,
        const std::vector<std::pair<int64, double>>& payment_a
    );
};

static const std::vector<double> s_karat_a = { 24, 22, 18, 14, 9, 0 };

GoldPieceDialog::GoldPieceDialog(wxWindow* parent_win, MODE mode, int64 id) :
    m_mode(mode)
{
    if (m_mode == MODE_EDIT) {
        m_asset_d = *AssetModel::instance().get_idN_data_n(id);
        m_piece = GoldPiece::find(id);
        m_is_linked = !TrxLinkModel::instance().find_ref_data_a(
            AssetModel::s_ref_type, id
        ).empty();
        m_linked_paid = GoldPiece::linked(m_asset_d).paid;
    }
    m_piece.m_is_minted = m_piece.m_is_minted || m_mode == MODE_MINT;

    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_mode == MODE_NEW  ? _t("Add Jewellery") :
        m_mode == MODE_EDIT ? _t("Edit Jewellery") :
                              _t("Make Coin or Jewellery")
    );
    createControls(id);
    finish_dialog(this);
    w_name_text->SetFocus();
}

void GoldPieceDialog::createControls(int64 id)
{
    wxSizer* row_sizer = add_box_row(this);
    createPieceBox(row_sizer);
    createBillBox(row_sizer);
    createPaymentBox(row_sizer, id);
    add_buttons(this, GetSizer());

    for (mmTextCtrl* text : {
        w_weight_text, w_gross_text, w_diamond_ct, w_diamond_text, w_stone_ct, w_stone_text,
        w_rate_text, w_making_text, w_extra_text, w_discount_text, w_gst_text,
        w_price_text, w_total_text, w_old_gold_text, w_cost_text
    }) {
        if (text)
            m_number_a.push_back(text);
    }
    auto bind_text = [this](mmTextCtrl* text) {
        text->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
            updateBill();
            event.Skip();
        });
        // a formula is worked out when the field is left
        text->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
            CallAfter(&GoldPieceDialog::updateBill);
            event.Skip();
        });
    };
    for (mmTextCtrl* text : m_number_a)
        bind_text(text);
    for (int i = 0; i < PAY_SIZE; ++i) {
        if (!m_pay_a[i].w_choice)
            continue;
        bind_text(m_pay_a[i].w_text);
        // it is called before the function above
        m_pay_a[i].w_text->Bind(wxEVT_TEXT, [this, i](wxCommandEvent& event) {
            m_pay_a[i].is_typed = true;
            event.Skip();
        });
        m_pay_a[i].w_choice->Bind(wxEVT_CHOICE, [this, i](wxCommandEvent&) {
            m_pay_a[i].is_typed = false;
            if (i == PAY_PLAN)
                updatePlan();
            updateBill();
        });
    }
    w_karat_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateBill(); });
    if (w_how_choice)
        w_how_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateBill(); });
    Bind(wxEVT_BUTTON, &GoldPieceDialog::onOk, this, wxID_OK);
    updatePlan();
    updateBill();
}

void GoldPieceDialog::createPieceBox(wxSizer* row_sizer)
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, row_sizer, _t("Jewellery Details"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_label(panel, grid, _t("Item Name"), true);
    w_name_text = add_text(panel, grid, m_asset_d.m_name);

    wxArrayString category_a;
    category_a.Add(_t("Necklace"));
    category_a.Add(_t("Earrings"));
    category_a.Add(_t("Ring"));
    category_a.Add(_t("Bangle"));
    category_a.Add(_t("Bracelet"));
    category_a.Add(_t("Chain"));
    category_a.Add(_t("Pendant"));
    category_a.Add(_t("Coin"));
    category_a.Add(_t("Other"));
    add_label(panel, grid, _t("Category"));
    w_category_combo = add_combo(panel, grid, m_piece.m_category,
        with_used(category_a, &GoldPiece::m_category)
    );
    add_label(panel, grid, _t("Belongs To"));
    w_owner_combo = add_combo(panel, grid, m_piece.m_owner,
        with_used(wxArrayString(), &GoldPiece::m_owner)
    );

    w_date_picker = add_date(panel, grid, _t("Date"));
    if (m_mode == MODE_EDIT) {
        mmDate date = m_asset_d.m_start_date;
        w_date_picker->setValue(date.dateTime());
        // the payments have this date
        w_date_picker->Enable(!m_is_linked);
    }

    add_label(panel, grid, _t("Purity"));
    w_karat_choice = new wxChoice(panel, wxID_ANY);
    for (double karat : s_karat_a) {
        w_karat_choice->Append(karat > 0 ? GoldPiece::karat_name(karat) : _t("Not Gold"));
        if (karat == m_piece.m_karat)
            w_karat_choice->SetSelection(static_cast<int>(w_karat_choice->GetCount()) - 1);
    }
    if (m_mode != MODE_EDIT)
        w_karat_choice->SetSelection(m_mode == MODE_MINT ? 0 : 1);
    grid->Add(w_karat_choice, g_flagsExpand);

    add_label(panel, grid, _t("Net Gold Weight (Grams)"), true);
    w_weight_text = add_grams(panel, grid, m_piece.m_weight);
    mmToolTip(w_weight_text, _t("Only the gold, without stones. The value today is worked out from it."));
    add_label(panel, grid, _t("Gross Weight (Grams)"));
    w_gross_text = add_grams(panel, grid, m_piece.m_gross);
    mmToolTip(w_gross_text, _t("The whole piece, with its stones"));

    add_label(panel, grid, _t("Diamonds (Carat)"));
    w_diamond_ct = add_number(panel, grid, m_piece.m_diamond_ct, 3);
    add_label(panel, grid, _t("Diamond Cost"));
    w_diamond_text = add_amount(panel, grid, currency_n, m_piece.m_diamond_cost);
    add_label(panel, grid, _t("Other Stones (Carat)"));
    w_stone_ct = add_number(panel, grid, m_piece.m_stone_ct, 3);
    add_label(panel, grid, _t("Other Stone Cost"));
    w_stone_text = add_amount(panel, grid, currency_n, m_piece.m_stone_cost);

    w_notes_text = add_notes(box, m_asset_d.m_notes);
}

void GoldPieceDialog::createBillBox(wxSizer* row_sizer)
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const bool is_minted = m_piece.m_is_minted;
    const Box box = add_box(this, row_sizer, is_minted ? _t("Bill for the Charges") : _t("Bill"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    // a piece bought with a plan comes from its jeweller, see updatePlan()
    add_label(panel, grid, _t("Shop"));
    w_shop_combo = add_combo(panel, grid, m_piece.m_shop,
        with_used(wxArrayString(), &GoldPiece::m_shop)
    );
    add_label(panel, grid, _t("Bill No."));
    w_bill_no_text = add_text(panel, grid, m_piece.m_bill_no);
    if (!is_minted) {
        add_label(panel, grid, _t("Gold Rate per Gram"));
        w_rate_text = add_amount(panel, grid, currency_n, m_piece.m_rate);
        mmToolTip(w_rate_text, _t("The rate on the bill, for the purity of this piece and not for 24K"));
    }
    add_label(panel, grid, _t("Making Charges"));
    w_making_text = add_amount(panel, grid, currency_n, m_piece.m_making);
    add_label(panel, grid, _t("Extra Cost"));
    w_extra_text = add_amount(panel, grid, currency_n, m_piece.m_extra);
    mmToolTip(w_extra_text, is_minted
        ? _t("Delivery, hallmark and other charges") : _t("Hallmark and other charges")
    );
    if (!is_minted) {
        add_label(panel, grid, _t("Price Before Discount"));
        w_price_text = add_amount(panel, grid, currency_n, m_piece.m_price);
        mmToolTip(w_price_text,
            _t("Use this if the bill does not show the cost of the stones. The stones are then what is left of this price after the gold, making charges and extra cost.")
        );
    }
    add_label(panel, grid, _t("Discount"));
    w_discount_text = add_amount(panel, grid, currency_n, m_piece.m_discount);
    add_label(panel, grid, _t("GST %"));
    w_gst_text = add_number(panel, grid, m_piece.m_gst, 2);
    add_label(panel, grid, _t("Bill Total"));
    w_total_text = add_amount(panel, grid, currency_n, m_piece.m_total);
    mmToolTip(w_total_text, _t("Leave it blank to work it out, rounded up to the next whole amount"));

    if (!is_minted)
        w_gold_label = add_result(panel, grid, _t("Gold Cost"));
    w_stones_label   = add_result(panel, grid, _t("Stone Cost"));
    w_subtotal_label = add_result(panel, grid, _t("Subtotal"));
    w_taxable_label  = add_result(panel, grid, _t("Taxable"));
    w_gst_label      = add_result(panel, grid, _t("GST"));
    w_round_label    = add_result(panel, grid, _t("Round Off"));
    w_total_label    = add_result(panel, grid, _t("Total"), true);
}

void GoldPieceDialog::createPaymentBox(wxSizer* row_sizer, int64 id)
{
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, row_sizer, _t("Payment"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    if (m_mode == MODE_MINT) {
        add_label(panel, grid, _t("Digital Gold"));
        w_gold_choice = add_digital(panel, grid, m_gold_id_a, id);
        w_gold_choice->SetMinSize(FromDIP(wxSize(180, -1)));
        add_label(panel, grid, _t("Digital Gold Used (Grams)"), true);
        w_grams_text = add_grams(panel, grid, 0.0);
        mmToolTip(w_grams_text, _t("These grams leave the digital gold at their average cost"));
    }
    else if (!m_is_linked) {
        add_label(panel, grid, _t("How You Got It"));
        w_how_choice = new wxChoice(panel, wxID_ANY);
        w_how_choice->Append(_t("Bought"));
        w_how_choice->Append(_t("Gift or Inherited"));
        // an earlier version did not keep it, but a gift had no cost
        const bool is_old_gift = m_mode == MODE_EDIT && !m_piece.m_has_origin &&
            m_piece.cost(m_asset_d) < s_cent;
        w_how_choice->SetSelection(m_piece.m_is_gift || is_old_gift ? HOW_GIFT : HOW_BOUGHT);
        grid->Add(w_how_choice, g_flagsExpand);
    }

    if (m_mode != MODE_EDIT) {
        add_label(panel, grid, m_mode == MODE_MINT ? _t("Charges Paid From") : _t("Paid From"));
        add_label(panel, grid, _t("Amount"));
        if (m_mode == MODE_NEW) {
            Pay& pay = m_pay_a[PAY_PLAN];
            pay.w_choice = new wxChoice(panel, wxID_ANY);
            pay.w_choice->Append(_t("No Gold Savings Plan"));
            pay.id_a.push_back(-1);
            pay.w_choice->SetSelection(0);
            for (const GoldPlan& plan : GoldPlan::find_all()) {
                const AccountData account_d = *plan.account_n();
                if (account_d.is_closed() || account_d.m_currency_id != currency_n->m_id)
                    continue;
                pay.w_choice->Append(account_d.m_name);
                pay.id_a.push_back(account_d.m_id);
                if (account_d.m_id == id)
                    pay.w_choice->SetSelection(static_cast<int>(pay.w_choice->GetCount()) - 1);
            }
            grid->Add(pay.w_choice, g_flagsExpand);
            pay.w_choice->SetMinSize(FromDIP(wxSize(180, -1)));
            pay.w_text = add_amount(panel, grid, currency_n, 0.0);
        }
        for (int i = PAY_ACCOUNT; i < PAY_SIZE; ++i) {
            Pay& pay = m_pay_a[i];
            pay.w_choice = add_from(panel, grid, pay.id_a, -1, -1, currency_n->m_id, _t("No Account"));
            pay.w_choice->SetMinSize(FromDIP(wxSize(180, -1)));
            pay.w_text = add_amount(panel, grid, currency_n, 0.0);
        }
    }
    else if (m_is_linked) {
        // these are changed in the accounts
        if (m_piece.m_is_minted)
            show_result(add_result(panel, grid, _t("Cost of the Digital Gold")),
                true, GoldPiece::linked(m_asset_d).digital
            );
        show_result(add_result(panel, grid, _t("Paid from My Accounts")), true, m_linked_paid);
    }

    if (!m_piece.m_is_minted) {
        add_label(panel, grid, _t("Old Gold in Exchange"));
        w_old_gold_text = add_amount(panel, grid, currency_n, m_piece.m_old_gold);
        mmToolTip(w_old_gold_text,
            _t("What the shop gave for old gold. It pays a part of the bill, but no account changes.")
        );
    }
    if (!m_piece.m_is_minted && !m_is_linked) {
        double cost = m_piece.m_typed_cost;
        if (cost <= 0 && !m_piece.bill().is_known)
            cost = std::max(m_asset_d.m_value, 0.0);
        add_label(panel, grid, _t("Cost, Without a Bill"));
        w_cost_text = add_amount(panel, grid, currency_n, cost);
        mmToolTip(w_cost_text,
            _t("What was paid, if you do not enter the bill or an account. It is not taken from any account.")
        );
    }
    w_left_label  = add_result(panel, grid, _t("Not from My Accounts"));
    w_value_label = add_result(panel, grid, _t("Value Today"), true);
}

// The piece as it is typed now. The fields that do not exist are blank.
GoldPiece GoldPieceDialog::typedPiece() const
{
    GoldPiece piece = m_piece;
    const int karat_i = w_karat_choice->GetSelection();
    // an asset added before may have no details yet
    piece.m_karat        = (karat_i >= 0) ? s_karat_a[karat_i] : 0.0;
    piece.m_weight       = (piece.m_karat > 0) ? live(w_weight_text) : 0.0;
    piece.m_gross        = live(w_gross_text);
    piece.m_category     = clean(w_category_combo);
    piece.m_owner        = clean(w_owner_combo);
    piece.m_is_gift      = is_gift();
    piece.m_shop         = clean(w_shop_combo);
    piece.m_bill_no      = clean(w_bill_no_text);
    piece.m_rate         = live(w_rate_text);
    piece.m_diamond_ct   = live(w_diamond_ct);
    piece.m_diamond_cost = live(w_diamond_text);
    piece.m_stone_ct     = live(w_stone_ct);
    piece.m_stone_cost   = live(w_stone_text);
    piece.m_making       = live(w_making_text);
    piece.m_extra        = live(w_extra_text);
    piece.m_discount     = std::abs(live(w_discount_text));
    piece.m_gst          = live(w_gst_text);
    piece.m_price        = live(w_price_text);
    piece.m_total        = live(w_total_text);
    piece.m_old_gold     = piece.m_is_gift ? 0.0 : live(w_old_gold_text);
    return piece;
}

void GoldPieceDialog::updatePlan()
{
    const Pay& pay = m_pay_a[PAY_PLAN];
    GoldPlan plan;
    m_plan_balance = 0.0;
    if (!GoldPlan::find(chosen_id(pay.w_choice, pay.id_a), plan))
        return;
    m_plan_balance = std::max(plan.state().balance, 0.0);
    if (clean(w_shop_combo).empty())
        w_shop_combo->SetValue(plan.account_n()->m_held_at);
}

// Work out the bill, and suggest the amounts that are still to be paid.
void GoldPieceDialog::updateBill()
{
    const GoldPiece piece = typedPiece();
    const GoldPiece::Bill b = piece.bill();
    show_result(w_gold_label,     b.has_parts && b.gold > 0, b.gold);
    show_result(w_stones_label,   b.stones > 0, b.stones);
    show_result(w_subtotal_label, b.has_parts, b.subtotal);
    show_result(w_taxable_label,  b.has_parts, b.taxable);
    show_result(w_gst_label,      b.has_parts, b.gst);
    show_result(w_round_label,    b.has_parts && b.is_known, b.round_off);
    show_result(w_total_label,    b.is_known, b.total);

    double paid = m_linked_paid + piece.m_old_gold;
    bool has_payment = false;
    for (Pay& pay : m_pay_a) {
        if (!pay.w_choice)
            continue;
        pay.w_choice->Enable(!piece.m_is_gift);
        const bool is_used = !piece.m_is_gift && chosen_id(pay.w_choice, pay.id_a) > 0;
        pay.w_text->Enable(is_used);
        has_payment = has_payment || is_used;
        if (!is_used) {
            pay.is_typed = false;
            pay.w_text->ChangeValue("");
        }
        else if (pay.is_typed)
            paid += live(pay.w_text);
    }
    for (int i = 0; i < PAY_SIZE; ++i) {
        Pay& pay = m_pay_a[i];
        if (!pay.w_choice || pay.is_typed || !pay.w_text->IsEnabled())
            continue;
        double amount = b.is_known ? std::max(b.total - paid, 0.0) : 0.0;
        if (i == PAY_PLAN)
            amount = b.is_known ? std::min(amount, m_plan_balance) : m_plan_balance;
        amount = std::round(amount * 100.0) / 100.0;
        paid += amount;
        // this does not send an event
        pay.w_text->ChangeValue(amount >= s_cent
            ? CurrencyModel::instance().toString(amount, CurrencyModel::instance().get_base_data_n())
            : wxString("")
        );
    }

    if (w_old_gold_text)
        w_old_gold_text->Enable(!piece.m_is_gift);
    if (w_cost_text)
        w_cost_text->Enable(!piece.m_is_gift && !b.is_known && !has_payment);
    show_result(w_left_label, !piece.m_is_gift && b.is_known, b.total - paid);

    const double rate = GoldRate::today();
    if (piece.pure_grams() > 0 && rate <= 0)
        set_result(w_value_label, _t("No gold rate yet"));
    else
        show_result(w_value_label, piece.pure_grams() > 0 || b.stones > 0,
            piece.gold_value(rate) + piece.stone_value()
        );
}

bool GoldPieceDialog::checkBill(const GoldPiece& piece)
{
    if (piece.m_karat > 0 && piece.m_weight < s_gram) {
        warn(this, _t("Enter the weight of the gold."));
        return false;
    }
    if (piece.m_gross > 0 && piece.m_weight > piece.m_gross + s_gram) {
        warn(this, _t("The net gold weight is more than the gross weight."));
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
    return true;
}

bool GoldPieceDialog::checkPlan(const mmDate& date, int64 plan_id, double amount)
{
    GoldPlan plan;
    if (!GoldPlan::find(plan_id, plan))
        return false;
    const GoldPlan::State s = plan.state();
    const AccountData account_d = *plan.account_n();
    if (amount > s.balance + s_cent ||
        amount > AccountModel::instance().get_data_balance_to_date(account_d, date) + s_cent
    ) {
        warn(this, _t("The plan does not have this much money on this date. If the jeweller gives more than the balance, first add it with Add Gain or Loss."));
        return false;
    }
    if (!is_date_allowed(this, account_d, date))
        return false;
    if (!s.complete && !confirm(this, _t("Not all instalments of this plan are paid.")))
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
    double cost = 0.0;
    for (mmTextCtrl* text : m_number_a) {
        double value = 0.0;
        // a discount may be typed with a minus
        if (text->IsEnabled() && !check_optional(text, value, text != w_discount_text))
            return;
        if (text == w_cost_text && text->IsEnabled())
            cost = value;
    }
    updateBill();
    GoldPiece piece = typedPiece();
    if (!checkBill(piece))
        return;

    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date > mmDate::today() && (m_mode != MODE_EDIT || date != m_asset_d.m_start_date))
        return warn(this, _t("The date is in the future."));
    if (piece.is_out() && date.isoDate() > piece.m_out_date)
        return warn(this, _t("The date is after the item was sold or given."));

    // payments; the same account may be on two lines
    int64 plan_id = -1;
    double plan_amount = 0.0;
    double paid = m_linked_paid + piece.m_old_gold;
    std::vector<std::pair<int64, double>> payment_a;
    for (int i = 0; i < PAY_SIZE; ++i) {
        const Pay& pay = m_pay_a[i];
        if (!pay.w_choice || !pay.w_text->IsEnabled())
            continue;
        const int64 pay_id = chosen_id(pay.w_choice, pay.id_a);
        double amount = 0.0;
        if (!check_optional(pay.w_text, amount))
            return;
        if (amount < s_cent)
            return warn(this, wxString::Format(
                _t("Enter the amount paid from \"%s\"."), AccountModel::instance().get_id_name(pay_id)
            ));
        paid += amount;
        if (i == PAY_PLAN) {
            plan_id = pay_id;
            plan_amount = amount;
        }
        auto it = std::find_if(payment_a.begin(), payment_a.end(),
            [pay_id](const std::pair<int64, double>& payment) { return payment.first == pay_id; }
        );
        if (it != payment_a.end())
            it->second += amount;
        else
            payment_a.push_back({ pay_id, amount });
    }
    const GoldPiece::Bill b = piece.bill();
    if (!piece.m_is_gift && b.is_known && paid - b.total >= 1.0 - s_cent)
        return warn(this, wxString::Format(
            _t("The payments (%s) are more than the bill (%s)."),
            CurrencyModel::instance().toCurrency(paid),
            CurrencyModel::instance().toCurrency(b.total)
        ));

    m_asset_d.m_type       = AssetType(AssetType::e_jewellery);
    m_asset_d.m_name       = name;
    m_asset_d.m_start_date = date;
    m_asset_d.m_notes      = clean(w_notes_text);
    if (piece.m_is_gift) {
        if (piece.m_typed_cost > 0 || m_piece.bill().is_known)
            m_asset_d.m_value = 0.0;
        piece.m_typed_cost = 0.0;
    }
    else if (w_cost_text && w_cost_text->IsEnabled()) {
        piece.m_typed_cost = cost;
        m_asset_d.m_value  = cost;
    }
    else if (w_cost_text && b.is_known) {
        // only what was typed is stored
        m_asset_d.m_value = piece.m_total;
    }

    if (m_mode == MODE_EDIT) {
        begin_save();
        const bool ok = AssetModel::instance().save_data_n(m_asset_d) && piece.save();
        if (!end_save(ok))
            return save_failed(this);
        return EndModal(wxID_OK);
    }

    int64 gold_id = -1;
    double grams = 0.0;
    if (m_mode == MODE_MINT && !checkDigital(date, gold_id, grams))
        return;
    if (plan_id > 0 && !checkPlan(date, plan_id, plan_amount))
        return;
    for (const auto& payment : payment_a) {
        if (payment.first != plan_id && !can_pay(this, payment.first, date, payment.second))
            return;
    }

    const GoldPiece old_piece = m_piece;
    m_piece = piece;
    if (!saveNew(date, plan_id, gold_id, grams, payment_a)) {
        m_asset_d.m_id = -1;
        m_piece = old_piece;
        return save_failed(this);
    }
    EndModal(wxID_OK);
}

bool GoldPieceDialog::saveNew(
    const mmDate& date, int64 plan_id, int64 gold_id, double grams,
    const std::vector<std::pair<int64, double>>& payment_a
) {
    const wxString notes = m_asset_d.m_notes;
    begin_save();
    bool ok = AssetModel::instance().add_data_n(m_asset_d) != nullptr;
    m_piece.m_asset_id = m_asset_d.m_id;

    int64 payee_id = -1, category_id = -1;
    if (gold_id > 0 || !payment_a.empty()) {
        payee_id = GoldPlan::payee(m_piece.m_shop.empty() ? _t("Jeweller") : m_piece.m_shop);
        category_id = GoldPlan::purchase_category();
        ok = ok && payee_id > 0 && category_id > 0;
    }
    double paid = 0.0;
    auto pay = [&](int64 account_id, double amount) {
        paid += amount;
        TrxData trx_d = new_trx(TrxType::e_withdrawal, date, account_id, amount, notes);
        trx_d.m_payee_id_n    = payee_id;
        trx_d.m_category_id_n = category_id;
        trx_d.m_number        = m_asset_d.m_name;
        return save_asset_trx(trx_d, m_asset_d.m_id);
    };

    if (ok && gold_id > 0) {
        // The grams leave at their cost, and the same money pays for the item:
        // there is no gain, and no money is left in the account.
        DigitalGold gold;
        gold.m_account_id = gold_id;
        const DigitalGold::Held now = gold.held();
        const double held = now.grams;
        const double cost = (held > 0)
            ? std::round(now.cost * std::min(grams / held, 1.0) * 100.0) / 100.0
            : 0.0;
        TrxData out_d = new_trx(TrxType::e_deposit, date, gold_id, cost, notes);
        out_d.m_payee_id_n    = payee_id;
        out_d.m_category_id_n = category_id;
        out_d.m_number        = m_asset_d.m_name;
        ok = cost > 0 && gold.add_entry(out_d, -grams);
        m_piece.m_mint_trx_id = out_d.m_id;
        ok = ok && pay(gold_id, cost);
    }
    for (const auto& payment : payment_a)
        ok = ok && pay(payment.first, payment.second);
    if (ok && paid > 0) {
        m_asset_d.m_value = paid;
        ok = AssetModel::instance().save_data_n(m_asset_d) != nullptr;
    }
    ok = ok && m_piece.save();

    // nothing is left in the plan: it is finished
    GoldPlan plan;
    if (ok && GoldPlan::find(plan_id, plan) && plan.state().balance < s_cent) {
        AccountData account_d = *plan.account_n();
        account_d.m_status = AccountStatus(AccountStatus::e_closed);
        ok = AccountModel::instance().save_data_n(account_d) != nullptr;
        ok = ok && plan.update_schedule();
    }
    return end_save(ok);
}

// -- GoldPieceOutDialog

// Sell a piece, or give it away.
class GoldPieceOutDialog : public wxDialog
{
private:
    AssetData m_asset_d;
    wxArrayInt64 m_to_id_a;

    wxChoice*     w_how_choice  = nullptr;
    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_amount_text = nullptr;
    wxChoice*     w_to_choice   = nullptr;
    wxTextCtrl*   w_buyer_text  = nullptr;
    wxTextCtrl*   w_notes_text  = nullptr;

public:
    GoldPieceOutDialog(wxWindow* parent_win, const AssetData& asset_d);

private:
    void onOk(wxCommandEvent& event);
};

GoldPieceOutDialog::GoldPieceOutDialog(wxWindow* parent_win, const AssetData& asset_d) :
    m_asset_d(asset_d)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Sell or Give Away"));
    const CurrencyData* currency_n = CurrencyModel::instance().get_base_data_n();
    const Box box = add_box(this, add_box_row(this), _t("Sale or Gift Details"));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Item Name"), m_asset_d.m_name);
    add_label(panel, grid, _t("What Happened"));
    w_how_choice = new wxChoice(panel, wxID_ANY);
    w_how_choice->Append(_t("Sold"));
    w_how_choice->Append(_t("Given as a Gift"));
    w_how_choice->SetSelection(0);
    grid->Add(w_how_choice, g_flagsExpand);
    w_date_picker = add_date(panel, grid, _t("Date"));
    add_label(panel, grid, _t("Amount Received"));
    w_amount_text = add_amount(panel, grid, currency_n, 0.0);
    add_label(panel, grid, _t("Received In"));
    w_to_choice = add_from(panel, grid, m_to_id_a, -1, -1, currency_n->m_id);
    add_label(panel, grid, _t("To Whom"));
    w_buyer_text = add_text(panel, grid, "");
    w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    w_how_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        const bool is_sold = (w_how_choice->GetSelection() == 0);
        w_amount_text->Enable(is_sold);
        w_to_choice->Enable(is_sold);
    });
    Bind(wxEVT_BUTTON, &GoldPieceOutDialog::onOk, this, wxID_OK);
    finish_dialog(this);
}

void GoldPieceOutDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const bool is_sold = (w_how_choice->GetSelection() == 0);
    const mmDate date = mmDate(w_date_picker->GetValue());
    if (date < m_asset_d.m_start_date)
        return warn(this, _t("The date is before you got this item."));
    if (date > mmDate::today())
        return warn(this, _t("The date is in the future."));

    double amount = 0.0;
    const int64 to_id = chosen_id(w_to_choice, m_to_id_a);
    if (is_sold) {
        if (!w_amount_text->checkValue(amount))
            return;
        if (amount < s_cent)
            return warn(this, _t("Enter the amount."));
        if (to_id <= 0)
            return warn(this, _t("Choose the account."));
        const AccountData to_d = *AccountModel::instance().get_idN_data_n(to_id);
        if (!is_date_allowed(this, to_d, date))
            return;
    }
    const wxString whom = clean(w_buyer_text);
    const wxString notes = clean(w_notes_text);

    begin_save();
    bool ok = true;
    if (is_sold) {
        TrxData trx_d = new_trx(TrxType::e_deposit, date, to_id, amount, notes);
        trx_d.m_payee_id_n    = GoldPlan::payee(whom.empty() ? _t("Jeweller") : whom);
        trx_d.m_category_id_n = GoldPlan::purchase_category();
        trx_d.m_number        = m_asset_d.m_name;
        ok = trx_d.m_payee_id_n > 0 && trx_d.m_category_id_n > 0 &&
            save_asset_trx(trx_d, m_asset_d.m_id);
    }
    for (const wxString& text : { is_sold ? wxString("") : whom, notes }) {
        if (!text.empty())
            m_asset_d.m_notes += (m_asset_d.m_notes.empty() ? "" : "\n") + text;
    }
    m_asset_d.m_status = AssetStatus(AssetStatus::e_closed);
    ok = ok && AssetModel::instance().save_data_n(m_asset_d);

    GoldPiece piece = GoldPiece::find(m_asset_d.m_id);
    piece.m_out_date = date.isoDate();
    piece.m_given    = !is_sold;
    ok = ok && piece.save();
    if (!end_save(ok))
        return save_failed(this);
    EndModal(wxID_OK);
}

// -- GoldRateDialog

// The gold rates that the user has entered. There is no download.
class GoldRateDialog : public wxDialog
{
private:
    std::vector<int64> m_id_a;
    bool m_changed = false;

    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_rate_text   = nullptr;
    wxListCtrl*   w_list        = nullptr;
    wxButton*     w_delete_btn  = nullptr;
    wxSpinCtrl*   w_resale_spin = nullptr;

public:
    explicit GoldRateDialog(wxWindow* parent_win);
    bool is_changed() const { return m_changed; }
    // after the dialog was closed
    void saveResale();

private:
    void fillList();
    void onAdd();
    void onDelete();
};

GoldRateDialog::GoldRateDialog(wxWindow* parent_win)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Gold Rate"));
    const Box box = add_box(this, add_box_row(this), _t("Gold Rate History"));
    wxFlexGridSizer* grid = box.grid;
    wxWindow* panel = box.panel;

    // the list is above the fields, as for the prices of a stock
    w_list = new wxListCtrl(box.frame, wxID_ANY, wxDefaultPosition,
        FromDIP(wxSize(320, 220)), wxLC_REPORT | wxLC_SINGLE_SEL
    );
    w_list->InsertColumn(0, _t("Date"), wxLIST_FORMAT_LEFT, FromDIP(100));
    w_list->InsertColumn(1, _t("24K"), wxLIST_FORMAT_RIGHT, FromDIP(98));
    w_list->InsertColumn(2, _t("22K"), wxLIST_FORMAT_RIGHT, FromDIP(98));
    box.sizer->Insert(0, w_list, g_flagsExpand);
    w_list->MoveBeforeInTabOrder(box.panel);

    w_date_picker = add_date(panel, grid, _t("Date"));
    add_label(panel, grid, _t("24K Rate per Gram"), true);
    w_rate_text = add_amount(panel, grid,
        CurrencyModel::instance().get_base_data_n(), GoldRate::today()
    );
    mmToolTip(w_rate_text, _t("Other purities are worked out from the 24K rate"));

    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    box.sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    w_delete_btn = new wxButton(box.frame, wxID_ANY, _t("&Delete "));
    mmToolTip(w_delete_btn, _t("Delete the selected rate"));
    btn_sizer->Add(w_delete_btn, g_flagsH);
    wxButton* add_btn = new wxButton(box.frame, wxID_ANY, _t("&Add "));
    mmToolTip(add_btn, _t("Save the rate of this date"));
    btn_sizer->Add(add_btn, g_flagsH);

    const Box stone_box = add_box(this, GetSizer(), _t("Diamonds and Other Stones"));
    add_label(stone_box.panel, stone_box.grid, _t("Resale Value (% of Cost)"));
    w_resale_spin = new wxSpinCtrl(stone_box.panel, wxID_ANY, "",
        wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, GoldPiece::stone_resale()
    );
    mmToolTip(w_resale_spin,
        _t("How much of the cost of the stones counts in the value of your jewellery today")
    );
    stone_box.grid->Add(w_resale_spin, g_flagsExpand);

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
    fillList();
    finish_dialog(this);
    w_rate_text->SetFocus();
}

void GoldRateDialog::saveResale()
{
    const int percent = w_resale_spin->GetValue();
    if (percent == GoldPiece::stone_resale())
        return;
    begin_save();
    if (!end_save(GoldPiece::save_stone_resale(percent)))
        return save_failed(this);
    m_changed = true;
}

void GoldRateDialog::fillList()
{
    w_list->DeleteAllItems();
    m_id_a.clear();
    for (const StockHistoryData& sh_d : StockHistoryModel::instance().find_data_a(
        StockHistoryCol::WHERE_SYMBOL(OP_EQ, GoldRate::SYMBOL),
        TableClause::ORDERBY(StockHistoryCol::NAME_DATE, true)
    )) {
        const long row = static_cast<long>(m_id_a.size());
        w_list->InsertItem(row, mmGetDateForDisplay(sh_d.m_date.isoDate()));
        w_list->SetItem(row, 1, CurrencyModel::instance().toCurrency(sh_d.m_price));
        w_list->SetItem(row, 2, CurrencyModel::instance().toCurrency(sh_d.m_price * 22.0 / 24.0));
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
    begin_save();
    if (!end_save(GoldRate::save(date, rate)))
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

// Undo a sale or a gift.
static bool own_piece_again(wxWindow* win, int64 asset_id)
{
    if (!confirm(win, _t("The item counts as yours again. If it was sold, the money received is removed from the account.")))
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
    piece.m_out_date = "";
    piece.m_given    = false;
    AssetData asset_d = *AssetModel::instance().get_idN_data_n(asset_id);
    asset_d.m_status = AssetStatus(AssetStatus::e_open);
    asset_d.m_value  = piece.paid(asset_d, GoldPiece::linked(asset_d));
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
    if (piece.is_out()) {
        warn(win, _t("This item was sold or given. Mark it as owned first."));
        return false;
    }
    const auto tl_a = TrxLinkModel::instance().find_ref_data_a(AssetModel::s_ref_type, asset_id);
    std::vector<int64> plan_id_a;
    for (const TrxLinkData& tl_d : tl_a) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(tl_d.m_trx_id);
        if (!trx_n)
            continue;
        const AccountData* account_n = AccountModel::instance().get_idN_data_n(trx_n->m_account_id);
        if (account_n && account_n->is_locked_for(trx_n->m_date())) {
            warn(win, wxString::Format(
                _t("The account \"%s\" is locked for this date."), account_n->m_name
            ));
            return false;
        }
        if (GoldPlan::is_plan(trx_n->m_account_id))
            plan_id_a.push_back(trx_n->m_account_id);
    }
    if (!confirm(win, tl_a.empty()
        ? _t("The item will be deleted.")
        : _t("The item will be deleted. What was paid for it goes back to the accounts, the gold savings plan, or the digital gold.")
    ))
        return false;

    begin_save();
    bool ok = AssetModel::instance().purge_id_dep(asset_id) &&
        AssetModel::instance().purge_id(asset_id) &&
        GoldPiece::remove(asset_id);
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
    }
    if (!end_save(ok)) {
        save_failed(win);
        return false;
    }
    return true;
}

// -- run_gold_action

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
    case GoldAction::DIGITAL_DELETE:
        return delete_digital_entry(win, id);
    case GoldAction::PIECE_NEW:
        return GoldPieceDialog(win, GoldPieceDialog::MODE_NEW, -1).ShowModal() == wxID_OK;
    case GoldAction::RATE: {
        GoldRateDialog dlg(win);
        dlg.ShowModal();
        dlg.saveResale();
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
    const bool is_out = GoldPiece::find(id).is_out();
    switch (action) {
    case GoldAction::PIECE_EDIT:
        return GoldPieceDialog(win, GoldPieceDialog::MODE_EDIT, id).ShowModal() == wxID_OK;
    case GoldAction::PIECE_OUT:
        if (is_out) {
            warn(win, _t("This item was sold or given already."));
            return false;
        }
        return GoldPieceOutDialog(win, asset_d).ShowModal() == wxID_OK;
    case GoldAction::PIECE_OWNED:
        if (!is_out) {
            warn(win, _t("This item is yours already."));
            return false;
        }
        return own_piece_again(win, id);
    case GoldAction::PIECE_DELETE:
        return delete_piece(win, id);
    default:
        return false;
    }
}
