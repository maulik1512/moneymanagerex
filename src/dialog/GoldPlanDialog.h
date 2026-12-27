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
#include "model/GoldPlan.h"

class mmDatePicker;
class mmTextCtrl;

// The list of gold savings plans.
class GoldPlanDialog : public wxDialog
{
private:
    std::vector<GoldPlan> m_plan_a;
    bool m_changed = false;

    wxListCtrl* w_list      = nullptr;
    wxButton*   w_edit_btn  = nullptr;
    wxButton*   w_pay_btn   = nullptr;
    wxButton*   w_bonus_btn = nullptr;
    wxButton*   w_use_btn   = nullptr;

public:
    explicit GoldPlanDialog(wxWindow* parent_win);
    bool is_changed() const { return m_changed; }

private:
    void createControls();
    void fillList(int64 select_id = -1);
    void updateButtons();
    int  selected() const;
    void onEdit();
    void onEntry(int mode);
};

// Add a plan or change its terms.
class GoldPlanEditDialog : public wxDialog
{
private:
    GoldPlan m_plan;
    bool m_is_new;
    bool m_bonus_typed = false;
    wxArrayInt64 m_from_id_a;

    wxTextCtrl*   w_name_text     = nullptr;
    wxTextCtrl*   w_jeweller_text = nullptr;
    mmTextCtrl*   w_monthly_text  = nullptr;
    wxSpinCtrl*   w_months_spin   = nullptr;
    mmTextCtrl*   w_bonus_text    = nullptr;
    mmDatePicker* w_start_picker  = nullptr;
    mmTextCtrl*   w_already_text  = nullptr;
    wxChoice*     w_from_choice   = nullptr;
    wxCheckBox*   w_remind_cb     = nullptr;

public:
    GoldPlanEditDialog(wxWindow* parent_win, const GoldPlan* plan_n);
    int64 account_id() const { return m_plan.m_account_id; }

private:
    void createControls();
    void onOk(wxCommandEvent& event);
};

// Pay an instalment, add the jeweller's bonus, or use the plan for jewellery.
class GoldPlanEntryDialog : public wxDialog
{
public:
    enum MODE { MODE_PAY = 0, MODE_BONUS, MODE_USE };

private:
    const GoldPlan m_plan;
    const GoldPlan::State m_state;
    const MODE m_mode;
    wxArrayInt64 m_from_id_a;

    wxTextCtrl*   w_item_text   = nullptr;
    mmDatePicker* w_date_picker = nullptr;
    mmTextCtrl*   w_amount_text = nullptr;
    mmTextCtrl*   w_extra_text  = nullptr;
    wxChoice*     w_from_choice = nullptr;
    wxTextCtrl*   w_notes_text  = nullptr;

public:
    GoldPlanEntryDialog(wxWindow* parent_win, const GoldPlan& plan, MODE mode);

private:
    void createControls();
    void onOk(wxCommandEvent& event);
    bool save(const mmDate& date, double amount, double extra, int64 from_id, const wxString& item);
};
