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
#include "AccountModel.h"
#include "TrxModel.h"

// A fixed deposit (FD), a recurring deposit (RD), an EPF, a PPF or an NPS
// account. It follows the rules of Tijori, the Android app of the same owner.
//
// It is an ordinary Term account, so that it counts in every total. Only the
// terms, which have no place in the account, are stored separately, in
// INFOTABLE_V1 (key DEPOSIT_TERMS_<account id>). There is no schema change, and
// the official MMEX opens the database as usual.
//   bank                 = held at
//   account number       = account number
//   transfer in          = money put in
//   deposit, FD and RD   = interest added to the deposit
//   deposit, EPF/PPF/NPS = own contribution, unless its category is interest,
//                          employer share or a value gain (growth)
//   transfer out         = money taken out, or paid back on closing
// Everything that is shown is worked out from the entries; it is never stored.
// What is worked out from the terms (the value today, the value at maturity,
// the interest of the year) is an estimate. It is marked so, and it is never
// counted in a total.

struct DepositAccount
{
    enum KIND { FD = 0, RD, EPF, PPF, NPS, KIND_COUNT };
    enum COMPOUNDING { SIMPLE = 0, MONTHLY, QUARTERLY, HALF_YEARLY, YEARLY };
    enum STATUS { RUNNING = 0, MATURED, CLOSED };

    struct State
    {
        STATUS status    = RUNNING;
        // the opening balance, and money put in; withdrawals never lower it
        double put_in    = 0.0;
        // interest added, employer share added, or a change of value (can be negative)
        double growth    = 0.0;
        // money taken out or paid back, without what was recorded as a loss
        double taken_out = 0.0;
        // what was recorded as a loss on closing
        double loss      = 0.0;
        double balance   = 0.0;
        // FD: money was put in after the start date, or more than once
        bool   late_money = false;

        // RD
        int    paid      = 0;
        bool   complete  = false;
        mmDate next_due  = mmDate::invalid(); // valid only if not complete

        // FD and RD: from the terms, an estimate
        bool   has_estimate = false;
        double estimate     = 0.0;      // the value today
        bool   has_maturity = false;    // FD, RD and PPF
        mmDate maturity     = mmDate::invalid();
        double maturity_amount = 0.0;   // FD and RD; an estimate
        int    months_left  = 0;        // it is 0 after the maturity date

        // EPF and PPF, April to March
        double year_put_in     = 0.0;   // put in during the current year (PPF)
        bool   has_year_interest = false;
        double year_interest   = 0.0;   // an estimate for the completed months
        int    year_months     = 0;

        // what was put in less than the value, or else 0
        double gain() const { return growth; }
    };

    // How long a deposit runs, as years, months and days, like the tenure of Tijori.
    // Only the maturity date is stored.
    struct Tenure
    {
        int years  = 0;
        int months = 0;
        int days   = 0;

        bool is_empty() const { return years == 0 && months == 0 && days == 0; }
        // the maturity date of a deposit that starts on a date
        auto end_from(const mmDate& start) const -> mmDate;
        // The tenure between two dates; false if it does not end after it starts.
        static bool between(const mmDate& start, const mmDate& end, Tenure& tenure);
    };

    int64       m_account_id = -1;
    KIND        m_kind       = FD;
    double      m_amount     = 0.0;     // FD: the amount; RD: the instalment
    double      m_rate       = 0.0;     // percent a year; EPF and PPF: the declared rate
    // FD and RD: the maturity date, which is always set. PPF: the date that the
    // owner enters, or invalid if there is none. The tenure follows from it.
    mmDate      m_maturity   = mmDate::invalid();
    COMPOUNDING m_compounding = QUARTERLY;
    mmDate      m_start      = mmDate::invalid();   // invalid: the opening date
    int64       m_from_account_id = -1; // RD: the account that pays; only suggested

    static auto find_all() -> std::vector<DepositAccount>;
    // fill the terms of an account; return false if it is not a deposit
    static bool find(int64 account_id, DepositAccount& deposit);
    static bool is_deposit(int64 account_id);

    static auto kind_name(KIND kind) -> const wxString;
    static auto kind_plural(KIND kind) -> const wxString;
    static auto compounding_name(COMPOUNDING c) -> const wxString;
    static auto status_name(STATUS status) -> const wxString;
    // FD and RD have a term and are closed by paying back; the others are accounts
    static bool has_term(KIND kind) { return kind == FD || kind == RD; }
    static bool is_provident(KIND kind) { return kind == EPF || kind == PPF || kind == NPS; }

    // The categories are created when they are first needed.
    static auto interest_category(KIND kind) -> int64;
    static auto loss_category() -> int64;
    static auto contribution_category() -> int64;
    static auto employer_category() -> int64;
    static auto value_gain_category() -> int64;
    static auto value_loss_category() -> int64;
    static auto withdrawal_category() -> int64;
    static auto payee(const wxString& name) -> int64;

    bool save() const;
    auto account_n() const -> const AccountData*;
    auto start() const -> mmDate;
    auto state() const -> State;
    // FD, RD and PPF; invalid for the others, and for a PPF without a maturity date
    auto maturity_date() const -> mmDate;
    // the whole months from the start to the maturity, at least 1 (FD and RD)
    int term_months() const;
    // The name of the open account of a kind, or an empty text. There can be only
    // one EPF, one PPF and one NPS account.
    static auto open_account_name(KIND kind) -> wxString;
    // FD and RD: what the terms say that it is worth on a day; an estimate
    double estimate_on(const mmDate& date) const;
    // the due date of an instalment (0 is the first)
    auto due_date(int instalment) const -> mmDate;
    // the bank, or else the name of the account
    auto payee_name() const -> wxString;

    // the account that paid the last instalment or put in the last money, or -1
    auto last_account() const -> int64;
    // the monthly entry of an RD in Scheduled Transactions, or -1
    auto schedule_id() const -> int64;
    // Create the entry; the first one is asked for on the first due date.
    bool create_schedule(int64 from_account_id) const;
    // Change the entry after a payment or a change of terms. It is removed when
    // all instalments are paid, or the deposit is closed.
    bool update_schedule() const;
};
