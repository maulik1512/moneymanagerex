/*******************************************************
Copyright (C) 2014 - 2020 Nikolay Akimov
Copyright (C) 2022 Mark Whalley (mark@ipx.co.uk)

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

#include <map>
#include <vector>
#include "base/_defs.h"
#include "base/_types.h"
#include "util/mmDateRange.h"

class htmlWidgetStocks
{
protected:
    wxString m_title;
    double m_total;

public:
    htmlWidgetStocks();
    ~htmlWidgetStocks();

    double get_total() { return m_total; }
    const wxString getHTMLText();
};

class htmlWidgetTop7Categories
{
private:
    wxString m_title;
    mmDateRange* m_date_range;

public:
    explicit htmlWidgetTop7Categories();
    ~htmlWidgetTop7Categories();

    const wxString getHTMLText();
    void getTopCategoryStats(
        std::vector<std::pair<wxString, double>>& categoryStats,
        const mmDateRange* date_range
    ) const;
};

class htmlWidgetBillsAndDeposits
{
private:
    wxString m_title;
    mmDateRange* m_date_range;

public:
    explicit htmlWidgetBillsAndDeposits(
        const wxString& title,
        mmDateRange* date_range = new mmAllTime()
    );
    ~htmlWidgetBillsAndDeposits();

    const wxString getHTMLText();
};

class htmlWidgetIncomeVsExpenses
{
public:
    ~htmlWidgetIncomeVsExpenses();

    const wxString getHTMLText();
};

class htmlWidgetStatistics
{
public:
    ~htmlWidgetStatistics();

    const wxString getHTMLText();
};

class htmlWidgetGrandTotals
{
public:
    ~htmlWidgetGrandTotals();

    const wxString getHTMLText(
        double net_worth, double reconciled,
        // the names and the values of the parts; the first one is always shown
        const std::vector<std::pair<wxString, double>>& part_a
    );
};

class htmlWidgetAssets
{
public:
    ~htmlWidgetAssets();

    const wxString getHTMLText();
};

class htmlWidgetAccounts
{
private:
    std::map<int64, std::pair<double, double>> accountStats_;

public:
    htmlWidgetAccounts();
    ~htmlWidgetAccounts();

    const wxString displayAccounts(double& tBalance, double& tReconciled, int type);
    void get_account_stats();
    // {reconciled, balance} of the transactions of an account
    auto account_stats(int64 account_id) -> std::pair<double, double> {
        return accountStats_[account_id];
    }
};

// Gold savings plans, digital gold, and jewellery.
// They are left out of the other lists of accounts.
class htmlWidgetGold
{
private:
    double m_plans = 0.0;
    double m_plans_reconciled = 0.0;
    double m_digital = 0.0;
    double m_jewellery = 0.0;

public:
    // the plans that have money; it also works out their totals
    auto getPlansText(htmlWidgetAccounts& accounts) -> const wxString;
    // digital gold and jewellery
    auto getHeldText() -> const wxString;
    double get_plans() const { return m_plans; }
    double get_plans_reconciled() const { return m_plans_reconciled; }
    double get_digital() const { return m_digital; }
    double get_jewellery() const { return m_jewellery; }
};

// Fixed and recurring deposits and PPF accounts that mature within 90 days, or
// matured and are not closed. Their balances are in the totals already, as for any
// account; this only lists them. The amount worked out from the rate is an estimate.
class htmlWidgetDeposits
{
public:
    auto getHTMLText() -> const wxString;
};

class htmlWidgetCurrency
{
public:
    ~htmlWidgetCurrency();

    const wxString getHtmlText();
};
