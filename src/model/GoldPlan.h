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
#include "base/mmDate.h"
#include "AccountModel.h"
#include "TrxModel.h"

// GoldPlan is a jeweller's monthly gold savings plan (e.g., pay 9 months and
// the jeweller adds one more instalment).
//
// The plan itself is an ordinary Term account:
//   opening date    = date of the first instalment
//   opening balance = paid before the plan was added (by an earlier version)
//   transfer in     = instalment
//   deposit with category "Gold Savings:Jeweller's Bonus" = bonus
//   deposit with category "Gold Savings:Plan Gain", or
//   withdrawal with category "Gold Savings:Plan Loss" = the difference between
//     the final value given by the jeweller and what was put in; one per plan
//   other withdrawals = money used for jewellery
// Only the terms, which have no place in the account, are stored separately,
// in INFOTABLE_V1 (key GOLD_PLAN_<account id>). There is no schema change, and
// the official MMEX opens the database as usual.
// The state is always calculated from the transactions; it is never stored.

struct GoldPlan
{
    enum STATUS {
        RUNNING = 0,    // instalments are still to be paid, and nothing was taken out
        COMPLETED,      // all are paid, and nothing was taken out
        PARTLY_USED,    // money was taken out, and something is left
        REDEEMED        // it was used, and less than 1 is left
    };

    struct State
    {
        STATUS status   = RUNNING;
        double paid_in  = 0.0;  // instalments, without the bonus
        double bonus_in = 0.0;
        double gain     = 0.0;  // negative if it is a loss; without the bonus
        bool   has_gain = false;    // a gain or loss was recorded
        double used     = 0.0;  // taken out, e.g., for jewellery
        double balance  = 0.0;
        int    paid     = 0;    // number of complete instalments
        bool   complete = false;
        mmDate next_due = mmDate::invalid(); // valid only if not complete

        // the next instalment is asked for
        bool is_due() const { return status == RUNNING; }
        // Money was taken out, so no more instalments are asked for.
        bool is_used() const { return status == PARTLY_USED || status == REDEEMED; }
        auto status_name() const -> const wxString;
        // the balance without the small rest of a redeemed plan
        double shown_balance() const;

        // the result of the whole plan, also after it was used
        bool has_profit() const { return has_gain || bonus_in > 0; }
        double profit() const { return bonus_in + gain; }
        // what was paid in for the money that is still in the plan
        double put_in() const;
    };

    static const int MAX_MONTHS = 120;

    int64  m_account_id      = -1;
    double m_monthly         = 0.0;
    int    m_months          = 0;
    double m_bonus           = 0.0;
    int64  m_from_account_id = -1; // set by an earlier version; only suggested

    static auto find_all() -> std::vector<GoldPlan>;
    // fill the plan of an account; return false if the account is not a plan
    static bool find(int64 account_id, GoldPlan& plan);
    static bool is_plan(int64 account_id);
    // The account is a plan from which money was taken out. Its entry in Scheduled
    // Transactions is not asked for, but it is kept, because this may be undone.
    static bool is_used_plan(int64 account_id);
    static auto instalment_category() -> int64;
    static auto bonus_category() -> int64;
    static auto gain_category() -> int64;
    static auto loss_category() -> int64;
    static auto purchase_category() -> int64;
    static auto digital_category() -> int64;
    // jewellery that was bought for somebody else; an expense
    static auto gift_category() -> int64;
    static auto payee(const wxString& name) -> int64;

    bool save() const;
    auto account_n() const -> const AccountData*;
    auto state() const -> State;
    // the entries for the gain or loss: one, unless the user has added others
    auto gain_entries() const -> TrxModel::DataA;
    // the account that paid the last instalment, or -1
    auto last_account() const -> int64;
    // an amount with its sign, and the percentage of what was paid in
    auto profit_text(double profit, double paid_in) const -> wxString;
    // the due date of an instalment (0 is the first)
    auto due_date(int instalment) const -> mmDate;

    // the monthly entry in Scheduled Transactions, or -1
    auto schedule_id() const -> int64;
    // Update the monthly entry of an earlier version, if there is one. It is
    // removed when all instalments are paid. It is not changed while money is
    // taken out, see is_used_plan(). No entry is created.
    bool update_schedule() const;
};
