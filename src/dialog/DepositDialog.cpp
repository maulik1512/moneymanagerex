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

#include "DepositDialog.h"

#include <algorithm>
#include <cmath>

#include <wx/checkbox.h>
#include <wx/msgdlg.h>
#include <wx/spinctrl.h>
#include <wx/statline.h>

#include "base/_constants.h"
#include "util/_simple.h"
#include "util/_util.h"
#include "util/mmDatePicker.h"
#include "util/mmNavigatorList.h"
#include "util/mmPath.h"
#include "util/mmTextCtrl.h"
#include "model/AssetModel.h"
#include "model/AttachmentModel.h"
#include "model/CategoryModel.h"
#include "model/DepositAccount.h"
#include "model/GoldPlan.h"
#include "model/InfoModel.h"
#include "model/PayeeModel.h"
#include "model/SchedModel.h"
#include "model/StockHistoryModel.h"
#include "model/StockModel.h"
#include "model/TrxLinkModel.h"
#include "model/TrxModel.h"
#include "model/TrxShareModel.h"

namespace {

const wxString s_savepoint = "DEPOSIT";
const double s_cent = 0.005;

// -- helpers

void begin_save()
{
    AccountModel::instance().db_savepoint(s_savepoint);
}

// Keep everything that was saved since begin_save(), or nothing.
bool end_save(bool ok)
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

void warn(wxWindow* win, const wxString& message)
{
    mmErrorDialogs::MessageWarning(win, message, _t("Deposits & Provident Funds"));
}

bool confirm(wxWindow* win, const wxString& message)
{
    return wxMessageBox(message + "\n\n" + _t("Do you want to continue?"),
        _t("Deposits & Provident Funds"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, win
    ) == wxYES;
}

void save_failed(wxWindow* win)
{
    mmErrorDialogs::MessageError(win,
        _t("It could not be saved. Nothing was changed."),
        _t("Deposits & Provident Funds")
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

Box add_box(wxDialog* dlg, wxSizer* sizer, const wxString& title)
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
wxStaticText* add_label(wxWindow* win, wxSizer* sizer, const wxString& text, bool is_needed = false)
{
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, text);
    if (is_needed)
        label->SetFont(win->GetFont().Bold());
    sizer->Add(label, g_flagsH);
    return label;
}

// A field that cannot be changed.
wxStaticText* add_fixed(wxWindow* win, wxSizer* sizer, const wxString& text, const wxString& value)
{
    add_label(win, sizer, text);
    wxStaticText* label = new wxStaticText(win, wxID_STATIC, "");
    label->SetFont(win->GetFont().Bold());
    label->SetLabelText(value);
    sizer->Add(label, g_flagsH);
    return label;
}

// An amount is blank until something was entered.
mmTextCtrl* add_amount(wxWindow* win, wxSizer* sizer, const CurrencyData* currency_n, double value)
{
    mmTextCtrl* text = new mmTextCtrl(win, wxID_ANY, "",
        wxDefaultPosition, win->FromDIP(wxSize(180, -1)), wxALIGN_RIGHT | wxTE_PROCESS_ENTER, currency_n
    );
    if (value != 0.0)
        text->SetValue(value, currency_n);
    sizer->Add(text, g_flagsExpand);
    return text;
}

mmTextCtrl* add_number(wxWindow* win, wxSizer* sizer, double value, int precision)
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

wxTextCtrl* add_text(wxWindow* win, wxSizer* sizer, const wxString& value)
{
    wxTextCtrl* text = new wxTextCtrl(win, wxID_ANY, value);
    sizer->Add(text, g_flagsExpand);
    return text;
}

// The notes are below the other fields of a box, over its whole width.
wxTextCtrl* add_notes(const Box& box, const wxString& value = "")
{
    add_label(box.panel, box.grid, _t("Notes"));
    box.grid->AddSpacer(0);
    wxTextCtrl* text = new wxTextCtrl(box.frame, wxID_ANY, value,
        wxDefaultPosition, box.frame->FromDIP(wxSize(220, 70)), wxTE_MULTILINE
    );
    box.sizer->Add(text, 1, wxGROW | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    return text;
}

mmDatePicker* add_date(wxWindow* win, wxSizer* sizer, const wxString& label, bool is_needed = false)
{
    add_label(win, sizer, label, is_needed);
    mmDatePicker* picker = new mmDatePicker(win, wxID_ANY);
    sizer->Add(picker->mmGetLayout(false));
    return picker;
}

wxString clean(const wxTextCtrl* text)
{
    return text->GetValue().Trim().Trim(false);
}

// A field that may be left blank, which means 0.
bool check_optional(mmTextCtrl* text, double& value, bool positive = true)
{
    value = 0.0;
    return clean(text).empty() || text->checkValue(value, positive);
}

// Can this account pay, or receive? It is an open money account of the currency,
// and not a deposit or a gold plan.
bool can_be_from(const AccountData& account_d, int64 currency_id)
{
    const auto type_id = AccountModel::type_id(account_d);
    return account_d.is_open() &&
        !GoldPlan::is_plan(account_d.m_id) &&
        !DepositAccount::is_deposit(account_d.m_id) &&
        account_d.m_currency_id == currency_id &&
        type_id != mmNavigatorItem::TYPE_ID_INVESTMENT &&
        type_id != mmNavigatorItem::TYPE_ID_ASSET &&
        type_id != mmNavigatorItem::TYPE_ID_SHARES;
}

// none: the text of a first item that is not an account; it has the id -1
wxChoice* add_from(
    wxWindow* win, wxSizer* sizer, wxArrayInt64& id_a,
    int64 selected_id, int64 currency_id, const wxString& none = ""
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
        if (!can_be_from(account_d, currency_id))
            continue;
        id_a.push_back(account_d.m_id);
        choice->Append(account_d.m_name);
        if (account_d.m_id == selected_id)
            choice->SetSelection(static_cast<int>(choice->GetCount()) - 1);
    }
    if (none.empty() && choice->GetSelection() == wxNOT_FOUND && choice->GetCount() > 0)
        choice->SetSelection(0);
    sizer->Add(choice, g_flagsExpand);
    return choice;
}

int64 chosen_id(const wxChoice* choice, const wxArrayInt64& id_a)
{
    const int i = choice ? choice->GetSelection() : wxNOT_FOUND;
    return (i >= 0 && i < static_cast<int>(id_a.size())) ? id_a[i] : int64(-1);
}

// A new entry must not be before the account was opened or in a locked period.
bool is_date_allowed(wxWindow* win, const AccountData& account_d, const mmDate& date)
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
bool is_limit_kept(int64 account_id, double amount)
{
    SchedData limit_d = SchedData();
    limit_d.m_type       = TrxType(TrxType::e_withdrawal);
    limit_d.m_account_id = account_id;
    limit_d.m_amount     = amount;
    return SchedModel::instance().is_data_allowed(limit_d);
}

// Check the date and the limits of an account that pays.
bool can_pay(wxWindow* win, int64 account_id, const mmDate& date, double amount)
{
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(account_id);
    if (!account_n)
        return false;
    const AccountData account_d = *account_n;
    return is_date_allowed(win, account_d, date) && is_limit_kept(account_id, amount);
}

TrxData new_trx(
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

// A transfer between two accounts of the same currency: the user's money in
// another place, not an income or expense.
bool save_transfer(const mmDate& date, int64 from_id, int64 to_id, double amount, const wxString& notes)
{
    if (amount < s_cent)
        return true;
    TrxData trx_d = new_trx(TrxType::e_transfer, date, from_id, amount, notes);
    trx_d.m_to_account_id_n = to_id;
    return TrxModel::instance().save_trx_n(trx_d) != nullptr;
}

// A deposit or a withdrawal of an account, with a category.
bool save_entry(
    mmChoiceId type_id, const mmDate& date, int64 account_id, double amount,
    int64 category_id, int64 payee_id, const wxString& notes
) {
    if (category_id <= 0 || payee_id <= 0)
        return false;
    TrxData trx_d = new_trx(type_id, date, account_id, amount, notes);
    trx_d.m_payee_id_n    = payee_id;
    trx_d.m_category_id_n = category_id;
    return TrxModel::instance().save_trx_n(trx_d) != nullptr;
}

void add_buttons(wxDialog* dlg, wxSizer* sizer)
{
    sizer->Add(new wxStaticLine(dlg, wxID_ANY), 0, wxEXPAND | wxALL, 1);
    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(btn_sizer, wxSizerFlags(g_flagsV).Center());
    btn_sizer->Add(new wxButton(dlg, wxID_OK, _t("&OK ")), g_flagsV);
    btn_sizer->Add(new wxButton(dlg, wxID_CANCEL, _t("&Cancel ")), g_flagsV);
}

void finish_dialog(wxDialog* dlg)
{
    dlg->GetSizer()->Fit(dlg);
    dlg->SetInitialSize();
    dlg->GetSizer()->SetSizeHints(dlg);
    dlg->SetIcon(mmPath::getProgramIcon());
    dlg->Centre();
    mmThemeAutoColour(dlg);
}

wxSizer* add_box_row(wxDialog* dlg)
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    dlg->SetSizer(main_sizer);
    wxBoxSizer* row_sizer = new wxBoxSizer(wxHORIZONTAL);
    main_sizer->Add(row_sizer, g_flagsV);
    return row_sizer;
}

wxString money(const AccountData& account_d, double value)
{
    return AccountModel::instance().value_number_currency(account_d, value);
}

// what was put in: the opening balance and the transfers into the account
double put_in_of(int64 account_id)
{
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(account_id);
    double put_in = account_n ? account_n->m_open_balance : 0.0;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(account_id)) {
        const double flow = trx_d.account_flow(account_id);
        if (trx_d.is_transfer() && flow > 0)
            put_in += flow;
    }
    return put_in;
}

// -- TenureControls

// The tenure (years, months and days) and the maturity date, always in step, as in
// Tijori: choosing a tenure fills in the maturity date, and choosing a date corrects
// the tenure. When the start date moves, the tenure stays and the maturity date
// follows. Only the maturity date is saved. An optional maturity date (PPF) has a
// check box instead of the tenure.
class TenureControls
{
private:
    wxSpinCtrl*   w_year_spin       = nullptr;
    wxSpinCtrl*   w_month_spin      = nullptr;
    wxSpinCtrl*   w_day_spin        = nullptr;
    mmDatePicker* w_maturity_picker = nullptr;
    wxCheckBox*   w_known_check     = nullptr;
    mmDatePicker* w_start_picker    = nullptr;
    mmDate        m_start           = mmDate::invalid();
    bool          m_is_set          = false;
    bool          m_is_syncing      = false;

public:
    // Add the fields to the grid. maturity: invalid if there is none yet.
    void create(
        wxWindow* panel, wxFlexGridSizer* grid, mmDatePicker* start_picker,
        const mmDate& start, const mmDate& maturity, bool is_optional
    );
    // a tenure or a maturity date was chosen
    bool is_set() const { return m_is_set; }
    auto maturity() const -> mmDate { return mmDate(w_maturity_picker->GetValue()); }

private:
    auto startDate() const -> mmDate {
        return w_start_picker ? mmDate(w_start_picker->GetValue()) : m_start;
    }
    auto tenure() const -> DepositAccount::Tenure;
    void showTenure(const DepositAccount::Tenure& tenure);
    void showMaturity(const mmDate& maturity);
    void onTenure();
    void onMaturity();
    void onStart();
};

DepositAccount::Tenure TenureControls::tenure() const
{
    DepositAccount::Tenure t;
    if (w_year_spin) {
        t.years  = w_year_spin->GetValue();
        t.months = w_month_spin->GetValue();
        t.days   = w_day_spin->GetValue();
    }
    return t;
}

void TenureControls::showTenure(const DepositAccount::Tenure& tenure)
{
    if (!w_year_spin)
        return;
    w_year_spin->SetValue(tenure.years);
    w_month_spin->SetValue(tenure.months);
    w_day_spin->SetValue(tenure.days);
}

void TenureControls::showMaturity(const mmDate& maturity)
{
    mmDate date = maturity;
    w_maturity_picker->setValue(date.dateTime());
}

void TenureControls::create(
    wxWindow* panel, wxFlexGridSizer* grid, mmDatePicker* start_picker,
    const mmDate& start, const mmDate& maturity, bool is_optional
) {
    w_start_picker = start_picker;
    m_start = start;
    const bool has_maturity = !maturity.isoDate().empty();

    if (is_optional) {
        add_label(panel, grid, _t("Maturity Date (Optional)"));
        w_known_check = new wxCheckBox(panel, wxID_ANY, _t("I know the maturity date"));
        w_known_check->SetValue(has_maturity);
        grid->Add(w_known_check, g_flagsH);
    }
    else {
        add_label(panel, grid, _t("Tenure"), true);
        wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
        auto add_part = [&](wxSpinCtrl*& spin, int max, const wxString& word) {
            spin = new wxSpinCtrl(panel, wxID_ANY, "", wxDefaultPosition,
                panel->FromDIP(wxSize(70, -1)), wxSP_ARROW_KEYS, 0, max, 0
            );
            row->Add(spin, g_flagsH);
            row->Add(new wxStaticText(panel, wxID_STATIC, word), g_flagsH);
        };
        add_part(w_year_spin,  99, _t("Years"));
        add_part(w_month_spin, 11, _t("Months"));
        add_part(w_day_spin,   30, _t("Days"));
        grid->Add(row);
    }

    add_label(panel, grid, _t("Maturity Date"), !is_optional);
    w_maturity_picker = new mmDatePicker(panel, wxID_ANY);
    grid->Add(w_maturity_picker->mmGetLayout(false));

    // the first values
    if (has_maturity) {
        m_is_set = true;
        showMaturity(maturity);
        DepositAccount::Tenure t;
        if (DepositAccount::Tenure::between(start, maturity, t))
            showTenure(t);
    }
    else if (!is_optional) {
        // a new deposit has a year, as in Tijori
        m_is_set = true;
        DepositAccount::Tenure t;
        t.years = 1;
        showTenure(t);
        showMaturity(t.end_from(start));
    }
    if (is_optional) {
        m_is_set = has_maturity;
        w_maturity_picker->Enable(has_maturity);
    }

    if (w_known_check)
        w_known_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
            m_is_set = w_known_check->GetValue();
            w_maturity_picker->Enable(m_is_set);
        });
    if (w_year_spin) {
        for (wxSpinCtrl* spin : { w_year_spin, w_month_spin, w_day_spin }) {
            spin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { onTenure(); });
            spin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { onTenure(); });
        }
    }
    w_maturity_picker->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent& event) {
        onMaturity();
        event.Skip();
    });
    if (w_start_picker)
        w_start_picker->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent& event) {
            onStart();
            event.Skip();
        });
}

// A tenure was chosen: the maturity date follows. With no tenure, none is chosen.
void TenureControls::onTenure()
{
    if (m_is_syncing)
        return;
    const DepositAccount::Tenure t = tenure();
    m_is_syncing = true;
    if (t.is_empty())
        m_is_set = false;
    else {
        m_is_set = true;
        showMaturity(t.end_from(startDate()));
    }
    m_is_syncing = false;
}

// A date was chosen: the tenure follows. A date that is not after the start has none.
void TenureControls::onMaturity()
{
    if (m_is_syncing)
        return;
    m_is_syncing = true;
    m_is_set = true;
    DepositAccount::Tenure t;
    if (!DepositAccount::Tenure::between(startDate(), maturity(), t))
        t = DepositAccount::Tenure();
    showTenure(t);
    m_is_syncing = false;
}

// The same tenure from another day.
void TenureControls::onStart()
{
    if (m_is_syncing || !w_year_spin)
        return;
    const DepositAccount::Tenure t = tenure();
    if (t.is_empty())
        return;
    m_is_syncing = true;
    showMaturity(t.end_from(startDate()));
    m_is_syncing = false;
}

// -- DepositTermsDialog

// A new deposit, the terms of an ordinary account that becomes a deposit (no entry
// is changed), or the terms of a deposit.
class DepositTermsDialog : public wxDialog
{
public:
    enum MODE { MODE_NEW, MODE_MAKE, MODE_EDIT };

private:
    const MODE m_mode;
    DepositAccount m_deposit;
    wxArrayInt64 m_from_id_a;

    wxTextCtrl*   w_name_text    = nullptr;
    wxTextCtrl*   w_bank_text    = nullptr;
    wxTextCtrl*   w_number_text  = nullptr;
    mmTextCtrl*   w_amount_text  = nullptr;
    mmTextCtrl*   w_rate_text    = nullptr;
    wxChoice*     w_compound_choice = nullptr;
    mmDatePicker* w_start_picker = nullptr;
    wxChoice*     w_from_choice  = nullptr;
    mmTextCtrl*   w_balance_text = nullptr;
    TenureControls m_tenure;

public:
    DepositTermsDialog(wxWindow* parent_win, MODE mode, DepositAccount::KIND kind, int64 account_id);

private:
    void createControls();
    void onOk(wxCommandEvent& event);
    bool saveNew(DepositAccount& d, const wxString& name, const wxString& bank,
        const wxString& number, const mmDate& start, double balance, int64 from_id);
    bool saveOld(DepositAccount& d, const wxString& bank, const wxString& number, int64 from_id);
};

DepositTermsDialog::DepositTermsDialog(
    wxWindow* parent_win, MODE mode, DepositAccount::KIND kind, int64 account_id
) :
    m_mode(mode)
{
    m_deposit.m_kind = kind;
    m_deposit.m_account_id = account_id;
    if (mode == MODE_EDIT)
        DepositAccount::find(account_id, m_deposit);
    else
        m_deposit.m_compounding = DepositAccount::QUARTERLY;

    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    const wxString kind_name = DepositAccount::kind_name(m_deposit.m_kind);
    wxDialog::Create(parent_win, wxID_ANY,
        (mode == MODE_NEW)  ? wxString::Format(_t("New %s"), kind_name) :
        (mode == MODE_MAKE) ? wxString::Format(_t("Turn This Account Into: %s"), kind_name) :
                              wxString::Format(_t("Edit %s"), kind_name)
    );
    createControls();
    finish_dialog(this);
}

void DepositTermsDialog::createControls()
{
    const DepositAccount::KIND kind = m_deposit.m_kind;
    const bool is_term = DepositAccount::has_term(kind);
    const AccountData* account_n = (m_mode == MODE_NEW) ? nullptr : m_deposit.account_n();
    const CurrencyData* currency_n = account_n
        ? AccountModel::instance().get_data_currency_p(*account_n)
        : CurrencyModel::instance().get_base_data_n();

    // Only the rate and the tenure of an FD can change after it was opened.
    const bool is_fixed_fd = (m_mode == MODE_EDIT && kind == DepositAccount::FD);

    // the money that is already in an ordinary account is the suggested amount
    if (m_mode == MODE_MAKE && kind == DepositAccount::FD)
        m_deposit.m_amount = std::max(put_in_of(m_deposit.m_account_id), 0.0);

    wxSizer* row_sizer = add_box_row(this);
    const Box box = add_box(this, row_sizer, wxString::Format(_t("%s Details"),
        DepositAccount::kind_name(kind)
    ));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    if (m_mode == MODE_NEW) {
        add_label(panel, grid, _t("Account Name"));
        w_name_text = add_text(panel, grid, "");
        mmToolTip(w_name_text, _t("The deposit is kept as an account with this name"));
    }
    else
        add_fixed(panel, grid, _t("Account Name"), account_n ? account_n->m_name : wxString(""));

    add_label(panel, grid, _t("Bank"));
    w_bank_text = add_text(panel, grid, account_n ? account_n->m_held_at : wxString(""));
    add_label(panel, grid, is_term ? _t("Account or Receipt Number") : _t("Account Number"));
    w_number_text = add_text(panel, grid, account_n ? account_n->m_num : wxString(""));

    if (is_term) {
        add_label(panel, grid, kind == DepositAccount::FD ? _t("Amount") : _t("Monthly Instalment"), true);
        w_amount_text = add_amount(panel, grid, currency_n, m_deposit.m_amount);
        if (is_fixed_fd)
            w_amount_text->Enable(false);
    }
    if (kind != DepositAccount::NPS) {
        add_label(panel, grid, is_term ? _t("Interest Rate (% a Year)") : _t("Declared Rate (% a Year)"), is_term);
        w_rate_text = add_number(panel, grid, m_deposit.m_rate, 2);
        if (!is_term)
            mmToolTip(w_rate_text, _t("The rate that the government declares for the year. It is used only for the estimate of the interest."));
    }
    if (kind == DepositAccount::FD) {
        add_label(panel, grid, _t("Compounding"));
        w_compound_choice = new wxChoice(panel, wxID_ANY);
        for (int i = DepositAccount::SIMPLE; i <= DepositAccount::YEARLY; ++i)
            w_compound_choice->Append(DepositAccount::compounding_name(
                static_cast<DepositAccount::COMPOUNDING>(i)
            ));
        w_compound_choice->SetSelection(m_deposit.m_compounding);
        grid->Add(w_compound_choice, g_flagsExpand);
        if (m_mode == MODE_EDIT)
            w_compound_choice->Enable(false);
    }

    // The start of an FD or RD; the date of the first instalment of an RD.
    // An EPF, PPF or NPS account that is new has an opening date.
    if (is_term || m_mode == MODE_NEW) {
        w_start_picker = add_date(panel, grid,
            is_term ? (kind == DepositAccount::FD ? _t("Start Date") : _t("First Instalment Date"))
                    : _t("Opening Date"),
            true
        );
        mmDate start = (m_mode == MODE_NEW) ? mmDate::today() : m_deposit.start();
        w_start_picker->setValue(start.dateTime());
        if (is_fixed_fd)
            w_start_picker->Enable(false);
    }

    // The tenure and the maturity date follow each other. Only a PPF may have none.
    if (is_term || kind == DepositAccount::PPF) {
        const mmDate start = w_start_picker
            ? mmDate(w_start_picker->GetValue()) : m_deposit.start();
        m_tenure.create(panel, grid, w_start_picker, start,
            m_deposit.maturity_date(), !is_term
        );
    }

    if (m_mode == MODE_NEW && kind == DepositAccount::FD) {
        add_label(panel, grid, _t("Paid From"), true);
        w_from_choice = add_from(panel, grid, m_from_id_a, -1,
            CurrencyModel::instance().get_base_data_n()->m_id, _t("Already Paid")
        );
        mmToolTip(w_from_choice,
            _t("The money is moved from this account on the start date. If it was paid before, choose Already Paid: no other account changes.")
        );
    }
    else if (m_mode == MODE_NEW && kind == DepositAccount::RD) {
        add_label(panel, grid, _t("Instalments Paid From"), true);
        w_from_choice = add_from(panel, grid, m_from_id_a, -1,
            CurrencyModel::instance().get_base_data_n()->m_id
        );
        mmToolTip(w_from_choice,
            _t("Scheduled Transactions asks for each instalment, on the day of the first instalment of each month")
        );
    }
    else if (m_mode == MODE_MAKE && kind == DepositAccount::RD) {
        add_label(panel, grid, _t("Ask for Each Instalment From"));
        w_from_choice = add_from(panel, grid, m_from_id_a, m_deposit.last_account(),
            account_n->m_currency_id, _t("No Reminder")
        );
        mmToolTip(w_from_choice, _t("Scheduled Transactions asks for each instalment that is not yet paid"));
    }
    else if (m_mode == MODE_EDIT && kind == DepositAccount::RD && m_deposit.schedule_id() <= 0) {
        add_label(panel, grid, _t("Ask for Each Instalment From"));
        w_from_choice = add_from(panel, grid, m_from_id_a, m_deposit.m_from_account_id,
            account_n->m_currency_id, _t("No Reminder")
        );
    }

    if (m_mode == MODE_NEW && !is_term) {
        add_label(panel, grid, _t("Balance Already in the Account"));
        w_balance_text = add_amount(panel, grid, currency_n, 0.0);
        mmToolTip(w_balance_text, _t("What the account held on the opening date. No other account changes."));
    }

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DepositTermsDialog::onOk, this, wxID_OK);
    (w_name_text ? static_cast<wxWindow*>(w_name_text) : static_cast<wxWindow*>(w_bank_text))->SetFocus();
}

void DepositTermsDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const DepositAccount::KIND kind = m_deposit.m_kind;
    const bool is_term = DepositAccount::has_term(kind);
    DepositAccount d = m_deposit;
    const wxString bank = clean(w_bank_text);
    const wxString number = clean(w_number_text);

    wxString name = m_deposit.account_n() ? m_deposit.account_n()->m_name : wxString("");
    if (m_mode == MODE_NEW) {
        name = clean(w_name_text);
        if (name.empty())
            name = bank.empty()
                ? DepositAccount::kind_name(kind)
                : bank + " " + DepositAccount::kind_name(kind);
        if (AccountModel::instance().get_name_data_n(name))
            return mmErrorDialogs::InvalidName(w_name_text, true);
    }

    if (is_term) {
        if (!w_amount_text->checkValue(d.m_amount))
            return;
        if (d.m_amount < s_cent)
            return warn(this, kind == DepositAccount::FD
                ? _t("Enter the amount.") : _t("Enter the monthly instalment."));
    }
    if (w_rate_text && !check_optional(w_rate_text, d.m_rate))
        return;
    if (w_compound_choice)
        d.m_compounding = static_cast<DepositAccount::COMPOUNDING>(w_compound_choice->GetSelection());

    mmDate start = m_deposit.start();
    if (w_start_picker)
        start = mmDate(w_start_picker->GetValue());

    // The maturity date of an FD or RD is always needed. A PPF has one only if the
    // owner enters it.
    d.m_maturity = mmDate::invalid();
    if (is_term || kind == DepositAccount::PPF) {
        if (m_tenure.is_set()) {
            const mmDate maturity = m_tenure.maturity();
            if (maturity <= start)
                return warn(this, _t("Maturity must be after the start date."));
            d.m_maturity = maturity;
        }
        else if (is_term)
            return warn(this, _t("Choose the tenure or the maturity date."));
    }
    // the start date of an FD is fixed once it is opened
    if (is_term && !(m_mode == MODE_EDIT && kind == DepositAccount::FD))
        d.m_start = start;

    const int64 from_id = chosen_id(w_from_choice, m_from_id_a);
    double balance = 0.0;
    if (w_balance_text && !check_optional(w_balance_text, balance))
        return;

    if (m_mode == MODE_NEW) {
        if (kind == DepositAccount::RD && from_id <= 0)
            return warn(this, _t("Choose the account you pay the instalments from."));
        if (kind == DepositAccount::FD && from_id > 0 && !can_pay(this, from_id, start, d.m_amount))
            return;
        if (!saveNew(d, name, bank, number, start, balance, from_id))
            return save_failed(this);
    }
    else if (!saveOld(d, bank, number, from_id))
        return save_failed(this);

    m_deposit = d;
    EndModal(wxID_OK);
}

bool DepositTermsDialog::saveNew(
    DepositAccount& d, const wxString& name, const wxString& bank,
    const wxString& number, const mmDate& start, double balance, int64 from_id
) {
    AccountData account_d = AccountData();
    account_d.m_type_ = mmNavigatorList::instance().FindEntry(
        mmNavigatorItem::TYPE_ID_TERM
    )->dbaccid;
    account_d.m_currency_id = CurrencyModel::instance().get_base_data_n()->m_id;
    account_d.m_name      = name;
    account_d.m_held_at   = bank;
    account_d.m_num       = number;
    account_d.m_open_date = start;
    // An FD that was paid before starts with its amount; no other account changes.
    if (d.m_kind == DepositAccount::FD && from_id <= 0)
        account_d.m_open_balance = d.m_amount;
    else if (!DepositAccount::has_term(d.m_kind))
        account_d.m_open_balance = balance;

    begin_save();
    bool ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    d.m_account_id = account_d.m_id;
    d.m_from_account_id = (d.m_kind == DepositAccount::RD) ? from_id : int64(-1);
    ok = ok && d.save();
    if (d.m_kind == DepositAccount::FD && from_id > 0)
        ok = ok && save_transfer(start, from_id, d.m_account_id, d.m_amount, "");
    if (d.m_kind == DepositAccount::RD)
        ok = ok && d.create_schedule(from_id);
    return end_save(ok);
}

// The bank and the number of the account are labels; the entries are not changed.
bool DepositTermsDialog::saveOld(
    DepositAccount& d, const wxString& bank, const wxString& number, int64 from_id
) {
    const AccountData* account_n = d.account_n();
    if (!account_n)
        return false;
    AccountData account_d = *account_n;
    const bool is_changed = (account_d.m_held_at != bank || account_d.m_num != number);
    account_d.m_held_at = bank;
    account_d.m_num     = number;
    if (from_id > 0)
        d.m_from_account_id = from_id;

    begin_save();
    bool ok = true;
    if (is_changed)
        ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    ok = ok && d.save();
    if (d.m_kind == DepositAccount::RD) {
        if (d.schedule_id() > 0)
            ok = ok && d.update_schedule();
        else if (from_id > 0)
            ok = ok && d.create_schedule(from_id);
    }
    return end_save(ok);
}

// -- DepositEntryDialog

// Interest, a contribution, an employer share, a withdrawal, an instalment, or the
// value of an account.
class DepositEntryDialog : public wxDialog
{
private:
    const DepositAccount m_deposit;
    const DepositAction m_action;
    wxArrayInt64 m_from_id_a;

    mmDatePicker* w_date_picker  = nullptr;
    mmTextCtrl*   w_amount_text  = nullptr;
    wxChoice*     w_from_choice  = nullptr;
    wxTextCtrl*   w_notes_text   = nullptr;

public:
    DepositEntryDialog(wxWindow* parent_win, const DepositAccount& deposit, DepositAction action);

private:
    void onOk(wxCommandEvent& event);
    bool save(const mmDate& date, double amount, int64 other_id, const wxString& notes);
};

DepositEntryDialog::DepositEntryDialog(
    wxWindow* parent_win, const DepositAccount& deposit, DepositAction action
) :
    m_deposit(deposit),
    m_action(action)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxString title;
    switch (action) {
    case DepositAction::PAY:        title = _t("Pay Instalment"); break;
    case DepositAction::INTEREST:   title = _t("Add Interest"); break;
    case DepositAction::PAID_OUT:   title = _t("Interest Paid Out"); break;
    case DepositAction::CONTRIBUTE: title = _t("Add Contribution"); break;
    case DepositAction::EMPLOYER:   title = _t("Add Employer Share"); break;
    case DepositAction::WITHDRAW:   title = _t("Withdraw"); break;
    default:                        title = _t("Update Value"); break;
    }
    wxDialog::Create(parent_win, wxID_ANY, title);

    const AccountData account_d = *m_deposit.account_n();
    const CurrencyData* currency_n = AccountModel::instance().get_data_currency_p(account_d);
    const DepositAccount::State s = m_deposit.state();
    const Box box = add_box(this, add_box_row(this), wxString::Format(_t("%s Details"), title));
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Account Name"), account_d.m_name);
    w_date_picker = add_date(panel, grid, _t("Date"));

    double amount = 0.0;
    if (action == DepositAction::PAY)
        amount = m_deposit.m_amount;
    else if (action == DepositAction::VALUE)
        amount = std::max(s.balance, 0.0);
    add_label(panel, grid,
        action == DepositAction::VALUE ? _t("Value on This Date") : _t("Amount"), true
    );
    w_amount_text = add_amount(panel, grid, currency_n, amount);
    if (action == DepositAction::VALUE)
        mmToolTip(w_amount_text, _t("What the account is worth on the date. The difference is added as a gain or a loss."));

    const int64 currency_id = account_d.m_currency_id;
    switch (action) {
    case DepositAction::PAY: {
        const int64 last_id = m_deposit.last_account();
        add_label(panel, grid, _t("Pay From"), true);
        w_from_choice = add_from(panel, grid, m_from_id_a,
            last_id > 0 ? last_id : m_deposit.m_from_account_id, currency_id
        );
        break;
    }
    case DepositAction::PAID_OUT:
        add_label(panel, grid, _t("Paid Into"), true);
        w_from_choice = add_from(panel, grid, m_from_id_a, -1, currency_id);
        break;
    case DepositAction::CONTRIBUTE:
        add_label(panel, grid, _t("Paid From"));
        w_from_choice = add_from(panel, grid, m_from_id_a, m_deposit.last_account(),
            currency_id, _t("Not From My Accounts")
        );
        mmToolTip(w_from_choice,
            _t("Choose an account if the money came from it. Your own share that was taken from the salary did not pass through your accounts.")
        );
        break;
    case DepositAction::WITHDRAW:
        add_label(panel, grid, _t("Received Into"));
        w_from_choice = add_from(panel, grid, m_from_id_a, -1, currency_id, _t("Not Into My Accounts"));
        break;
    default:
        break;
    }
    w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DepositEntryDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_amount_text->SetFocus();
}

void DepositEntryDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const AccountData account_d = *m_deposit.account_n();
    const mmDate date = mmDate(w_date_picker->GetValue());
    double amount = 0.0;
    if (!w_amount_text->checkValue(amount))
        return;
    if (amount < s_cent && m_action != DepositAction::VALUE)
        return warn(this, _t("Enter the amount."));
    if (!is_date_allowed(this, account_d, date))
        return;

    const int64 other_id = chosen_id(w_from_choice, m_from_id_a);
    if ((m_action == DepositAction::PAY || m_action == DepositAction::PAID_OUT) && other_id <= 0)
        return warn(this, m_action == DepositAction::PAY
            ? _t("Choose the account you pay from.")
            : _t("Choose the account the interest was paid into."));
    if (m_action == DepositAction::PAY && !can_pay(this, other_id, date, amount))
        return;
    if (m_action == DepositAction::CONTRIBUTE && other_id > 0 && !can_pay(this, other_id, date, amount))
        return;
    if ((m_action == DepositAction::PAID_OUT || m_action == DepositAction::WITHDRAW) &&
        other_id > 0
    ) {
        const AccountData* other_n = AccountModel::instance().get_idN_data_n(other_id);
        if (!other_n || !is_date_allowed(this, *other_n, date))
            return;
    }
    if (m_action == DepositAction::PAY) {
        const DepositAccount::State s = m_deposit.state();
        if (s.complete && !confirm(this, _t("All instalments of this deposit are paid.")))
            return;
    }

    if (!save(date, amount, other_id, clean(w_notes_text)))
        return save_failed(this);
    EndModal(wxID_OK);
}

bool DepositEntryDialog::save(const mmDate& date, double amount, int64 other_id, const wxString& notes)
{
    const DepositAccount& d = m_deposit;
    const int64 id = d.m_account_id;
    const int64 payee_id = DepositAccount::payee(d.payee_name());

    // Interest paid into an account is a note of that account; nothing is in the deposit.
    const wxString out_notes = (m_action == DepositAction::PAID_OUT)
        ? wxString::Format(_t("Interest from %s"), d.account_n()->m_name) +
            (notes.empty() ? wxString("") : "\n" + notes)
        : notes;

    begin_save();
    bool ok = true;
    switch (m_action) {
    case DepositAction::PAY:
        ok = save_transfer(date, other_id, id, amount, notes) && d.update_schedule();
        break;
    case DepositAction::INTEREST:
        ok = save_entry(TrxType::e_deposit, date, id, amount,
            DepositAccount::interest_category(d.m_kind), payee_id, notes
        );
        break;
    case DepositAction::PAID_OUT:
        ok = save_entry(TrxType::e_deposit, date, other_id, amount,
            DepositAccount::interest_category(d.m_kind), payee_id, out_notes
        );
        break;
    case DepositAction::CONTRIBUTE:
        ok = (other_id > 0)
            ? save_transfer(date, other_id, id, amount, notes)
            : save_entry(TrxType::e_deposit, date, id, amount,
                DepositAccount::contribution_category(), payee_id, notes
            );
        break;
    case DepositAction::EMPLOYER:
        ok = save_entry(TrxType::e_deposit, date, id, amount,
            DepositAccount::employer_category(), payee_id, notes
        );
        break;
    case DepositAction::WITHDRAW:
        ok = (other_id > 0)
            ? save_transfer(date, id, other_id, amount, notes)
            : save_entry(TrxType::e_withdrawal, date, id, amount,
                DepositAccount::withdrawal_category(), payee_id, notes
            );
        break;
    default: {
        // the balance on the date, and what has to be added to reach the value
        double balance = d.account_n()->m_open_balance;
        for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(id)) {
            if (trx_d.m_date() <= date)
                balance += trx_d.account_flow(id);
        }
        const double diff = std::round((amount - balance) * 100.0) / 100.0;
        if (std::abs(diff) >= s_cent) {
            ok = (diff > 0)
                ? save_entry(TrxType::e_deposit, date, id, diff,
                    DepositAccount::value_gain_category(), payee_id, notes)
                : save_entry(TrxType::e_withdrawal, date, id, -diff,
                    DepositAccount::value_loss_category(), payee_id, notes);
        }
    }
    }
    return end_save(ok);
}

// -- DepositCloseDialog

// Close an FD or an RD, or renew an FD. The money of the deposit moves to an account
// (or to the new FD), with a transfer. What is received above the balance is interest.
// What is received below it is a loss, which is recorded only after a strong
// warning. Everything is saved under one savepoint.
class DepositCloseDialog : public wxDialog
{
private:
    const DepositAccount m_deposit;
    const bool m_is_renew;
    wxArrayInt64 m_to_id_a;

    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_amount_text = nullptr;
    wxChoice*     w_to_choice   = nullptr;
    wxTextCtrl*   w_name_text   = nullptr;
    mmTextCtrl*   w_rate_text   = nullptr;
    TenureControls m_tenure;
    wxTextCtrl*   w_notes_text  = nullptr;

public:
    DepositCloseDialog(wxWindow* parent_win, const DepositAccount& deposit, bool is_renew);

private:
    void onOk(wxCommandEvent& event);
    // moves the money and closes the old account; the caller has begun to save
    bool settle(const mmDate& date, double balance, double received, int64 to_id, const wxString& notes);
    bool close(const mmDate& date, double balance, double received, int64 to_id, const wxString& notes);
    bool renew(
        const mmDate& date, double balance, double received, double rate,
        const mmDate& maturity, const wxString& name, const wxString& notes
    );
};

DepositCloseDialog::DepositCloseDialog(
    wxWindow* parent_win, const DepositAccount& deposit, bool is_renew
) :
    m_deposit(deposit),
    m_is_renew(is_renew)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_is_renew ? _t("Renew Fixed Deposit") : _t("Close Deposit")
    );

    const AccountData account_d = *m_deposit.account_n();
    const CurrencyData* currency_n = AccountModel::instance().get_data_currency_p(account_d);
    const DepositAccount::State s = m_deposit.state();
    const Box box = add_box(this, add_box_row(this),
        m_is_renew ? _t("Renewal Details") : _t("Closing Details")
    );
    wxWindow* panel = box.panel;
    wxFlexGridSizer* grid = box.grid;

    add_fixed(panel, grid, _t("Account Name"), account_d.m_name);
    add_fixed(panel, grid, _t("Put In"), money(account_d, s.put_in));
    add_fixed(panel, grid, _t("Balance"), money(account_d, s.balance));
    if (s.has_maturity)
        add_fixed(panel, grid, _t("Maturity Date"), mmGetDateForDisplay(s.maturity.isoDate()));
    if (s.has_estimate)
        add_fixed(panel, grid, _t("Estimated Value Today"),
            money(account_d, s.estimate) + " (" + _t("estimate") + ")"
        );

    w_date_picker = add_date(panel, grid, _t("Date"), true);

    // A fixed deposit starts with its value on the date, the maturity amount once it
    // matured. The owner changes it to the amount of the bank. A recurring deposit
    // that is closed before its maturity starts empty.
    double received = 0.0;
    if (m_deposit.m_kind == DepositAccount::FD)
        received = std::max(s.estimate, s.balance);
    else if (s.status == DepositAccount::MATURED)
        received = std::max(s.estimate, s.balance);
    add_label(panel, grid, m_is_renew ? _t("New Amount") : _t("Amount Received"), true);
    w_amount_text = add_amount(panel, grid, currency_n, received);
    mmToolTip(w_amount_text, m_is_renew
        ? _t("The maturity amount that the bank renews. Change it to the bank's figure.")
        : _t("The amount that the bank paid. Check it with the bank's receipt.")
    );

    if (m_is_renew) {
        add_label(panel, grid, _t("New Account Name"));
        w_name_text = add_text(panel, grid, "");
        add_label(panel, grid, _t("New Interest Rate (% a Year)"), true);
        w_rate_text = add_number(panel, grid, m_deposit.m_rate, 2);
        // the new deposit starts on the date of the renewal, with the tenure of the old one
        const mmDate start = mmDate(w_date_picker->GetValue());
        mmDate maturity = mmDate::invalid();
        DepositAccount::Tenure old_tenure;
        if (DepositAccount::Tenure::between(m_deposit.start(), m_deposit.maturity_date(), old_tenure))
            maturity = old_tenure.end_from(start);
        m_tenure.create(panel, grid, w_date_picker, start, maturity, false);
    }
    else {
        add_label(panel, grid, _t("Received Into"), true);
        const int64 last_id = m_deposit.last_account();
        w_to_choice = add_from(panel, grid, m_to_id_a,
            last_id > 0 ? last_id : m_deposit.m_from_account_id, account_d.m_currency_id
        );
    }
    w_notes_text = add_notes(box);

    add_buttons(this, GetSizer());
    Bind(wxEVT_BUTTON, &DepositCloseDialog::onOk, this, wxID_OK);
    finish_dialog(this);
    w_amount_text->SetFocus();
}

void DepositCloseDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const AccountData account_d = *m_deposit.account_n();
    const DepositAccount::State s = m_deposit.state();
    const mmDate date = mmDate(w_date_picker->GetValue());
    double received = 0.0;
    if (!check_optional(w_amount_text, received))
        return;
    if (!is_date_allowed(this, account_d, date))
        return;
    if (s.balance < -s_cent)
        return warn(this, _t("The balance of this deposit is below zero. Check its entries first."));

    int64 to_id = -1;
    double rate = 0.0;
    mmDate maturity = mmDate::invalid();
    wxString name;
    if (m_is_renew) {
        if (received < s_cent)
            return warn(this, _t("Enter the new amount."));
        // the money that was put in must come back at least
        if (received + s_cent < s.put_in)
            return warn(this, _t("The new amount is less than what was put in. Check the bank's receipt."));
        if (!check_optional(w_rate_text, rate))
            return;
        if (!m_tenure.is_set())
            return warn(this, _t("Choose the tenure or the maturity date."));
        maturity = m_tenure.maturity();
        if (maturity <= date)
            return warn(this, _t("Maturity must be after the start date."));
        name = clean(w_name_text);
        if (name.empty())
            name = wxString::Format(_t("%s (Renewed)"), account_d.m_name);
        if (AccountModel::instance().get_name_data_n(name))
            return mmErrorDialogs::InvalidName(w_name_text, true);
    }
    else {
        to_id = chosen_id(w_to_choice, m_to_id_a);
        if (to_id <= 0)
            return warn(this, _t("Choose the account the money goes to."));
        const AccountData* to_n = AccountModel::instance().get_idN_data_n(to_id);
        if (!to_n || !is_date_allowed(this, *to_n, date))
            return;
    }

    // less than the balance: a loss, but only if the owner says so
    if (received < s.balance - s_cent) {
        wxMessageDialog dlg(this,
            wxString::Format(
                _t("The amount is less than the balance of the deposit: %s received, %s in the deposit.\n\nBanks do not take the money that was put in. Closing early only lowers the interest rate. Check the bank's receipt and the amount before you continue.\n\nIf the money was really lost, the difference of %s is recorded as a loss."),
                money(account_d, received), money(account_d, s.balance),
                money(account_d, s.balance - received)
            ),
            _t("Check the Amount"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING
        );
        dlg.SetYesNoLabels(_t("Record as &Loss"), _t("&Go Back"));
        if (dlg.ShowModal() != wxID_YES)
            return;
    }
    else if (!confirm(this, m_is_renew
        ? _t("The deposit will be closed and its money moves to the new deposit. A closed deposit takes no more changes.")
        : _t("The deposit will be closed. A closed deposit takes no more changes.")
    ))
        return;

    const wxString notes = clean(w_notes_text);
    const bool ok = m_is_renew
        ? renew(date, s.balance, received, rate, maturity, name, notes)
        : close(date, s.balance, received, to_id, notes);
    if (!ok)
        return save_failed(this);
    EndModal(wxID_OK);
}

// The loss, the transfer and the closing of the old account.
bool DepositCloseDialog::settle(
    const mmDate& date, double balance, double received, int64 to_id, const wxString& notes
) {
    const DepositAccount& d = m_deposit;
    const int64 id = d.m_account_id;
    const int64 payee_id = DepositAccount::payee(d.payee_name());
    const double balance_ = std::max(balance, 0.0);
    bool ok = true;

    // what is above the balance is interest; on a renewal it is added to the old
    // deposit first, so that all of it moves to the new one
    double moved = std::min(received, balance_);
    if (received < balance_ - s_cent) {
        ok = save_entry(TrxType::e_withdrawal, date, id, balance_ - received,
            DepositAccount::loss_category(), payee_id, notes
        );
        moved = received;
    }
    else if (received > balance_ + s_cent) {
        if (m_is_renew) {
            ok = save_entry(TrxType::e_deposit, date, id, received - balance_,
                DepositAccount::interest_category(d.m_kind), payee_id, notes
            );
            moved = received;
        }
        else {
            ok = save_entry(TrxType::e_deposit, date, to_id, received - balance_,
                DepositAccount::interest_category(d.m_kind), payee_id,
                wxString::Format(_t("Interest from %s"), d.account_n()->m_name)
            );
            moved = balance_;
        }
    }
    else
        moved = balance_;
    ok = ok && save_transfer(date, id, to_id, moved, notes);

    // MMEX's own closed status
    AccountData account_d = *d.account_n();
    account_d.m_status = AccountStatus(AccountStatus::e_closed);
    ok = ok && AccountModel::instance().save_data_n(account_d) != nullptr;
    // no more instalments are asked for
    return ok && d.update_schedule();
}

bool DepositCloseDialog::close(
    const mmDate& date, double balance, double received, int64 to_id, const wxString& notes
) {
    begin_save();
    return end_save(settle(date, balance, received, to_id, notes));
}

bool DepositCloseDialog::renew(
    const mmDate& date, double balance, double received, double rate, const mmDate& maturity,
    const wxString& name, const wxString& notes
) {
    const AccountData old_d = *m_deposit.account_n();
    AccountData account_d = AccountData();
    account_d.m_type_ = mmNavigatorList::instance().FindEntry(
        mmNavigatorItem::TYPE_ID_TERM
    )->dbaccid;
    account_d.m_currency_id = old_d.m_currency_id;
    account_d.m_name        = name;
    account_d.m_held_at     = old_d.m_held_at;
    account_d.m_num         = old_d.m_num;
    account_d.m_open_date   = date;

    begin_save();
    bool ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    DepositAccount fresh;
    fresh.m_account_id  = account_d.m_id;
    fresh.m_kind        = DepositAccount::FD;
    fresh.m_amount      = received;
    fresh.m_rate        = rate;
    fresh.m_maturity    = maturity;
    fresh.m_compounding = m_deposit.m_compounding;
    fresh.m_start       = date;
    ok = ok && fresh.save();
    // no other account receives anything
    ok = ok && settle(date, balance, received, account_d.m_id, notes);
    return end_save(ok);
}

// -- actions

DepositAccount::KIND kind_of(DepositAction action)
{
    switch (action) {
    case DepositAction::NEW_FD:  case DepositAction::MAKE_FD:  return DepositAccount::FD;
    case DepositAction::NEW_RD:  case DepositAction::MAKE_RD:  return DepositAccount::RD;
    case DepositAction::NEW_EPF: case DepositAction::MAKE_EPF: return DepositAccount::EPF;
    case DepositAction::NEW_PPF: case DepositAction::MAKE_PPF: return DepositAccount::PPF;
    default:                                                   return DepositAccount::NPS;
    }
}

// There can be only one EPF, one PPF and one NPS account (the law allows no more).
// A closed one does not count. FD and RD have no such limit.
bool is_kind_free(wxWindow* win, DepositAccount::KIND kind)
{
    if (!DepositAccount::is_provident(kind))
        return true;
    const wxString name = DepositAccount::open_account_name(kind);
    if (name.empty())
        return true;
    warn(win, wxString::Format(
        _t("You already have an open %s account: \"%s\". Only one is allowed. Close it first if you need another one."),
        DepositAccount::kind_name(kind), name
    ));
    return false;
}

bool run_make(wxWindow* win, DepositAction action, int64 id)
{
    const AccountData* account_n = AccountModel::instance().get_idN_data_n(id);
    if (!account_n)
        return false;
    const auto type_id = AccountModel::type_id(*account_n);
    if (DepositAccount::is_deposit(id)) {
        warn(win, _t("This account is a deposit already."));
        return false;
    }
    if (account_n->is_closed()) {
        warn(win, _t("This account is closed."));
        return false;
    }
    if (GoldPlan::is_plan(id) ||
        type_id == mmNavigatorItem::TYPE_ID_INVESTMENT ||
        type_id == mmNavigatorItem::TYPE_ID_ASSET ||
        type_id == mmNavigatorItem::TYPE_ID_SHARES
    ) {
        warn(win, _t("This kind of account cannot be made a deposit."));
        return false;
    }
    if (!is_kind_free(win, kind_of(action)))
        return false;
    return DepositTermsDialog(win, DepositTermsDialog::MODE_MAKE, kind_of(action), id)
        .ShowModal() == wxID_OK;
}

} // namespace

// -- the public functions

std::vector<std::pair<DepositAction, wxString>> deposit_actions(int64 account_id)
{
    std::vector<std::pair<DepositAction, wxString>> item_a;
    DepositAccount d;
    if (!DepositAccount::find(account_id, d)) {
        item_a = {
            { DepositAction::MAKE_FD,  _tu("Make This a &Fixed Deposit…") },
            { DepositAction::MAKE_RD,  _tu("Make This a &Recurring Deposit…") },
            { DepositAction::MAKE_EPF, _tu("Make This an &EPF Account…") },
            { DepositAction::MAKE_PPF, _tu("Make This a &PPF Account…") },
            { DepositAction::MAKE_NPS, _tu("Make This an &NPS Account…") }
        };
        return item_a;
    }
    // a closed deposit is final
    if (d.account_n()->is_closed())
        return item_a;

    switch (d.m_kind) {
    case DepositAccount::FD:
        item_a = {
            { DepositAction::INTEREST, _tu("Add &Interest…") },
            { DepositAction::PAID_OUT, _tu("Interest &Paid Out…") },
            { DepositAction::RENEW,    _tu("&Renew…") },
            { DepositAction::CLOSE,    _tu("&Close Deposit…") },
            { DepositAction::EDIT,     _tu("&Edit Terms…") }
        };
        break;
    case DepositAccount::RD:
        item_a = {
            { DepositAction::PAY,      _tu("&Pay Instalment…") },
            { DepositAction::INTEREST, _tu("Add &Interest…") },
            { DepositAction::PAID_OUT, _tu("Interest &Paid Out…") },
            { DepositAction::CLOSE,    _tu("&Close Deposit…") },
            { DepositAction::EDIT,     _tu("&Edit Terms…") }
        };
        break;
    case DepositAccount::EPF:
        item_a = {
            { DepositAction::CONTRIBUTE, _tu("Add &Contribution…") },
            { DepositAction::EMPLOYER,   _tu("Add Employer &Share…") },
            { DepositAction::INTEREST,   _tu("Add &Interest…") },
            { DepositAction::WITHDRAW,   _tu("&Withdraw…") },
            { DepositAction::EDIT,       _tu("&Edit Terms…") }
        };
        break;
    case DepositAccount::PPF:
        item_a = {
            { DepositAction::CONTRIBUTE, _tu("Add &Contribution…") },
            { DepositAction::INTEREST,   _tu("Add &Interest…") },
            { DepositAction::WITHDRAW,   _tu("&Withdraw…") },
            { DepositAction::EDIT,       _tu("&Edit Terms…") }
        };
        break;
    default:
        item_a = {
            { DepositAction::CONTRIBUTE, _tu("Add &Contribution…") },
            { DepositAction::EMPLOYER,   _tu("Add Employer &Share…") },
            { DepositAction::VALUE,      _tu("Update &Value…") },
            { DepositAction::WITHDRAW,   _tu("&Withdraw…") },
            { DepositAction::EDIT,       _tu("&Edit Terms…") }
        };
    }
    return item_a;
}

bool run_deposit_action(wxWindow* win, DepositAction action, int64 id)
{
    switch (action) {
    case DepositAction::NEW_FD:
    case DepositAction::NEW_RD:
    case DepositAction::NEW_EPF:
    case DepositAction::NEW_PPF:
    case DepositAction::NEW_NPS:
        if (!is_kind_free(win, kind_of(action)))
            return false;
        return DepositTermsDialog(win, DepositTermsDialog::MODE_NEW, kind_of(action), -1)
            .ShowModal() == wxID_OK;
    case DepositAction::MAKE_FD:
    case DepositAction::MAKE_RD:
    case DepositAction::MAKE_EPF:
    case DepositAction::MAKE_PPF:
    case DepositAction::MAKE_NPS:
        return run_make(win, action, id);
    default:
        break;
    }

    DepositAccount d;
    if (!DepositAccount::find(id, d))
        return false;
    if (d.account_n()->is_closed()) {
        warn(win, _t("This deposit is closed. A closed deposit takes no more changes."));
        return false;
    }
    switch (action) {
    case DepositAction::EDIT:
        return DepositTermsDialog(win, DepositTermsDialog::MODE_EDIT, d.m_kind, id)
            .ShowModal() == wxID_OK;
    case DepositAction::CLOSE:
        return DepositCloseDialog(win, d, false).ShowModal() == wxID_OK;
    case DepositAction::RENEW:
        return DepositCloseDialog(win, d, true).ShowModal() == wxID_OK;
    default:
        return DepositEntryDialog(win, d, action).ShowModal() == wxID_OK;
    }
}
