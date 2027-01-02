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

#include "DepositAccount.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "CategoryModel.h"
#include "InfoModel.h"
#include "PayeeModel.h"
#include "SchedModel.h"
#include "TrxModel.h"

static const wxString s_key_prefix = "DEPOSIT_TERMS_";
static const double s_cent = 0.005;
static const double s_days_per_year = 365.0;

static const char* const s_kind_key[DepositAccount::KIND_COUNT] = {
    "FD", "RD", "EPF", "PPF", "NPS"
};
// the same names as in Tijori
static const char* const s_compounding_key[] = {
    "SIMPLE", "MONTHLY", "QUARTERLY", "HALF_YEARLY", "YEARLY"
};

static wxString key_of(int64 account_id)
{
    return s_key_prefix + account_id.ToString();
}

// The terms of all accounts. They are asked for every account of the navigator, so
// they are read once and kept until the table is changed.
static const std::map<int64, wxString>& terms_map()
{
    static std::map<int64, wxString> term_m;
    static std::size_t change_c = static_cast<std::size_t>(-1);
    InfoModel& model = InfoModel::instance();
    if (change_c != model.change_count()) {
        term_m.clear();
        for (const InfoData& info_d : model.find_data_a(
            InfoCol::WHERE_INFONAME(OP_LK, s_key_prefix + "%")
        )) {
            wxString id_str;
            wxLongLong_t id = 0;
            if (info_d.m_name.StartsWith(s_key_prefix, &id_str) && id_str.ToLongLong(&id))
                term_m[int64(id)] = info_d.m_value;
        }
        change_c = model.change_count();
    }
    return term_m;
}

static bool from_json(const wxString& value, DepositAccount& d)
{
    Document j_doc;
    j_doc.Parse(value.utf8_str());
    if (j_doc.HasParseError() || !j_doc.IsObject() ||
        !j_doc.HasMember("KIND") || !j_doc["KIND"].IsString()
    )
        return false;

    const wxString kind = wxString::FromUTF8(j_doc["KIND"].GetString());
    bool is_kind = false;
    for (int i = 0; i < DepositAccount::KIND_COUNT; ++i) {
        if (kind == s_kind_key[i]) {
            d.m_kind = static_cast<DepositAccount::KIND>(i);
            is_kind = true;
        }
    }
    if (!is_kind)
        return false;

    if (j_doc.HasMember("AMOUNT") && j_doc["AMOUNT"].IsNumber())
        d.m_amount = j_doc["AMOUNT"].GetDouble();
    if (j_doc.HasMember("RATE") && j_doc["RATE"].IsNumber())
        d.m_rate = j_doc["RATE"].GetDouble();
    // an earlier version kept the tenure in months; it is turned into a date below
    int legacy_months = 0;
    if (j_doc.HasMember("MONTHS") && j_doc["MONTHS"].IsInt())
        legacy_months = j_doc["MONTHS"].GetInt();
    if (j_doc.HasMember("MATURITY") && j_doc["MATURITY"].IsString())
        d.m_maturity = mmDate(wxString::FromUTF8(j_doc["MATURITY"].GetString()));
    if (j_doc.HasMember("COMPOUNDING") && j_doc["COMPOUNDING"].IsString()) {
        const wxString c = wxString::FromUTF8(j_doc["COMPOUNDING"].GetString());
        for (int i = 0; i < 5; ++i) {
            if (c == s_compounding_key[i])
                d.m_compounding = static_cast<DepositAccount::COMPOUNDING>(i);
        }
    }
    if (j_doc.HasMember("START") && j_doc["START"].IsString())
        d.m_start = mmDate(wxString::FromUTF8(j_doc["START"].GetString()));
    if (j_doc.HasMember("FROM") && j_doc["FROM"].IsInt64())
        d.m_from_account_id = int64(static_cast<wxLongLong_t>(j_doc["FROM"].GetInt64()));

    // the maturity date of a deposit that was saved with months: from the start date
    if (d.m_maturity.isoDate().empty() && legacy_months > 0 && DepositAccount::has_term(d.m_kind)) {
        mmDate start = d.start();
        d.m_maturity = start.plusDateSpan(wxDateSpan::Months(legacy_months));
    }
    return true;
}

// -- dates

static void split_date(const mmDate& date, int& year, int& month, int& day)
{
    const wxString iso = date.isoDate();
    long value = 0;
    iso.Left(4).ToLong(&value);
    year = static_cast<int>(value);
    iso.Mid(5, 2).ToLong(&value);
    month = static_cast<int>(value);
    iso.Mid(8, 2).ToLong(&value);
    day = static_cast<int>(value);
}

static mmDate make_date(int year, int month, int day)
{
    return mmDate(wxString::Format("%04d-%02d-%02d", year, month, day));
}

static int days_in_month(int year, int month)
{
    return static_cast<int>(wxDateTime::GetNumberOfDays(
        static_cast<wxDateTime::Month>(month - 1), year
    ));
}

// the days from the first date to the second one
static int days_between(const mmDate& from, const mmDate& to)
{
    mmDate from_date = from;
    mmDate to_date = to;
    return to_date.daysSince(from_date);
}

// whole months from one date to a later one; 0 if it is not later
static int months_between(const mmDate& from, const mmDate& to)
{
    if (to <= from)
        return 0;
    int fy, fm, fd, ty, tm, td;
    split_date(from, fy, fm, fd);
    split_date(to, ty, tm, td);
    int months = (ty - fy) * 12 + (tm - fm);
    if (td < fd)
        --months;
    return std::max(months, 0);
}

// The year of EPF and PPF is April to March. The year is named by the calendar
// year of its April.
static int scheme_year(const mmDate& date)
{
    int y, m, d;
    split_date(date, y, m, d);
    return (m >= 4) ? y : y - 1;
}

// -- categories

static const wxString s_deposit_parent = "Deposits";
static const wxString s_provident_parent = "Provident & Pension";

// Return the id of a category under a parent; create both if needed.
static int64 category_id(const wxString& parent_name, const wxString& name)
{
    CategoryModel& model = CategoryModel::instance();

    int64 parent_id = -1;
    if (const CategoryData* parent_n = model.get_key_data_n(parent_name, -1)) {
        parent_id = parent_n->m_id;
    }
    else {
        CategoryData parent_d = CategoryData();
        parent_d.m_name = parent_name;
        if (!model.add_data_n(parent_d))
            return -1;
        parent_id = parent_d.m_id;
    }

    if (const CategoryData* cat_n = model.get_key_data_n(name, parent_id))
        return cat_n->m_id;

    CategoryData cat_d = CategoryData();
    cat_d.m_name        = name;
    cat_d.m_parent_id_n = parent_id;
    return model.add_data_n(cat_d) ? cat_d.m_id : int64(-1);
}

// the name of the category of an entry, in lower case; empty if there is none
static wxString category_name(const TrxData& trx_d)
{
    if (trx_d.m_category_id_n <= 0)
        return wxString("");
    const CategoryData* cat_n = CategoryModel::instance().get_idN_data_n(trx_d.m_category_id_n);
    return cat_n ? cat_n->m_name.Lower() : wxString("");
}

int64 DepositAccount::interest_category(KIND kind)
{
    return category_id(has_term(kind) ? s_deposit_parent : s_provident_parent, "Interest Received");
}
int64 DepositAccount::loss_category()         { return category_id(s_deposit_parent, "Deposit Loss"); }
int64 DepositAccount::contribution_category() { return category_id(s_provident_parent, "Own Contribution"); }
int64 DepositAccount::employer_category()     { return category_id(s_provident_parent, "Employer Share"); }
int64 DepositAccount::value_gain_category()   { return category_id(s_provident_parent, "Value Gain"); }
int64 DepositAccount::value_loss_category()   { return category_id(s_provident_parent, "Value Loss"); }
int64 DepositAccount::withdrawal_category()   { return category_id(s_provident_parent, "Withdrawal"); }

int64 DepositAccount::payee(const wxString& name)
{
    if (const PayeeData* payee_n = PayeeModel::instance().get_name_data_n(name))
        return payee_n->m_id;

    PayeeData payee_d = PayeeData();
    payee_d.m_name = name;
    return PayeeModel::instance().add_data_n(payee_d) ? payee_d.m_id : int64(-1);
}

// -- names

const wxString DepositAccount::kind_name(KIND kind)
{
    switch (kind) {
    case FD:  return _t("Fixed Deposit");
    case RD:  return _t("Recurring Deposit");
    case EPF: return _t("EPF");
    case PPF: return _t("PPF");
    default:  return _t("NPS");
    }
}

const wxString DepositAccount::kind_plural(KIND kind)
{
    switch (kind) {
    case FD:  return _t("Fixed Deposits");
    case RD:  return _t("Recurring Deposits");
    case EPF: return _t("EPF");
    case PPF: return _t("PPF");
    default:  return _t("NPS");
    }
}

const wxString DepositAccount::compounding_name(COMPOUNDING c)
{
    switch (c) {
    case SIMPLE:      return _t("Simple Interest");
    case MONTHLY:     return _t("Monthly");
    case HALF_YEARLY: return _t("Half-Yearly");
    case YEARLY:      return _t("Yearly");
    default:          return _t("Quarterly");
    }
}

const wxString DepositAccount::status_name(STATUS status)
{
    switch (status) {
    case MATURED: return _t("Matured");
    case CLOSED:  return _t("Closed");
    default:      return _t("Running");
    }
}

// -- find and save

bool DepositAccount::find(int64 account_id, DepositAccount& deposit)
{
    if (account_id <= 0)
        return false;
    const auto& term_m = terms_map();
    const auto it = term_m.find(account_id);
    if (it == term_m.end())
        return false;
    DepositAccount found;
    found.m_account_id = account_id;
    if (!found.account_n() || !from_json(it->second, found))
        return false;
    deposit = found;
    return true;
}

bool DepositAccount::is_deposit(int64 account_id)
{
    DepositAccount deposit;
    return find(account_id, deposit);
}

// Deposits whose account was deleted are left out.
std::vector<DepositAccount> DepositAccount::find_all()
{
    std::vector<DepositAccount> deposit_a;
    for (const auto& term : terms_map()) {
        DepositAccount deposit;
        deposit.m_account_id = term.first;
        if (deposit.account_n() && from_json(term.second, deposit))
            deposit_a.push_back(deposit);
    }

    // open deposits first, then by kind and name
    std::sort(deposit_a.begin(), deposit_a.end(), [](const DepositAccount& x, const DepositAccount& y) {
        const AccountData* x_n = x.account_n();
        const AccountData* y_n = y.account_n();
        if (x_n->is_open() != y_n->is_open())
            return x_n->is_open();
        if (x.m_kind != y.m_kind)
            return x.m_kind < y.m_kind;
        return x_n->m_name.CmpNoCase(y_n->m_name) < 0;
    });
    return deposit_a;
}

bool DepositAccount::save() const
{
    StringBuffer json_buffer;
    PrettyWriter<StringBuffer> json_writer(json_buffer);
    json_writer.StartObject();
    json_writer.Key("KIND");
    json_writer.String(s_kind_key[m_kind]);
    json_writer.Key("AMOUNT");
    json_writer.Double(m_amount);
    json_writer.Key("RATE");
    json_writer.Double(m_rate);
    const wxString maturity_iso = m_maturity.isoDate();
    const wxScopedCharBuffer maturity_buffer = maturity_iso.utf8_str();
    if (!maturity_iso.empty()) {
        json_writer.Key("MATURITY");
        json_writer.String(maturity_buffer.data());
    }
    json_writer.Key("COMPOUNDING");
    json_writer.String(s_compounding_key[m_compounding]);
    const wxString start_iso = m_start.isoDate();
    const wxScopedCharBuffer start_buffer = start_iso.utf8_str();
    if (!start_iso.empty()) {
        json_writer.Key("START");
        json_writer.String(start_buffer.data());
    }
    json_writer.Key("FROM");
    json_writer.Int64(m_from_account_id.GetValue());
    json_writer.EndObject();

    const wxString value = wxString::FromUTF8(json_buffer.GetString());
    InfoModel::instance().saveRaw(key_of(m_account_id), value);
    return InfoModel::instance().getRaw(key_of(m_account_id), "") == value;
}

const AccountData* DepositAccount::account_n() const
{
    return AccountModel::instance().get_idN_data_n(m_account_id);
}

mmDate DepositAccount::start() const
{
    if (!m_start.isoDate().empty())
        return m_start;
    const AccountData* acc_n = account_n();
    return acc_n ? acc_n->m_open_date : mmDate::today();
}

// The maturity date is entered; it is not worked out from a rule. An FD or RD
// always has one. A PPF has one only if the owner entered it.
mmDate DepositAccount::maturity_date() const
{
    if ((has_term(m_kind) || m_kind == PPF) && !m_maturity.isoDate().empty())
        return m_maturity;
    return mmDate::invalid();
}

// As Tijori: the whole months between the start and the maturity, at least 1.
int DepositAccount::term_months() const
{
    if (m_maturity.isoDate().empty())
        return 1;
    return std::max(months_between(start(), m_maturity), 1);
}

wxString DepositAccount::open_account_name(KIND kind)
{
    for (const DepositAccount& deposit : find_all()) {
        if (deposit.m_kind == kind && deposit.account_n()->is_open())
            return deposit.account_n()->m_name;
    }
    return wxString("");
}

// -- Tenure

mmDate DepositAccount::Tenure::end_from(const mmDate& start) const
{
    mmDate date = start;
    // the months and the years first, then the days
    return date.plusDateSpan(wxDateSpan(years, months, 0, days));
}

bool DepositAccount::Tenure::between(const mmDate& start, const mmDate& end, Tenure& tenure)
{
    if (end <= start)
        return false;
    mmDate from = start;
    const int months = months_between(start, end);
    // From the 31st, a month can end on the 28th, which counts as one short.
    mmDate next = from.plusDateSpan(wxDateSpan::Months(months + 1));
    const int whole = (next == end) ? months + 1 : months;
    mmDate whole_end = from.plusDateSpan(wxDateSpan::Months(whole));
    tenure.years  = whole / 12;
    tenure.months = whole % 12;
    tenure.days   = std::max(days_between(whole_end, end), 0);
    return true;
}

mmDate DepositAccount::due_date(int instalment) const
{
    // Always count from the first date, so that a deposit that starts on the
    // 31st returns to the 31st after a shorter month.
    mmDate date = start();
    return date.plusDateSpan(wxDateSpan::Months(instalment));
}

wxString DepositAccount::payee_name() const
{
    const AccountData* acc_n = account_n();
    if (!acc_n)
        return wxString("");
    return acc_n->m_held_at.empty() ? acc_n->m_name : acc_n->m_held_at;
}

// -- the terms, worked out the way Tijori does

// FD: principal x (1 + r/n)^(n x years), or simple interest.
// RD: instalments with quarterly compounding. Only the months that have passed
// since the start are counted, up to the maturity.
// The result is rounded to 2 decimals.
double DepositAccount::estimate_on(const mmDate& date) const
{
    if (!has_term(m_kind) || m_maturity.isoDate().empty())
        return 0.0;
    const mmDate start_date = start();
    const mmDate maturity = maturity_date();
    const mmDate at = (date < maturity) ? date : maturity;
    const double rate = m_rate / 100.0;

    if (m_kind == FD) {
        const double years = std::max(days_between(start_date, at), 0) / s_days_per_year;
        const double principal = std::round(m_amount * 100.0);
        double grown = 0.0;
        if (m_compounding == SIMPLE) {
            grown = principal * (1.0 + rate * years);
        }
        else {
            static const int s_periods[] = { 1, 12, 4, 2, 1 };
            const int n = s_periods[m_compounding];
            grown = principal * std::pow(1.0 + rate / n, n * years);
        }
        return std::round(grown) / 100.0;
    }

    if (date < start_date)
        return 0.0;
    const double elapsed = days_between(start_date, at) / (s_days_per_year / 12.0);
    const int paid = std::min(term_months(), static_cast<int>(std::floor(elapsed)) + 1);
    const double quarterly = rate / 4.0;
    const double monthly_growth = std::pow(1.0 + quarterly, 1.0 / 3.0);
    const double instalment = std::round(m_amount * 100.0);
    double total = 0.0;
    for (int k = 1; k <= paid; ++k)
        total += instalment * std::pow(monthly_growth, elapsed - (k - 1));
    return std::round(total) / 100.0;
}

// -- the state, worked out from the entries

DepositAccount::State DepositAccount::state() const
{
    State s;
    const AccountData* acc_n = account_n();
    if (!acc_n)
        return s;

    const mmDate today = mmDate::today();
    const mmDate start_date = start();
    const double opening = acc_n->m_open_balance;
    const mmDate opening_date = acc_n->m_open_date;

    // the current year of EPF and PPF
    const int year = scheme_year(today);
    const mmDate year_first = make_date(year, 4, 1);
    const mmDate year_last = make_date(year + 1, 3, 31);

    s.put_in  = opening;
    s.balance = opening;
    std::vector<std::pair<mmDate, double>> flow_a;
    int transfers_in = 0;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(m_account_id)) {
        const double flow = trx_d.account_flow(m_account_id);
        if (flow == 0)
            continue;
        s.balance += flow;
        flow_a.push_back({ trx_d.m_date(), flow });

        const bool is_transfer = trx_d.is_transfer();
        const wxString cat = is_transfer ? wxString("") : category_name(trx_d);
        if (flow > 0) {
            // A deposit into an FD or RD is interest. In the others it is money put in,
            // unless its category says that it is growth.
            const bool is_growth = !is_transfer && (has_term(m_kind) ||
                cat.Contains("interest") || cat.Contains("employer") || cat.Contains("value gain")
            );
            if (is_growth) {
                s.growth += flow;
                continue;
            }
            s.put_in += flow;
            if (is_transfer) {
                ++transfers_in;
                if (trx_d.m_date() > start_date)
                    s.late_money = true;
            }
            if (trx_d.m_date() >= year_first && trx_d.m_date() <= year_last)
                s.year_put_in += flow;
        }
        else if (!is_transfer && cat.Contains("value loss"))
            s.growth += flow;
        else if (!is_transfer && cat.Contains("deposit loss"))
            s.loss -= flow;
        else
            s.taken_out -= flow;
    }
    // An FD is paid once. Money put in by more than one transfer is noticed too.
    s.late_money = (m_kind == FD) && (s.late_money || transfers_in > 1);

    // the instalments of an RD
    if (m_kind == RD && m_amount > s_cent) {
        s.paid = static_cast<int>(std::floor((s.put_in + s_cent) / m_amount));
        s.paid = std::max(0, std::min(s.paid, term_months()));
        s.complete = (s.paid >= term_months());
        if (!s.complete)
            s.next_due = due_date(s.paid);
    }

    // the maturity, and what the terms say
    const mmDate maturity = maturity_date();
    if (!maturity.isoDate().empty()) {
        s.has_maturity = true;
        s.maturity = maturity;
        s.months_left = months_between(today, maturity);
        if (has_term(m_kind)) {
            s.maturity_amount = estimate_on(maturity);
            s.has_estimate = acc_n->is_open();
            if (s.has_estimate)
                s.estimate = estimate_on(today);
        }
    }

    if (!acc_n->is_open())
        s.status = CLOSED;
    else if (s.has_maturity && maturity <= today)
        s.status = MATURED;
    else
        s.status = RUNNING;

    // EPF and PPF: the interest of the months of this year that are over, as
    // SchemeMath of Tijori does. EPF: the balance at the end of the month before.
    // PPF: the lowest balance from the 5th to the end of the month. Interest of a
    // year is added up and is credited once. It is whole rupees.
    if ((m_kind == EPF || m_kind == PPF) && m_rate > 0) {
        auto opening_by = [&](const mmDate& day) {
            return (opening_date <= day) ? opening : 0.0;
        };
        auto flows_until = [&](const mmDate& day, bool is_inclusive) {
            double sum = 0.0;
            for (const auto& flow : flow_a) {
                if (is_inclusive ? flow.first <= day : flow.first < day)
                    sum += flow.second;
            }
            return sum;
        };
        double total = 0.0;
        int months = 0;
        for (int i = 0; i < 12; ++i) {
            const int month = 4 + i;
            const int y = (month > 12) ? year + 1 : year;
            const int m = (month - 1) % 12 + 1;
            const mmDate first = make_date(y, m, 1);
            const mmDate last = make_date(y, m, days_in_month(y, m));
            if (last >= today)
                break;
            if (opening_date > last)
                continue;
            double base = 0.0;
            if (m_kind == EPF) {
                base = opening_by(first) + flows_until(first, false);
            }
            else {
                const mmDate fifth = make_date(y, m, 5);
                std::vector<mmDate> day_a = { fifth };
                for (const auto& flow : flow_a) {
                    if (flow.first > fifth && flow.first <= last)
                        day_a.push_back(flow.first);
                }
                bool is_first = true;
                for (const mmDate& day : day_a) {
                    const double b = opening_by(day) + flows_until(day, true);
                    if (is_first || b < base)
                        base = b;
                    is_first = false;
                }
            }
            total += std::max(base, 0.0) * (m_rate / 100.0) / 12.0;
            ++months;
        }
        if (months > 0) {
            s.has_year_interest = true;
            s.year_interest = std::round(total);
            s.year_months = months;
        }
    }
    return s;
}

int64 DepositAccount::last_account() const
{
    int64 account_id = -1;
    wxString last_date;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(m_account_id)) {
        if (!trx_d.is_transfer() || trx_d.m_to_account_id_n != m_account_id ||
            trx_d.account_flow(m_account_id) <= 0
        )
            continue;
        const wxString date = trx_d.m_isoDate();
        if (date >= last_date) {
            last_date = date;
            account_id = trx_d.m_account_id;
        }
    }
    return account_id;
}

// -- the entry in Scheduled Transactions

int64 DepositAccount::schedule_id() const
{
    if (m_kind != RD)
        return -1;
    for (const SchedData& sched_d : SchedModel::instance().find_data_a(
        SchedCol::WHERE_TOACCOUNTID(OP_EQ, m_account_id)
    )) {
        if (sched_d.is_transfer())
            return sched_d.m_id;
    }
    return -1;
}

bool DepositAccount::create_schedule(int64 from_account_id) const
{
    if (m_kind != RD || from_account_id <= 0)
        return true;
    const State s = state();
    const AccountData* acc_n = account_n();
    if (s.complete || !acc_n)
        return true;

    SchedData sched_d = SchedData();
    sched_d.m_type            = TrxType(TrxType::e_transfer);
    sched_d.m_account_id      = from_account_id;
    sched_d.m_to_account_id_n = m_account_id;
    sched_d.m_amount          = m_amount;
    sched_d.m_to_amount       = m_amount;
    sched_d.m_notes           = acc_n->m_name;
    sched_d.m_datetime        = mmDateTime(s.next_due);
    sched_d.m_due_date        = s.next_due;
    // it asks for each instalment
    sched_d.m_repeat = Repeat(
        RepeatMode(RepeatMode::e_suggested),
        RepeatFreq(RepeatFreq::e_1_month),
        term_months() - s.paid
    );
    return SchedModel::instance().save_data_n(sched_d) != nullptr;
}

bool DepositAccount::update_schedule() const
{
    const int64 sched_id = schedule_id();
    if (sched_id <= 0)
        return true;
    const State s = state();
    const AccountData* acc_n = account_n();

    if (s.complete || !acc_n || !acc_n->is_open())
        return SchedModel::instance().purge_id(sched_id);

    // keep the account and the mode (manual or automatic), which the user may
    // have changed
    SchedData sched_d = *(SchedModel::instance().get_idN_data_n(sched_id));
    sched_d.m_amount    = m_amount;
    sched_d.m_to_amount = m_amount;
    sched_d.m_datetime  = mmDateTime(s.next_due);
    sched_d.m_due_date  = s.next_due;
    sched_d.m_repeat = Repeat(
        sched_d.m_repeat.m_mode,
        RepeatFreq(RepeatFreq::e_1_month),
        term_months() - s.paid
    );
    return SchedModel::instance().save_data_n(sched_d) != nullptr;
}
