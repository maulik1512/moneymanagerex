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

#include "GoldPlanDialog.h"

#include "base/_constants.h"
#include "util/_simple.h"
#include "util/_util.h"
#include "util/mmDatePicker.h"
#include "util/mmNavigatorList.h"
#include "util/mmPath.h"
#include "util/mmTextCtrl.h"
#include "model/AssetModel.h"
#include "model/CategoryModel.h"
#include "model/InfoModel.h"
#include "model/PayeeModel.h"
#include "model/SchedModel.h"
#include "model/TrxLinkModel.h"
#include "model/TrxModel.h"

static const wxString s_savepoint = "GOLD_PLAN";
static const double s_cent = 0.005;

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
        TrxLinkModel::instance().reset_cache();
        TrxModel::instance().reset_cache();
    }
    model.db_release_savepoint(s_savepoint);
    return ok;
}

static void warn(wxWindow* win, const wxString& message)
{
    mmErrorDialogs::MessageWarning(win, message, _t("Gold Savings Plan"));
}

static bool confirm(wxWindow* win, const wxString& message)
{
    return wxMessageBox(message + "\n\n" + _t("Do you want to continue?"),
        _t("Gold Savings Plan"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, win
    ) == wxYES;
}

static void save_failed(wxWindow* win)
{
    mmErrorDialogs::MessageError(win,
        _t("It could not be saved. Nothing was changed."),
        _t("Gold Savings Plan")
    );
}

static void add_label(wxWindow* win, wxSizer* sizer, const wxString& text)
{
    sizer->Add(new wxStaticText(win, wxID_STATIC, text), g_flagsH);
}

static mmTextCtrl* add_amount(wxWindow* win, wxSizer* sizer, const CurrencyData* currency_n, double value)
{
    mmTextCtrl* text = new mmTextCtrl(win, wxID_ANY, "",
        wxDefaultPosition, wxSize(180, -1), wxALIGN_RIGHT | wxTE_PROCESS_ENTER, currency_n
    );
    text->SetValue(value, currency_n);
    sizer->Add(text, g_flagsExpand);
    return text;
}

// The accounts that can pay into a plan: open money accounts of its currency.
static wxChoice* add_from(
    wxWindow* win, wxSizer* sizer, wxArrayInt64& id_a,
    int64 selected_id, int64 plan_id, int64 currency_id
) {
    wxChoice* choice = new wxChoice(win, wxID_ANY);
    id_a.clear();
    for (const AccountData& account_d : AccountModel::instance().find_data_a(
        TableClause::ORDERBY(AccountCol::NAME_ACCOUNTNAME)
    )) {
        const auto type_id = AccountModel::type_id(account_d);
        if (account_d.m_id == plan_id || account_d.is_closed() ||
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

// -- GoldPlanDialog

GoldPlanDialog::GoldPlanDialog(wxWindow* parent_win)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY, _t("Gold Savings Plans"),
        wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER
    );
    createControls();
    fillList();
    finish_dialog(this);
}

void GoldPlanDialog::createControls()
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);

    w_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition,
        FromDIP(wxSize(900, 260)), wxLC_REPORT | wxLC_SINGLE_SEL
    );
    const std::vector<std::pair<wxString, int>> col_a = {
        { _t("Plan"), 170 }, { _t("Jeweller"), 130 }, { _t("Monthly"), 90 },
        { _t("Instalments"), 90 }, { _t("Next Due"), 90 }, { _t("Paid In"), 95 },
        { _t("Bonus Added"), 95 }, { _t("Balance"), 95 }, { _t("Status"), 130 },
    };
    for (size_t i = 0; i < col_a.size(); ++i) {
        const bool is_number = (i == 2 || i == 5 || i == 6 || i == 7);
        w_list->InsertColumn(static_cast<long>(i), col_a[i].first,
            is_number ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT, FromDIP(col_a[i].second)
        );
    }
    main_sizer->Add(w_list, 1, wxEXPAND | wxALL, 5);

    wxBoxSizer* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    main_sizer->Add(btn_sizer, 0, wxEXPAND | wxALL, 5);

    wxButton* new_btn = new wxButton(this, wxID_ANY, _tu("&New Plan…"));
    w_edit_btn  = new wxButton(this, wxID_ANY, _tu("&Edit Plan…"));
    w_pay_btn   = new wxButton(this, wxID_ANY, _tu("&Pay Instalment…"));
    w_bonus_btn = new wxButton(this, wxID_ANY, _tu("Add &Bonus…"));
    w_use_btn   = new wxButton(this, wxID_ANY, _tu("&Use for Jewellery…"));
    mmToolTip(w_bonus_btn, _t("Add what the jeweller gives on top of your instalments"));
    mmToolTip(w_use_btn, _t("Pay for jewellery or a coin with this plan"));
    for (wxButton* btn : { new_btn, w_edit_btn, w_pay_btn, w_bonus_btn, w_use_btn })
        btn_sizer->Add(btn, 0, wxRIGHT, 5);
    btn_sizer->AddStretchSpacer();
    btn_sizer->Add(new wxButton(this, wxID_CANCEL, _t("&Close ")));

    new_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        GoldPlanEditDialog dlg(this, nullptr);
        if (dlg.ShowModal() == wxID_OK) {
            m_changed = true;
            fillList(dlg.account_id());
        }
    });
    w_edit_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onEdit(); });
    w_pay_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        onEntry(GoldPlanEntryDialog::MODE_PAY);
    });
    w_bonus_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        onEntry(GoldPlanEntryDialog::MODE_BONUS);
    });
    w_use_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        onEntry(GoldPlanEntryDialog::MODE_USE);
    });
    w_list->Bind(wxEVT_LIST_ITEM_SELECTED,   [this](wxListEvent&) { updateButtons(); });
    w_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { updateButtons(); });
    w_list->Bind(wxEVT_LIST_ITEM_ACTIVATED,  [this](wxListEvent&) { onEdit(); });
}

void GoldPlanDialog::fillList(int64 select_id)
{
    const mmDate today = mmDate::today();
    m_plan_a = GoldPlan::find_all();
    w_list->DeleteAllItems();

    for (size_t i = 0; i < m_plan_a.size(); ++i) {
        const GoldPlan& plan = m_plan_a[i];
        const AccountData account_d = *plan.account_n();
        const GoldPlan::State s = plan.state();
        auto money = [&account_d](double value) {
            return AccountModel::instance().value_number_currency(account_d, value);
        };

        wxString status;
        if (account_d.is_closed())
            status = _t("Closed");
        else if (!s.complete)
            status = (s.next_due < today) ? _t("Instalment overdue") : _t("Running");
        else if (s.bonus_in + s_cent < plan.m_bonus)
            status = _t("Bonus to be added");
        else
            status = _t("Ready to use");

        const long row = static_cast<long>(i);
        w_list->InsertItem(row, account_d.m_name);
        w_list->SetItem(row, 1, account_d.m_held_at);
        w_list->SetItem(row, 2, money(plan.m_monthly));
        w_list->SetItem(row, 3, wxString::Format("%d / %d", s.paid, plan.m_months));
        w_list->SetItem(row, 4, (s.complete || account_d.is_closed())
            ? wxString("") : mmGetDateForDisplay(s.next_due.isoDate())
        );
        w_list->SetItem(row, 5, money(s.paid_in));
        w_list->SetItem(row, 6, money(s.bonus_in));
        w_list->SetItem(row, 7, money(s.balance));
        w_list->SetItem(row, 8, status);

        if (account_d.m_id == select_id || (select_id == -1 && i == 0))
            w_list->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }
    updateButtons();
}

int GoldPlanDialog::selected() const
{
    const long i = w_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return (i >= 0 && i < static_cast<long>(m_plan_a.size())) ? static_cast<int>(i) : -1;
}

void GoldPlanDialog::updateButtons()
{
    const int i = selected();
    const AccountData* account_n = (i >= 0) ? m_plan_a[i].account_n() : nullptr;
    const bool is_open = account_n && account_n->is_open();
    w_edit_btn->Enable(is_open);
    w_pay_btn->Enable(is_open);
    w_bonus_btn->Enable(is_open);
    w_use_btn->Enable(is_open);
}

void GoldPlanDialog::onEdit()
{
    const int i = selected();
    if (i < 0 || !w_edit_btn->IsEnabled())
        return;
    GoldPlanEditDialog dlg(this, &m_plan_a[i]);
    if (dlg.ShowModal() == wxID_OK) {
        m_changed = true;
        fillList(dlg.account_id());
    }
}

void GoldPlanDialog::onEntry(int mode)
{
    const int i = selected();
    if (i < 0)
        return;
    const GoldPlan plan = m_plan_a[i];
    const GoldPlan::State s = plan.state();

    if (mode == GoldPlanEntryDialog::MODE_PAY && s.complete) {
        warn(this, _t("All instalments of this plan are paid."));
        return;
    }
    if (mode == GoldPlanEntryDialog::MODE_USE) {
        if (s.balance < s_cent) {
            warn(this, _t("There is no money in this plan."));
            return;
        }
        if (!s.complete && !confirm(this, _t("Not all instalments of this plan are paid.")))
            return;
        if (s.bonus_in + s_cent < plan.m_bonus && !confirm(this,
            _t("The jeweller's bonus has not been added. If it pays for this item, add it first.")
        ))
            return;
    }

    GoldPlanEntryDialog dlg(this, plan, static_cast<GoldPlanEntryDialog::MODE>(mode));
    if (dlg.ShowModal() == wxID_OK) {
        m_changed = true;
        fillList(plan.m_account_id);
    }
}

// -- GoldPlanEditDialog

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

    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);
    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1, 1);
    main_sizer->Add(grid, 0, wxEXPAND | wxALL, 5);

    add_label(this, grid, _t("Jeweller"));
    w_jeweller_text = new wxTextCtrl(this, wxID_ANY, account_n ? account_n->m_held_at : wxString(""));
    grid->Add(w_jeweller_text, g_flagsExpand);

    add_label(this, grid, _t("Plan Name"));
    w_name_text = new wxTextCtrl(this, wxID_ANY, account_n ? account_n->m_name : wxString(""));
    mmToolTip(w_name_text, _t("The plan is kept as an account with this name"));
    grid->Add(w_name_text, g_flagsExpand);

    add_label(this, grid, _t("Monthly Instalment"));
    w_monthly_text = add_amount(this, grid, currency_n, m_plan.m_monthly);

    add_label(this, grid, _t("Months You Pay"));
    w_months_spin = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
        wxSP_ARROW_KEYS, 1, GoldPlan::MAX_MONTHS, m_plan.m_months
    );
    grid->Add(w_months_spin, g_flagsExpand);

    add_label(this, grid, _t("Jeweller's Bonus"));
    w_bonus_text = add_amount(this, grid, currency_n, m_plan.m_bonus);
    mmToolTip(w_bonus_text,
        _t("What the jeweller adds at the end, often one more instalment. It counts only after you add it.")
    );

    add_label(this, grid, _t("First Instalment Date"));
    w_start_picker = new mmDatePicker(this, wxID_ANY);
    grid->Add(w_start_picker->mmGetLayout(false));
    if (account_n) {
        mmDate start = account_n->m_open_date;
        w_start_picker->setValue(start.dateTime());
    }

    add_label(this, grid, _t("Already Paid"));
    w_already_text = add_amount(this, grid, currency_n, account_n ? account_n->m_open_balance : 0.0);
    mmToolTip(w_already_text,
        _t("The total paid before you added this plan here. It is not taken from any account.")
    );

    add_label(this, grid, _t("Pay From"));
    w_from_choice = add_from(this, grid, m_from_id_a,
        m_plan.m_from_account_id, m_plan.m_account_id, currency_n->m_id
    );

    w_remind_cb = new wxCheckBox(this, wxID_ANY,
        _t("Show instalments in Scheduled Transactions")
    );
    w_remind_cb->SetValue(m_is_new || m_plan.schedule_id() > 0);
    main_sizer->Add(w_remind_cb, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

    add_buttons(this, main_sizer);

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
    double already = 0.0;
    if (!w_monthly_text->checkValue(plan.m_monthly) ||
        !w_bonus_text->checkValue(plan.m_bonus) ||
        !w_already_text->checkValue(already)
    )
        return;
    if (plan.m_monthly < s_cent)
        return warn(this, _t("Enter the monthly instalment."));
    plan.m_months = w_months_spin->GetValue();
    if (already > plan.m_monthly * plan.m_months + s_cent)
        return warn(this, _t("Already Paid is more than the whole plan."));

    plan.m_from_account_id = chosen_id(w_from_choice, m_from_id_a);
    const bool remind = w_remind_cb->GetValue();
    if (remind && plan.m_from_account_id <= 0)
        return warn(this, _t("Choose the account you pay from, or turn off Scheduled Transactions."));

    const mmDate start = mmDate(w_start_picker->GetValue());
    if (!m_is_new) {
        for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(plan.m_account_id)) {
            if (trx_d.is_valid() && trx_d.m_date() < start)
                return warn(this, _t("This plan has entries before the first instalment date."));
        }
    }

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
    account_d.m_open_balance = already;

    begin_save();
    bool ok = AccountModel::instance().save_data_n(account_d) != nullptr;
    plan.m_account_id = account_d.m_id;
    ok = ok && plan.save();
    ok = ok && plan.sync_schedule(remind);
    if (!end_save(ok))
        return save_failed(this);

    m_plan = plan;
    EndModal(wxID_OK);
}

// -- GoldPlanEntryDialog

GoldPlanEntryDialog::GoldPlanEntryDialog(wxWindow* parent_win, const GoldPlan& plan, MODE mode) :
    m_plan(plan),
    m_state(plan.state()),
    m_mode(mode)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxDialog::Create(parent_win, wxID_ANY,
        m_mode == MODE_PAY   ? _t("Pay Instalment") :
        m_mode == MODE_BONUS ? _t("Add Jeweller's Bonus") :
                               _t("Use for Jewellery")
    );
    createControls();
    finish_dialog(this);
}

void GoldPlanEntryDialog::createControls()
{
    const AccountData* account_n = m_plan.account_n();
    const CurrencyData* currency_n = AccountModel::instance().get_data_currency_p(*account_n);

    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    SetSizer(main_sizer);
    wxStaticText* heading = new wxStaticText(this, wxID_STATIC, account_n->m_name);
    heading->SetFont(GetFont().Bold());
    main_sizer->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, 10);

    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1, 1);
    main_sizer->Add(grid, 0, wxEXPAND | wxALL, 5);

    if (m_mode == MODE_USE) {
        add_label(this, grid, _t("Item Bought"));
        w_item_text = new wxTextCtrl(this, wxID_ANY, "");
        mmToolTip(w_item_text, _t("It is added to Assets as Jewellery"));
        grid->Add(w_item_text, g_flagsExpand);
    }

    add_label(this, grid, _t("Date"));
    w_date_picker = new mmDatePicker(this, wxID_ANY);
    grid->Add(w_date_picker->mmGetLayout(false));

    const double bonus_left = m_plan.m_bonus - m_state.bonus_in;
    add_label(this, grid, m_mode == MODE_USE ? _t("Paid from This Plan") : _t("Amount"));
    w_amount_text = add_amount(this, grid, currency_n,
        m_mode == MODE_PAY   ? m_plan.m_monthly :
        m_mode == MODE_BONUS ? (bonus_left > 0 ? bonus_left : 0.0) :
                               m_state.balance
    );

    if (m_mode == MODE_USE) {
        add_label(this, grid, _t("Extra Paid"));
        w_extra_text = add_amount(this, grid, currency_n, 0.0);
        mmToolTip(w_extra_text, _t("Making charges, GST, or a higher price, paid from another account"));
    }
    if (m_mode != MODE_BONUS) {
        add_label(this, grid, m_mode == MODE_USE ? _t("Extra Paid From") : _t("Pay From"));
        w_from_choice = add_from(this, grid, m_from_id_a,
            m_plan.m_from_account_id, m_plan.m_account_id, account_n->m_currency_id
        );
    }

    add_label(this, grid, _t("Notes"));
    w_notes_text = new wxTextCtrl(this, wxID_ANY, "",
        wxDefaultPosition, wxSize(260, 60), wxTE_MULTILINE
    );
    grid->Add(w_notes_text, g_flagsExpand);

    add_buttons(this, main_sizer);
    Bind(wxEVT_BUTTON, &GoldPlanEntryDialog::onOk, this, wxID_OK);
}

void GoldPlanEntryDialog::onOk(wxCommandEvent& WXUNUSED(event))
{
    const AccountData account_d = *m_plan.account_n();
    const mmDate date = mmDate(w_date_picker->GetValue());

    wxString item;
    if (m_mode == MODE_USE) {
        item = w_item_text->GetValue().Trim().Trim(false);
        if (item.empty())
            return mmErrorDialogs::InvalidName(w_item_text);
    }

    double amount = 0.0;
    double extra = 0.0;
    if (!w_amount_text->checkValue(amount))
        return;
    if (w_extra_text && !w_extra_text->checkValue(extra))
        return;
    if (amount < s_cent)
        return warn(this, _t("Enter the amount."));

    const int64 from_id = chosen_id(w_from_choice, m_from_id_a);
    const bool needs_from = (m_mode == MODE_PAY) || (extra >= s_cent);
    if (needs_from && from_id <= 0)
        return warn(this, _t("Choose the account you pay from."));

    if (!is_date_allowed(this, account_d, date))
        return;
    if (needs_from) {
        const AccountData from_d = *AccountModel::instance().get_idN_data_n(from_id);
        if (!is_date_allowed(this, from_d, date))
            return;
        // asks the user, if the account goes below its limit
        SchedData limit_d = SchedData();
        limit_d.m_type       = TrxType(TrxType::e_withdrawal);
        limit_d.m_account_id = from_id;
        limit_d.m_amount     = (m_mode == MODE_PAY) ? amount : extra;
        if (!SchedModel::instance().is_data_allowed(limit_d))
            return;
    }

    if (m_mode == MODE_PAY) {
        const double left = m_plan.m_monthly * m_plan.m_months - m_state.paid_in;
        if (amount > left + s_cent && !confirm(this,
            _t("This is more than what is left to pay in the plan.")
        ))
            return;
    }
    else if (m_mode == MODE_BONUS) {
        if (!m_state.complete && !confirm(this,
            _t("Not all instalments of this plan are paid. The bonus is usually added at the end.")
        ))
            return;
        if (m_plan.m_bonus >= s_cent && m_state.bonus_in + amount > m_plan.m_bonus + s_cent &&
            !confirm(this, _t("This is more than the bonus of the plan."))
        )
            return;
    }
    else if (amount > m_state.balance + s_cent) {
        return warn(this, _t("The plan does not have this much money."));
    }

    if (!save(date, amount, extra, from_id, item))
        return save_failed(this);
    EndModal(wxID_OK);
}

bool GoldPlanEntryDialog::save(
    const mmDate& date, double amount, double extra, int64 from_id, const wxString& item
) {
    AccountData account_d = *m_plan.account_n();
    const wxString notes = w_notes_text->GetValue().Trim();

    auto new_trx = [&](mmChoiceId type_id, int64 account_id, double value) {
        TrxData trx_d = TrxData();
        trx_d.m_datetime   = mmDateTime(date);
        trx_d.m_type       = TrxType(type_id);
        trx_d.m_account_id = account_id;
        trx_d.m_amount     = value;
        trx_d.m_to_amount  = value;
        trx_d.m_notes      = notes;
        return trx_d;
    };

    begin_save();
    bool ok = true;

    if (m_mode == MODE_PAY) {
        TrxData trx_d = new_trx(TrxType::e_transfer, from_id, amount);
        trx_d.m_to_account_id_n = m_plan.m_account_id;
        trx_d.m_category_id_n   = GoldPlan::instalment_category();
        ok = trx_d.m_category_id_n > 0 && TrxModel::instance().save_trx_n(trx_d);
        // the paid instalment must not be asked for again
        ok = ok && m_plan.sync_schedule(m_plan.schedule_id() > 0);
        return end_save(ok);
    }

    const wxString jeweller = account_d.m_held_at.empty() ? account_d.m_name : account_d.m_held_at;
    const int64 payee_id = GoldPlan::payee(jeweller);
    ok = payee_id > 0;

    if (m_mode == MODE_BONUS) {
        TrxData trx_d = new_trx(TrxType::e_deposit, m_plan.m_account_id, amount);
        trx_d.m_payee_id_n    = payee_id;
        trx_d.m_category_id_n = GoldPlan::bonus_category();
        ok = ok && trx_d.m_category_id_n > 0 && TrxModel::instance().save_trx_n(trx_d);
        return end_save(ok);
    }

    // The jewellery becomes an asset that is worth what was paid for it.
    AssetData asset_d = AssetData();
    asset_d.m_type       = AssetType(AssetType::e_jewellery);
    asset_d.m_name       = item;
    asset_d.m_start_date = date;
    asset_d.m_notes      = notes;
    ok = ok && AssetModel::instance().add_data_n(asset_d);

    const int64 category_id = GoldPlan::purchase_category();
    ok = ok && category_id > 0;
    auto pay_asset = [&](int64 account_id, double value) {
        TrxData trx_d = new_trx(TrxType::e_withdrawal, account_id, value);
        trx_d.m_payee_id_n    = payee_id;
        trx_d.m_category_id_n = category_id;
        trx_d.m_number        = item;
        if (!TrxModel::instance().save_trx_n(trx_d))
            return false;
        TrxLinkModel::instance().save_asset_record(trx_d.m_id, asset_d.m_id);
        return TrxLinkModel::instance().get_trx_data_n(trx_d.m_id) != nullptr;
    };
    ok = ok && pay_asset(m_plan.m_account_id, amount);
    if (extra >= s_cent)
        ok = ok && pay_asset(from_id, extra);
    if (ok)
        TrxLinkModel::instance().update_asset_value(&asset_d);

    // Nothing is left: the plan is finished.
    if (ok && m_state.balance - amount < s_cent) {
        account_d.m_status = AccountStatus(AccountStatus::e_closed);
        ok = AccountModel::instance().save_data_n(account_d) != nullptr;
        ok = ok && m_plan.sync_schedule(false);
    }
    return end_save(ok);
}
