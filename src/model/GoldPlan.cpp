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

#include "GoldPlan.h"

#include <algorithm>
#include <cmath>

#include "CategoryModel.h"
#include "Gold.h"
#include "InfoModel.h"
#include "PayeeModel.h"
#include "SchedModel.h"
#include "TrxModel.h"

static const wxString s_key_prefix = "GOLD_PLAN_";
static const wxString s_bonus_name = "Jeweller's Bonus";
static const wxString s_gain_name  = "Plan Gain";
static const wxString s_loss_name  = "Plan Loss";

static wxString key_of(int64 account_id)
{
    return s_key_prefix + account_id.ToString();
}

static bool plan_from_json(const wxString& value, GoldPlan& plan)
{
    Document j_doc;
    j_doc.Parse(value.utf8_str());
    if (j_doc.HasParseError() || !j_doc.IsObject())
        return false;
    if (!j_doc.HasMember("MONTHLY") || !j_doc["MONTHLY"].IsNumber() ||
        !j_doc.HasMember("MONTHS")  || !j_doc["MONTHS"].IsInt()
    )
        return false;

    plan.m_monthly = j_doc["MONTHLY"].GetDouble();
    plan.m_months  = j_doc["MONTHS"].GetInt();
    if (j_doc.HasMember("BONUS") && j_doc["BONUS"].IsNumber())
        plan.m_bonus = j_doc["BONUS"].GetDouble();
    if (j_doc.HasMember("FROM") && j_doc["FROM"].IsInt64())
        plan.m_from_account_id = int64(static_cast<wxLongLong_t>(j_doc["FROM"].GetInt64()));
    return plan.m_monthly > 0 && plan.m_months > 0;
}

// Return the id of a category under "Gold Savings"; create it if needed.
static int64 category_id(const wxString& name)
{
    const wxString parent_name = "Gold Savings";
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

// Return the id of a category under "Gold Savings", or -1. It is not created
// only to look at a plan.
static int64 find_category(const wxString& name)
{
    const CategoryData* parent_n = CategoryModel::instance().get_key_data_n("Gold Savings", -1);
    if (!parent_n)
        return -1;
    const CategoryData* cat_n = CategoryModel::instance().get_key_data_n(name, parent_n->m_id);
    return cat_n ? cat_n->m_id : int64(-1);
}

// The categories that tell what an entry is; -1 if there is none yet. They are
// the same for all plans, and are looked up again after a change of categories.
struct PlanCategories
{
    int64 bonus = -1;
    int64 gain  = -1;
    int64 loss  = -1;
};

static const PlanCategories& plan_categories()
{
    static PlanCategories cat;
    static std::size_t change_c = static_cast<std::size_t>(-1);
    CategoryModel& model = CategoryModel::instance();
    if (change_c != model.change_count()) {
        cat.bonus = find_category(s_bonus_name);
        cat.gain  = find_category(s_gain_name);
        cat.loss  = find_category(s_loss_name);
        change_c = model.change_count();
    }
    return cat;
}

static bool has_category(const TrxData& trx_d, int64 category_id)
{
    return category_id > 0 && !trx_d.is_transfer() && trx_d.m_category_id_n == category_id;
}

int64 GoldPlan::instalment_category() { return category_id("Instalment"); }
int64 GoldPlan::bonus_category()      { return category_id(s_bonus_name); }
int64 GoldPlan::gain_category()       { return category_id(s_gain_name); }
int64 GoldPlan::loss_category()       { return category_id(s_loss_name); }
int64 GoldPlan::purchase_category()   { return category_id("Jewellery Purchase"); }
int64 GoldPlan::digital_category()    { return category_id("Digital Gold"); }
int64 GoldPlan::gift_category()       { return category_id("Gifts Given"); }

int64 GoldPlan::payee(const wxString& name)
{
    if (const PayeeData* payee_n = PayeeModel::instance().get_name_data_n(name))
        return payee_n->m_id;

    PayeeData payee_d = PayeeData();
    payee_d.m_name = name;
    return PayeeModel::instance().add_data_n(payee_d) ? payee_d.m_id : int64(-1);
}

bool GoldPlan::find(int64 account_id, GoldPlan& plan)
{
    if (account_id <= 0)
        return false;
    const wxString value = GoldInfo::get(key_of(account_id));
    GoldPlan found;
    found.m_account_id = account_id;
    if (value.empty() || !found.account_n() || !plan_from_json(value, found))
        return false;
    plan = found;
    return true;
}

bool GoldPlan::is_plan(int64 account_id)
{
    GoldPlan plan;
    return find(account_id, plan);
}

bool GoldPlan::is_used_plan(int64 account_id)
{
    GoldPlan plan;
    return find(account_id, plan) && plan.state().is_used();
}

// Plans whose account was deleted are left out.
std::vector<GoldPlan> GoldPlan::find_all()
{
    std::vector<GoldPlan> plan_a;
    for (const auto& [account_id, value] : GoldInfo::find(s_key_prefix)) {
        GoldPlan plan;
        plan.m_account_id = account_id;
        if (plan.account_n() && plan_from_json(value, plan))
            plan_a.push_back(plan);
    }

    // open plans first, then by name
    std::sort(plan_a.begin(), plan_a.end(), [](const GoldPlan& x, const GoldPlan& y) {
        const AccountData* x_n = x.account_n();
        const AccountData* y_n = y.account_n();
        if (x_n->is_open() != y_n->is_open())
            return x_n->is_open();
        return x_n->m_name.CmpNoCase(y_n->m_name) < 0;
    });
    return plan_a;
}

bool GoldPlan::save() const
{
    StringBuffer json_buffer;
    PrettyWriter<StringBuffer> json_writer(json_buffer);
    json_writer.StartObject();
    json_writer.Key("MONTHLY");
    json_writer.Double(m_monthly);
    json_writer.Key("MONTHS");
    json_writer.Int(m_months);
    json_writer.Key("BONUS");
    json_writer.Double(m_bonus);
    json_writer.Key("FROM");
    json_writer.Int64(m_from_account_id.GetValue());
    json_writer.EndObject();

    const wxString value = wxString::FromUTF8(json_buffer.GetString());
    InfoModel::instance().saveRaw(key_of(m_account_id), value);
    return InfoModel::instance().getRaw(key_of(m_account_id), "") == value;
}

const AccountData* GoldPlan::account_n() const
{
    return AccountModel::instance().get_idN_data_n(m_account_id);
}

mmDate GoldPlan::due_date(int instalment) const
{
    // Always count from the first date, so that a plan that starts on the 31st
    // returns to the 31st after a shorter month.
    mmDate date = account_n()->m_open_date;
    return date.plusDateSpan(wxDateSpan::Months(instalment));
}

GoldPlan::State GoldPlan::state() const
{
    State s;
    const AccountData* acc_n = account_n();
    if (!acc_n)
        return s;

    const PlanCategories& cat = plan_categories();
    s.paid_in = acc_n->m_open_balance;
    s.balance = acc_n->m_open_balance;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(m_account_id)) {
        const double flow = trx_d.account_flow(m_account_id);
        s.balance += flow;
        if (flow == 0)
            continue;
        if (has_category(trx_d, cat.gain) || has_category(trx_d, cat.loss)) {
            s.gain += flow;
            s.has_gain = true;
        }
        else if (flow < 0)
            s.used -= flow;
        else if (has_category(trx_d, cat.bonus))
            s.bonus_in += flow;
        else
            s.paid_in += flow;
    }

    s.paid = static_cast<int>(std::floor((s.paid_in + 0.005) / m_monthly));
    s.paid = std::max(0, std::min(s.paid, m_months));
    s.complete = (s.paid >= m_months);
    if (!s.complete)
        s.next_due = due_date(s.paid);

    // a gain or a loss is not in the used money
    if (s.used >= 0.005)
        s.status = (s.balance < 1.0 - 0.005) ? REDEEMED : PARTLY_USED;
    else
        s.status = s.complete ? COMPLETED : RUNNING;
    return s;
}

const wxString GoldPlan::State::status_name() const
{
    switch (status) {
    case COMPLETED:   return _t("Instalments Completed");
    case PARTLY_USED: return _t("Partly Used");
    case REDEEMED:    return _t("Redeemed");
    default:          return _t("Paying Instalments");
    }
}

double GoldPlan::State::shown_balance() const
{
    return (status == REDEEMED && std::abs(balance) < 1.0) ? 0.0 : balance;
}

double GoldPlan::State::put_in() const
{
    if (used < 0.005)
        return paid_in;
    // the same share as the money that is left
    const double total = balance + used;
    return (total > 0) ? paid_in * std::clamp(balance / total, 0.0, 1.0) : 0.0;
}

TrxModel::DataA GoldPlan::gain_entries() const
{
    const PlanCategories& cat = plan_categories();
    TrxModel::DataA trx_a;
    for (const TrxData& trx_d : AccountModel::instance().find_id_trx_aBySN(m_account_id)) {
        if (trx_d.account_flow(m_account_id) != 0 &&
            (has_category(trx_d, cat.gain) || has_category(trx_d, cat.loss))
        )
            trx_a.push_back(trx_d);
    }
    return trx_a;
}

int64 GoldPlan::last_account() const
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

wxString GoldPlan::profit_text(double profit, double paid_in) const
{
    const bool is_zero = std::abs(profit) < 0.005;
    wxString text = is_zero ? "" : (profit < 0) ? "-" : "+";
    text += AccountModel::instance().value_number_currency(
        *account_n(), is_zero ? 0.0 : std::abs(profit)
    );
    if (paid_in > 0)
        text += wxString::Format(" (%s%.1f%%)",
            is_zero ? "" : (profit < 0) ? "-" : "+", std::abs(profit) / paid_in * 100.0
        );
    return text;
}

int64 GoldPlan::schedule_id() const
{
    for (const SchedData& sched_d : SchedModel::instance().find_data_a(
        SchedCol::WHERE_TOACCOUNTID(OP_EQ, m_account_id)
    )) {
        if (sched_d.is_transfer())
            return sched_d.m_id;
    }
    return -1;
}

bool GoldPlan::update_schedule() const
{
    const int64 sched_id = schedule_id();
    if (sched_id <= 0)
        return true;
    const State s = state();
    const AccountData* acc_n = account_n();

    // also if the account was closed because nothing is left in the plan
    if (s.is_used() && !s.complete)
        return true;
    if (s.complete || !acc_n || !acc_n->is_open())
        return SchedModel::instance().purge_id(sched_id);

    // keep the account and the mode (manual or automatic), which the user may
    // have changed
    SchedData sched_d = *(SchedModel::instance().get_idN_data_n(sched_id));
    sched_d.m_amount    = m_monthly;
    sched_d.m_to_amount = m_monthly;
    sched_d.m_datetime  = mmDateTime(s.next_due);
    sched_d.m_due_date  = s.next_due;
    sched_d.m_repeat = Repeat(
        sched_d.m_repeat.m_mode,
        RepeatFreq(RepeatFreq::e_1_month),
        m_months - s.paid
    );
    return SchedModel::instance().save_data_n(sched_d) != nullptr;
}
