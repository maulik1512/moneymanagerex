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

#include "Gold.h"

#include <algorithm>
#include <cmath>

#include "CurrencyHistoryModel.h"
#include "CurrencyModel.h"
#include "InfoModel.h"
#include "PrefModel.h"
#include "StockHistoryModel.h"
#include "TrxLinkModel.h"
#include "TrxModel.h"
#include "TrxShareModel.h"

static const wxString s_digital_prefix = "DIGITAL_GOLD_";
static const wxString s_piece_prefix   = "GOLD_PIECE_";
// of an earlier version, for all stones; the others are used when they exist
static const wxString s_resale_key     = "GOLD_STONE_RESALE";
static const wxString s_diamond_key    = "GOLD_DIAMOND_RECOVERY";
static const wxString s_stone_key      = "GOLD_OTHER_STONE_RECOVERY";
static const wxString s_types_key      = "GOLD_TYPES";
static const wxString s_shops_key      = "GOLD_SHOPS";
static const wxString s_persons_key    = "GOLD_PERSONS";
static const double   s_cent           = 0.005;
static const double   s_gram           = 0.00005;
static const std::size_t s_never       = static_cast<std::size_t>(-1);

// -- GoldInfo

// All keys for gold. It is read again after any change of the table, and when
// another database is opened.
static const std::map<wxString, wxString>& gold_info()
{
    static std::map<wxString, wxString> info_m;
    static std::size_t change_c = s_never;
    InfoModel& model = InfoModel::instance();
    if (change_c != model.change_count()) {
        info_m.clear();
        for (const InfoData& info_d : model.find_data_a(
            TableClause::BEGIN_OR(),
                InfoCol::WHERE_INFONAME(OP_LK, wxString("GOLD_%")),
                InfoCol::WHERE_INFONAME(OP_LK, s_digital_prefix + "%"),
            TableClause::END()
        ))
            info_m.emplace(info_d.m_name, info_d.m_value);
        change_c = model.change_count();
    }
    return info_m;
}

wxString GoldInfo::get(const wxString& key)
{
    const auto& info_m = gold_info();
    const auto it = info_m.find(key);
    return (it != info_m.end()) ? it->second : wxString("");
}

std::map<int64, wxString> GoldInfo::find(const wxString& prefix)
{
    std::map<int64, wxString> value_m;
    const auto& info_m = gold_info();
    for (auto it = info_m.lower_bound(prefix); it != info_m.end(); ++it) {
        wxString id_str;
        if (!it->first.StartsWith(prefix, &id_str))
            break;
        wxLongLong_t id = 0;
        if (id_str.ToLongLong(&id))
            value_m[int64(id)] = it->second;
    }
    return value_m;
}

static bool remove_info(const wxString& key)
{
    bool ok = true;
    for (int64 info_id : InfoModel::instance().find_id_a(
        InfoCol::WHERE_INFONAME(OP_EQ, key)
    )) {
        ok = InfoModel::instance().purge_id(info_id) && ok;
    }
    return ok;
}

// -- Metal

static const wxString s_silver_symbol   = "SILVER 999";
static const wxString s_platinum_symbol = "PLATINUM 999";

const wxString Metal::name(ID id)
{
    return (id == SILVER) ? _t("Silver") : (id == PLATINUM) ? _t("Platinum") : _t("Gold");
}

const wxString Metal::symbol(ID id)
{
    return (id == SILVER) ? s_silver_symbol :
        (id == PLATINUM) ? s_platinum_symbol : GoldRate::SYMBOL;
}

const std::vector<double>& Metal::purities(ID id)
{
    static const std::vector<double> gold_a     = { 24, 22, 18, 14, 9, 0 };
    static const std::vector<double> silver_a   = { 999, 990, 958, 925, 900, 835, 800 };
    static const std::vector<double> platinum_a = { 999, 950, 900, 850 };
    return (id == SILVER) ? silver_a : (id == PLATINUM) ? platinum_a : gold_a;
}

double Metal::usual_purity(ID id)
{
    return (id == SILVER) ? 925.0 : (id == PLATINUM) ? 950.0 : 22.0;
}

const wxString Metal::purity_name(ID id, double purity)
{
    if (purity <= 0)
        return "";
    return (id == GOLD)
        ? wxString::Format("%gK", purity)
        : wxString::Format("%s %g", name(id), purity);
}

// -- GoldRate

const wxString GoldRate::SYMBOL = "GOLD 24K";

struct RateCache
{
    std::map<wxString, double> rate_m[Metal::COUNT];
};

// The rates by their dates. They are read again after any change of the price
// history, and when another database is opened.
static const std::map<wxString, double>& metal_rates(Metal::ID metal)
{
    static RateCache cache;
    static std::size_t change_c = s_never;
    StockHistoryModel& model = StockHistoryModel::instance();
    if (change_c != model.change_count()) {
        for (auto& rate_m : cache.rate_m)
            rate_m.clear();
        for (const StockHistoryData& sh_d : model.find_data_a(
            TableClause::BEGIN_OR(),
                StockHistoryCol::WHERE_SYMBOL(OP_EQ, GoldRate::SYMBOL),
                StockHistoryCol::WHERE_SYMBOL(OP_EQ, s_silver_symbol),
                StockHistoryCol::WHERE_SYMBOL(OP_EQ, s_platinum_symbol),
            TableClause::END()
        )) {
            const Metal::ID id =
                (sh_d.m_symbol == s_silver_symbol) ? Metal::SILVER :
                (sh_d.m_symbol == s_platinum_symbol) ? Metal::PLATINUM : Metal::GOLD;
            cache.rate_m[id][sh_d.m_date.isoDate()] = sh_d.m_price;
        }
        change_c = model.change_count();
    }
    return cache.rate_m[metal];
}

bool GoldRate::is_symbol(const wxString& symbol)
{
    return symbol == SYMBOL || symbol == s_silver_symbol || symbol == s_platinum_symbol;
}

double GoldRate::on(const mmDate& date, Metal::ID metal)
{
    const auto& rate_m = metal_rates(metal);
    // the first rate after the date; the one before it is wanted
    auto it = rate_m.upper_bound(date.isoDate());
    return (it != rate_m.begin()) ? (--it)->second : 0.0;
}

wxString GoldRate::today_date(Metal::ID metal)
{
    const auto& rate_m = metal_rates(metal);
    auto it = rate_m.upper_bound(mmDate::today().isoDate());
    return (it != rate_m.begin()) ? (--it)->first : wxString("");
}

static bool update_all_digital()
{
    bool ok = true;
    for (const StockData& stock_d : StockModel::instance().find_data_a(
        StockCol::WHERE_SYMBOL(OP_EQ, GoldRate::SYMBOL)
    )) {
        ok = DigitalGold::update(stock_d.m_id) && ok;
    }
    return ok;
}

bool GoldRate::save(const mmDate& date, double rate, Metal::ID metal)
{
    const int64 id = StockHistoryModel::instance().save_record(
        Metal::symbol(metal), date, rate, UpdateType(UpdateType::e_manual)
    );
    return id > 0 && (metal != Metal::GOLD || update_all_digital());
}

bool GoldRate::remove(int64 history_id)
{
    return StockHistoryModel::instance().purge_id(history_id) && update_all_digital();
}

// -- DigitalGold

bool DigitalGold::is_gold(int64 account_id)
{
    return account_id > 0 &&
        !GoldInfo::get(s_digital_prefix + account_id.ToString()).empty();
}

bool DigitalGold::mark(int64 account_id)
{
    InfoModel::instance().saveRaw(s_digital_prefix + account_id.ToString(), "Y");
    return is_gold(account_id);
}

// Accounts that were deleted are left out.
std::vector<DigitalGold> DigitalGold::find_all()
{
    std::vector<DigitalGold> gold_a;
    for (const AccountData& account_d : AccountModel::instance().find_data_a(
        AccountCol::WHERE_ACCOUNTTYPE(OP_EQ,
            mmNavigatorList::instance().getInvestmentAccountStr()
        ),
        TableClause::ORDERBY(AccountCol::NAME_ACCOUNTNAME)
    )) {
        if (!is_gold(account_d.m_id))
            continue;
        DigitalGold gold;
        gold.m_account_id = account_d.m_id;
        gold_a.push_back(gold);
    }
    return gold_a;
}

const AccountData* DigitalGold::account_n() const
{
    return AccountModel::instance().get_idN_data_n(m_account_id);
}

const StockData* DigitalGold::stock_n() const
{
    for (int64 stock_id : StockModel::instance().find_id_a(
        StockCol::WHERE_HELDAT(OP_EQ, m_account_id),
        StockCol::WHERE_SYMBOL(OP_EQ, GoldRate::SYMBOL)
    )) {
        return StockModel::instance().get_idN_data_n(stock_id);
    }
    return nullptr;
}

std::vector<DigitalGold::Entry> DigitalGold::entries() const
{
    std::vector<Entry> entry_a;
    const StockData* gold_n = stock_n();
    if (!gold_n)
        return entry_a;

    for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
        StockModel::s_ref_type, gold_n->m_id
    )) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(tl_d.m_trx_id);
        const TrxShareData* ts_n = TrxShareModel::instance().get_trxId_data_n(tl_d.m_trx_id);
        if (!trx_n || !ts_n || !trx_n->is_valid())
            continue;
        Entry entry;
        entry.trx_d = *trx_n;
        entry.grams = ts_n->m_number;
        entry.price = ts_n->m_price;
        // money that stays inside the account: nothing was bought or sold
        const bool is_inside = (trx_n->m_account_id == m_account_id);
        if (entry.grams > 0)
            entry.kind = is_inside ? KIND_HELD : KIND_BUY;
        else
            entry.kind = is_inside ? KIND_MINT : KIND_SELL;
        entry_a.push_back(entry);
    }
    std::sort(entry_a.begin(), entry_a.end(), [](const Entry& x, const Entry& y) {
        const wxString x_date = x.trx_d.m_isoDate();
        const wxString y_date = y.trx_d.m_isoDate();
        if (x_date != y_date)
            return x_date < y_date;
        // on the same day, gold comes in before it goes out
        if ((x.grams > 0) != (y.grams > 0))
            return x.grams > 0;
        return x.trx_d.m_id < y.trx_d.m_id;
    });
    return entry_a;
}

DigitalGold::Held DigitalGold::held() const
{
    Held h;
    if (const StockData* gold_n = stock_n()) {
        h.grams = gold_n->m_num_shares;
        h.cost  = gold_n->m_purchase_value;
        h.value = gold_n->current_value();
    }
    return h;
}

double DigitalGold::available(const mmDate& date) const
{
    double held = 0.0;
    double least = 0.0;
    bool is_later = false;
    for (const Entry& entry : entries()) {
        if (!is_later && entry.trx_d.m_date() > date) {
            is_later = true;
            least = held;
        }
        held += entry.grams;
        if (is_later)
            least = std::min(least, held);
    }
    if (!is_later)
        least = held;
    return std::max(least, 0.0);
}

bool DigitalGold::add_entry(TrxData& trx_d, double grams) const
{
    const StockData* gold_n = stock_n();
    if (!gold_n || std::abs(grams) < s_gram)
        return false;
    const int64 stock_id = gold_n->m_id;

    // It is the user's money in another form, not an income or expense.
    trx_d.m_to_account_id_n = trx_d.m_account_id;
    if (!TrxModel::instance().save_trx_n(trx_d))
        return false;
    TrxLinkModel::instance().save_stock_record(
        trx_d.m_id, stock_id, TrxLinkModel::AS_TRANSFER
    );
    TrxShareModel::instance().update_trxID(
        trx_d.m_id, grams, trx_d.m_amount / std::abs(grams), 0.0, "", {}
    );
    return TrxLinkModel::instance().get_trx_data_n(trx_d.m_id) &&
        TrxShareModel::instance().get_trxId_data_n(trx_d.m_id) &&
        update(stock_id);
}

bool DigitalGold::update_entry(TrxData& trx_d, double grams) const
{
    const StockData* gold_n = stock_n();
    const TrxData* old_n = TrxModel::instance().get_idN_data_n(trx_d.m_id);
    const TrxShareData* share_n = TrxShareModel::instance().get_trxId_data_n(trx_d.m_id);
    if (!gold_n || !old_n || !share_n || std::abs(grams) < s_gram)
        return false;
    const int64 stock_id = gold_n->m_id;
    const bool is_changed = old_n->m_amount != trx_d.m_amount || share_n->m_number != grams;

    trx_d.m_to_account_id_n = trx_d.m_account_id;
    if (!TrxModel::instance().save_trx_n(trx_d))
        return false;
    if (is_changed) {
        TrxShareModel::instance().update_trxID(
            trx_d.m_id, grams, trx_d.m_amount / std::abs(grams), 0.0, "", {}
        );
        share_n = TrxShareModel::instance().get_trxId_data_n(trx_d.m_id);
        if (!share_n || share_n->m_number != grams)
            return false;
    }
    return update(stock_id);
}

// Go through the entries as StockModel::update_data_position() does. Return the
// cost of the grams of each entry that was made into jewellery.
static std::map<int64, double> mint_costs(
    std::vector<DigitalGold::Entry> entry_a, bool& is_short
) {
    const bool use_time = PrefModel::instance().getUseTransDateTime();
    std::sort(entry_a.begin(), entry_a.end(), [use_time](
        const DigitalGold::Entry& x, const DigitalGold::Entry& y
    ) {
        return use_time
            ? TrxData::SorterByDateTimeId()(x.trx_d, y.trx_d)
            : TrxData::SorterByDateId()(x.trx_d, y.trx_d);
    });
    std::map<int64, double> cost_m;
    double held = 0.0, cost = 0.0, average = 0.0;
    is_short = false;
    for (const DigitalGold::Entry& entry : entry_a) {
        held += entry.grams;
        is_short = is_short || held < -s_gram;
        held = std::max(held, 0.0);
        cost += entry.grams * (entry.grams > 0 ? entry.price : average);
        cost = std::max(cost, 0.0);
        if (entry.kind == DigitalGold::KIND_MINT)
            cost_m[entry.trx_d.m_id] = -entry.grams * average;
        // all is sold or used: no cost is left
        if (held < s_gram) {
            held = 0.0;
            cost = 0.0;
        }
        if (held > 0)
            average = cost / held;
    }
    return cost_m;
}

DigitalGold::CHANGE DigitalGold::check_change(const TrxData& trx_d, double grams) const
{
    std::vector<Entry> entry_a = entries();
    bool was_short = false, is_short = false;
    const std::map<int64, double> old_m = mint_costs(entry_a, was_short);
    for (Entry& entry : entry_a) {
        if (entry.trx_d.m_id != trx_d.m_id)
            continue;
        entry.trx_d = trx_d;
        entry.grams = grams;
        entry.price = trx_d.m_amount / std::abs(grams);
    }
    const std::map<int64, double> new_m = mint_costs(entry_a, is_short);
    if (is_short && !was_short)
        return CHANGE_SHORT;
    for (const auto& mint : old_m) {
        const auto it = new_m.find(mint.first);
        if (it == new_m.end() || std::abs(it->second - mint.second) >= s_cent)
            return CHANGE_MINT_COST;
    }
    return CHANGE_OK;
}

bool DigitalGold::update(int64 stock_id)
{
    StockData* stock_n = StockModel::instance().unsafe_get_idN_data_n(stock_id);
    if (!stock_n)
        return false;
    const bool has_entries = TrxLinkModel::instance().find_stock_id_c(stock_id) > 0;
    if (has_entries)
        StockModel::instance().update_data_position(stock_n);
    else {
        stock_n->m_num_shares     = 0.0;
        stock_n->m_purchase_price = 0.0;
        stock_n->m_purchase_value = 0.0;
    }

    // before the first rate is entered, gold is worth what was paid for it
    const double rate = GoldRate::on(mmDate::max());
    StockData stock_d = *stock_n;
    stock_d.m_current_price = (rate > 0) ? rate : stock_d.m_purchase_price;
    return StockModel::instance().save_data_n(stock_d) != nullptr;
}

// -- GoldPiece

static GoldPiece parse_piece(int64 asset_id, const wxString& value)
{
    GoldPiece piece;
    piece.m_asset_id = asset_id;
    if (value.empty())
        return piece;
    Document j_doc;
    j_doc.Parse(value.utf8_str());
    if (j_doc.HasParseError() || !j_doc.IsObject())
        return piece;

    // a piece saved by an earlier version does not have all keys
    auto read_number = [&j_doc](const char* key, double& value) {
        if (j_doc.HasMember(key) && j_doc[key].IsNumber())
            value = j_doc[key].GetDouble();
    };
    auto read_text = [&j_doc](const char* key, wxString& text) {
        if (j_doc.HasMember(key) && j_doc[key].IsString())
            text = wxString::FromUTF8(j_doc[key].GetString());
    };
    double qty = 1.0;
    read_number("QTY",          qty);
    piece.m_qty = (qty >= 1.0 && qty < 1000000.0) ? static_cast<int>(qty) : 1;
    read_number("WEIGHT",       piece.m_weight);
    read_number("GROSS",        piece.m_gross);
    read_number("KARAT",        piece.m_karat);
    // a piece without this key is gold
    wxString metal;
    read_text(  "METAL",        metal);
    if (metal == "SILVER" || metal == "PLATINUM") {
        piece.m_metal = (metal == "SILVER") ? Metal::SILVER : Metal::PLATINUM;
        piece.m_karat = 0.0;
        read_number("FINENESS", piece.m_fineness);
    }
    read_text(  "CATEGORY",     piece.m_category);
    read_text(  "OWNER",        piece.m_owner);
    read_text(  "KEPT_AT",      piece.m_kept_at);
    read_number("COST",         piece.m_typed_cost);
    read_text(  "OUT",          piece.m_out_date);
    read_text(  "SHOP",         piece.m_shop);
    read_text(  "BILL_NO",      piece.m_bill_no);
    read_text(  "BILLING_NAME", piece.m_billing_name);
    read_number("RATE",         piece.m_rate);
    read_number("DIAMOND_CT",   piece.m_diamond_ct);
    read_number("DIAMOND_COST", piece.m_diamond_cost);
    read_text(  "STONE_TYPE",   piece.m_stone_type);
    read_number("STONE_CT",     piece.m_stone_ct);
    read_number("STONE_COST",   piece.m_stone_cost);
    wxString diamond;
    read_text(  "DIAMOND_TYPE", diamond);
    piece.m_diamond_type = (diamond == "LAB") ? GoldPiece::DIAMOND_LAB :
        (diamond == "NATURAL") ? GoldPiece::DIAMOND_NATURAL : GoldPiece::DIAMOND_UNKNOWN;
    // only if it was typed
    auto has_number = [&j_doc](const char* key) {
        return j_doc.HasMember(key) && j_doc[key].IsNumber();
    };
    piece.m_has_diamond_recovery = has_number("DIAMOND_RECOVERY");
    piece.m_has_stone_recovery   = has_number("STONE_RECOVERY");
    read_number("DIAMOND_RECOVERY", piece.m_diamond_recovery);
    read_number("STONE_RECOVERY",   piece.m_stone_recovery);
    read_number("MAKING",       piece.m_making);
    read_number("EXTRA",        piece.m_extra);
    read_number("DISCOUNT",     piece.m_discount);
    read_number("GST",          piece.m_gst);
    read_number("PRICE",        piece.m_price);
    read_number("TOTAL",        piece.m_total);
    piece.m_has_bill_round = has_number("BILL_ROUND_OFF");
    read_number("BILL_ROUND_OFF", piece.m_bill_round);
    read_number("OLD_GOLD",     piece.m_old_gold);
    if (j_doc.HasMember("GIVEN") && j_doc["GIVEN"].IsBool())
        piece.m_given = j_doc["GIVEN"].GetBool();
    if (j_doc.HasMember("GIFT") && j_doc["GIFT"].IsBool()) {
        piece.m_is_gift = j_doc["GIFT"].GetBool();
        piece.m_has_origin = true;
    }
    if (j_doc.HasMember("MINT") && j_doc["MINT"].IsInt64())
        piece.m_mint_trx_id = int64(static_cast<wxLongLong_t>(j_doc["MINT"].GetInt64()));
    piece.m_is_minted = piece.m_mint_trx_id > 0;

    if (j_doc.HasMember("PAID_OUTSIDE") && j_doc["PAID_OUTSIDE"].IsBool())
        piece.m_is_paid_outside = j_doc["PAID_OUTSIDE"].GetBool();
    if (j_doc.HasMember("MELT") && j_doc["MELT"].IsBool())
        piece.m_is_melted = j_doc["MELT"].GetBool() && piece.is_out();
    if (j_doc.HasMember("RETURNED") && j_doc["RETURNED"].IsBool())
        piece.m_is_returned = j_doc["RETURNED"].GetBool() && piece.is_out();

    read_number("ROUND_OFF",      piece.m_round_off);
    read_text(  "ROUND_OFF_DATE", piece.m_round_off_date);
    read_number("MELT_VALUE",   piece.m_melt_value);
    read_text(  "MELT_SHOP",    piece.m_melt_shop);
    read_text(  "GIFT_FROM",      piece.m_gift_from);
    read_text(  "GIFT_OCCASION",  piece.m_gift_occasion);
    read_number("GIFT_GOLD",      piece.m_gift_gold);
    read_number("GIFT_VALUE",     piece.m_gift_value);
    read_text(  "GIVEN_TO",       piece.m_given_to);
    read_text(  "GIVEN_OCCASION", piece.m_given_occasion);
    if (j_doc.HasMember("TO_GIVE") && j_doc["TO_GIVE"].IsBool())
        piece.m_to_give = j_doc["TO_GIVE"].GetBool();
    if (j_doc.HasMember("GIVE_TRX") && j_doc["GIVE_TRX"].IsArray()) {
        const auto& j_array = j_doc["GIVE_TRX"];
        for (auto it = j_array.Begin(); it != j_array.End(); ++it) {
            if (it->IsInt64())
                piece.m_give_trx_a.push_back(int64(static_cast<wxLongLong_t>(it->GetInt64())));
        }
    }
    if (j_doc.HasMember("MELTED") && j_doc["MELTED"].IsArray()) {
        const auto& j_array = j_doc["MELTED"];
        for (auto it = j_array.Begin(); it != j_array.End(); ++it) {
            if (!it->IsObject() ||
                !it->HasMember("ID")     || !(*it)["ID"].IsInt64() ||
                !it->HasMember("AMOUNT") || !(*it)["AMOUNT"].IsNumber() ||
                !it->HasMember("DATE")   || !(*it)["DATE"].IsString()
            )
                continue;
            GoldPiece::Melt melt;
            melt.m_asset_id = int64(static_cast<wxLongLong_t>((*it)["ID"].GetInt64()));
            melt.m_amount   = (*it)["AMOUNT"].GetDouble();
            melt.m_date     = wxString::FromUTF8((*it)["DATE"].GetString());
            piece.m_melt_a.push_back(melt);
        }
    }
    return piece;
}

struct PieceCache
{
    std::map<int64, GoldPiece> piece_m;
    // piece that a shop has -> the pieces that were paid with it
    std::map<int64, std::vector<GoldPiece::Melt>> use_m;
};

// All pieces with details. They are read again after any change of INFOTABLE_V1.
static const PieceCache& gold_pieces()
{
    static PieceCache cache;
    static std::size_t change_c = s_never;
    const std::size_t new_change_c = InfoModel::instance().change_count();
    if (change_c != new_change_c) {
        cache.piece_m.clear();
        cache.use_m.clear();
        for (const auto& info : GoldInfo::find(s_piece_prefix)) {
            const GoldPiece piece = parse_piece(info.first, info.second);
            for (const GoldPiece::Melt& melt : piece.m_melt_a) {
                GoldPiece::Melt use = melt;
                use.m_asset_id = info.first;
                cache.use_m[melt.m_asset_id].push_back(use);
            }
            cache.piece_m.emplace(info.first, piece);
        }
        change_c = new_change_c;
    }
    return cache;
}

GoldPiece GoldPiece::find(int64 asset_id)
{
    const auto& piece_m = gold_pieces().piece_m;
    const auto it = piece_m.find(asset_id);
    if (it != piece_m.end())
        return it->second;
    GoldPiece piece;
    piece.m_asset_id = asset_id;
    return piece;
}

AssetModel::DataA GoldPiece::find_all()
{
    return AssetModel::instance().find_data_a(
        AssetModel::WHERE_TYPE(OP_EQ, AssetType(AssetType::e_jewellery)),
        TableClause::ORDERBY(AssetCol::NAME_ASSETNAME)
    );
}


const wxString GoldPiece::diamond_name(DIAMOND type)
{
    return (type == DIAMOND_LAB) ? wxString(_t("Lab-grown")) :
        (type == DIAMOND_NATURAL) ? wxString(_t("Natural")) : wxString("");
}

bool GoldPiece::save() const
{
    StringBuffer json_buffer;
    PrettyWriter<StringBuffer> json_writer(json_buffer);
    auto write_number = [&json_writer](const char* key, double value) {
        json_writer.Key(key);
        json_writer.Double(value);
    };
    auto write_text = [&json_writer](const char* key, const wxString& text) {
        json_writer.Key(key);
        json_writer.String(text.utf8_str());
    };
    json_writer.StartObject();
    json_writer.Key("QTY");
    json_writer.Int(m_qty);
    write_number("WEIGHT",       m_weight);
    write_number("GROSS",        m_gross);
    // for an earlier version, the other metals are not gold
    write_number("KARAT",        m_karat);
    if (m_metal != Metal::GOLD) {
        write_text(  "METAL",    m_metal == Metal::SILVER ? "SILVER" : "PLATINUM");
        write_number("FINENESS", m_fineness);
    }
    write_text(  "CATEGORY",     m_category);
    write_text(  "OWNER",        m_owner);
    if (!m_kept_at.empty())
        write_text("KEPT_AT", m_kept_at);
    write_number("COST",         m_typed_cost);
    write_text(  "OUT",          m_out_date);
    write_text(  "SHOP",         m_shop);
    write_text(  "BILL_NO",      m_bill_no);
    if (!m_billing_name.empty())
        write_text("BILLING_NAME", m_billing_name);
    write_number("RATE",         m_rate);
    write_number("DIAMOND_CT",   m_diamond_ct);
    write_number("DIAMOND_COST", m_diamond_cost);
    if (!m_stone_type.empty())
        write_text("STONE_TYPE", m_stone_type);
    write_number("STONE_CT",     m_stone_ct);
    write_number("STONE_COST",   m_stone_cost);
    if (m_diamond_type != DIAMOND_UNKNOWN)
        write_text("DIAMOND_TYPE", m_diamond_type == DIAMOND_LAB ? "LAB" : "NATURAL");
    if (m_has_diamond_recovery)
        write_number("DIAMOND_RECOVERY", m_diamond_recovery);
    if (m_has_stone_recovery)
        write_number("STONE_RECOVERY", m_stone_recovery);
    write_number("MAKING",       m_making);
    write_number("EXTRA",        m_extra);
    write_number("DISCOUNT",     m_discount);
    write_number("GST",          m_gst);
    write_number("PRICE",        m_price);
    write_number("TOTAL",        m_total);
    // also 0, which is a bill that is not rounded
    if (m_has_bill_round)
        write_number("BILL_ROUND_OFF", m_bill_round);
    write_number("OLD_GOLD",     m_old_gold);
    json_writer.Key("GIVEN");
    json_writer.Bool(m_given);
    json_writer.Key("GIFT");
    json_writer.Bool(m_is_gift);
    json_writer.Key("MINT");
    json_writer.Int64(m_mint_trx_id.GetValue());
    json_writer.Key("PAID_OUTSIDE");
    json_writer.Bool(m_is_paid_outside);
    if (std::abs(m_round_off) >= s_cent) {
        write_number("ROUND_OFF", m_round_off);
        write_text("ROUND_OFF_DATE", m_round_off_date);
    }
    if (!m_melt_a.empty()) {
        json_writer.Key("MELTED");
        json_writer.StartArray();
        for (const Melt& melt : m_melt_a) {
            json_writer.StartObject();
            json_writer.Key("ID");
            json_writer.Int64(melt.m_asset_id.GetValue());
            write_number("AMOUNT", melt.m_amount);
            write_text("DATE", melt.m_date);
            json_writer.EndObject();
        }
        json_writer.EndArray();
    }
    if (m_is_melted) {
        json_writer.Key("MELT");
        json_writer.Bool(true);
        write_number("MELT_VALUE", m_melt_value);
        // for an earlier version, which had also melted pieces
        if (is_exchanged()) {
            json_writer.Key("EXCHANGED");
            json_writer.Bool(true);
        }
    }
    if (m_is_melted || m_is_returned)
        write_text("MELT_SHOP", m_melt_shop);
    if (m_is_returned) {
        json_writer.Key("RETURNED");
        json_writer.Bool(true);
    }
    if (m_is_gift) {
        write_text("GIFT_FROM", m_gift_from);
        write_text("GIFT_OCCASION", m_gift_occasion);
        write_number("GIFT_GOLD", m_gift_gold);
        write_number("GIFT_VALUE", m_gift_value);
    }
    if (is_given()) {
        write_text("GIVEN_TO", m_given_to);
        write_text("GIVEN_OCCASION", m_given_occasion);
    }
    if (m_to_give) {
        json_writer.Key("TO_GIVE");
        json_writer.Bool(true);
        json_writer.Key("GIVE_TRX");
        json_writer.StartArray();
        for (const int64& trx_id : m_give_trx_a)
            json_writer.Int64(trx_id.GetValue());
        json_writer.EndArray();
    }
    json_writer.EndObject();

    const wxString key = s_piece_prefix + m_asset_id.ToString();
    const wxString value = wxString::FromUTF8(json_buffer.GetString());
    InfoModel::instance().saveRaw(key, value);
    return InfoModel::instance().getRaw(key, "") == value;
}

bool GoldPiece::remove(int64 asset_id)
{
    return remove_info(s_piece_prefix + asset_id.ToString());
}

GoldPiece::Bill GoldPiece::bill() const
{
    Bill b;
    // the gold of a minted piece was paid before; it is not on this bill
    const bool has_gold = purity() > 0 && !m_is_minted;
    const bool is_priced = !has_gold || m_rate > 0;
    b.gold = has_gold ? m_weight * m_rate : 0.0;
    b.stones = m_diamond_cost + m_stone_cost;
    if (b.stones <= 0 && is_priced && m_price > 0 && !m_is_minted)
        b.stones = std::max(m_price - b.gold - m_making - m_extra, 0.0);
    b.subtotal  = b.gold + b.stones + m_making + m_extra;
    b.discount  = std::abs(m_discount);
    b.taxable   = b.subtotal - b.discount;
    b.gst       = b.taxable * m_gst / 100.0;
    b.has_parts = is_priced && b.subtotal > 0;

    const double sum = b.taxable + b.gst;
    if (m_total > 0)
        b.total = m_total;
    else if (b.has_parts && sum > 0) {
        // first to two decimals, because the multiplications are not exact
        const double cents = std::round(sum * 100.0) / 100.0;
        // without a typed round off, up to the next whole number
        b.total = m_has_bill_round
            ? std::max(std::round((cents + m_bill_round) * 100.0) / 100.0, 0.0)
            : std::ceil(cents);
    }
    b.is_known = b.total > 0;
    if (b.has_parts && b.is_known)
        b.round_off = b.total - sum;
    return b;
}

int GoldPiece::recovery_percent(bool is_diamond)
{
    wxString value = GoldInfo::get(is_diamond ? s_diamond_key : s_stone_key);
    if (value.empty())
        value = GoldInfo::get(s_resale_key);
    const int percent = (!value.empty() && value.IsNumber()) ? wxAtoi(value) : 100;
    return std::clamp(percent, 0, 100);
}

bool GoldPiece::save_recovery_percent(bool is_diamond, int percent)
{
    InfoModel::instance().saveInt(is_diamond ? s_diamond_key : s_stone_key, percent);
    return recovery_percent(is_diamond) == percent;
}

std::pair<double, double> GoldPiece::stone_costs(const Bill& b) const
{
    if (m_diamond_cost + m_stone_cost > 0 || b.stones <= 0)
        return { m_diamond_cost, m_stone_cost };
    // it is not known what the stones are, unless there are only diamonds
    const bool is_diamond = m_stone_ct <= 0 && m_stone_recovery <= 0 &&
        (m_diamond_ct > 0 || m_diamond_type != DIAMOND_UNKNOWN || m_diamond_recovery > 0);
    return is_diamond ? std::make_pair(b.stones, 0.0) : std::make_pair(0.0, b.stones);
}

// to two decimals, as it is shown
static double part_of(double cost, int percent)
{
    return std::round(cost * percent) / 100.0;
}

double GoldPiece::diamond_recovery(const Bill& b) const
{
    return m_has_diamond_recovery
        ? m_diamond_recovery : part_of(stone_costs(b).first, recovery_percent(true));
}

double GoldPiece::stone_recovery(const Bill& b) const
{
    return m_has_stone_recovery
        ? m_stone_recovery : part_of(stone_costs(b).second, recovery_percent(false));
}

void GoldPiece::apply_value(
    const AssetData& asset_d, const mmDate& date, const TrxModel::DataA& trx_a,
    std::pair<double, double>& value
) {
    if (!is_jewellery(asset_d) || date < asset_d.m_start_date)
        return;
    const GoldPiece piece = find(asset_d.m_id);
    const GoldPiece::Bill b = piece.bill();
    if (piece.m_to_give) {
        // it was never owned, but what is still to be paid is not free money
        const double owed = piece.due(asset_d, b, linked(asset_d, date), date);
        value = { 0.0 - owed, 0.0 - owed };
        return;
    }
    const Linked l = linked(trx_a);
    // this money is still in an account of the user, but it is not free
    const double due = piece.due(asset_d, b, l, date);
    if (piece.is_out() && date.isoDate() >= piece.m_out_date) {
        const double owed = piece.melted_left(date) - due;
        value = { owed, owed };
        return;
    }
    // The asset has only what was paid from accounts. Without a rate of its
    // metal, and if it has none, the piece is worth its cost.
    const bool is_unpaid = (value.first == 0.0 && value.second == 0.0);
    if (!piece.m_is_gift && (
        b.is_known || piece.m_old_gold > 0 || !piece.m_melt_a.empty() || is_unpaid
    )) {
        const double cost = piece.cost(asset_d, b, l);
        value.second += cost - value.first;
        value.first = cost;
    }
    const double received = piece.m_is_gift ? piece.received_value(b, asset_d.m_start_date) : 0.0;
    if (received > 0)
        value = { received, received };

    const double stones = piece.stone_value(b);
    if (piece.pure_grams() > 0) {
        const double rate = piece.rate_on(date);
        if (rate > 0)
            value.second = piece.metal_value(rate) + stones;
        else if (piece.m_is_gift && value.second == 0.0)
            value.second = stones;
    }
    else if (b.stones > 0 || stones > 0)
        value.second = stones;

    value.first  -= due;
    value.second -= due;
}

TrxModel::DataA GoldPiece::linked_trx(const AssetData& asset_d)
{
    std::vector<int64> trx_id_a;
    const auto& piece_m = gold_pieces().piece_m;
    const auto it = piece_m.find(asset_d.m_id);
    if (it != piece_m.end() && it->second.m_to_give)
        trx_id_a = it->second.m_give_trx_a;
    else {
        for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
            AssetModel::s_ref_type, asset_d.m_id
        ))
            trx_id_a.push_back(tl_d.m_trx_id);
    }
    TrxModel::DataA trx_a;
    for (const int64& trx_id : trx_id_a) {
        // a payment may have been deleted in its account
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(trx_id);
        if (trx_n)
            trx_a.push_back(*trx_n);
    }
    return trx_a;
}

static TrxModel::DataA trx_until(const TrxModel::DataA& trx_a, const mmDate& date)
{
    TrxModel::DataA until_a;
    for (const TrxData& trx_d : trx_a) {
        if (trx_d.m_date() <= date)
            until_a.push_back(trx_d);
    }
    return until_a;
}

GoldPiece::Linked GoldPiece::linked(const AssetData& asset_d, const mmDate& date)
{
    return linked(trx_until(linked_trx(asset_d), date));
}

double GoldPiece::received_value(const Bill& b, const mmDate& date) const
{
    // without a rate or a total, the parts are not a bill
    if (b.is_known && (m_total > 0 || m_rate > 0))
        return b.total;
    // the stones alone are not the value of a piece with gold
    if (pure_grams() <= 0 || m_gift_gold > 0) {
        const double sum = m_gift_gold + m_diamond_cost + m_stone_cost;
        if (sum > 0)
            return sum;
    }
    // without a rate, it is not known what the metal was worth
    if (m_gift_value > 0 || pure_grams() <= 0)
        return m_gift_value;
    const double rate = rate_on(date);
    return (rate > 0)
        ? std::round(metal_value(rate) * 100.0) / 100.0 + m_diamond_cost + m_stone_cost
        : 0.0;
}

double GoldPiece::given_value(const Bill& b) const
{
    if (!is_out())
        return 0.0;
    const double rate = rate_on(mmDate(m_out_date));
    if (pure_grams() > 0 && rate <= 0)
        return 0.0;
    return metal_value(rate) + stone_value(b);
}

GoldPiece::Figures GoldPiece::figures(const AssetData& asset_d) const
{
    const mmDate today = mmDate::today();
    Figures f;
    f.bill   = bill();
    const TrxModel::DataA trx_a = linked_trx(asset_d);
    f.linked = linked(trx_a);
    f.cost   = cost(asset_d, f.bill, f.linked);
    f.full_cost = m_is_gift ? received_value(f.bill, asset_d.m_start_date) : f.cost;
    if (!m_is_gift) {
        // the same as in apply_value(), which has only the payments until today
        const Linked now = linked(trx_until(trx_a, today));
        const double recorded = now.paid + now.digital + melted(today);
        if (f.bill.is_known)
            f.outside = m_is_paid_outside ? std::max(left(f.bill, now, today), 0.0) : 0.0;
        else if (recorded <= 0)
            // only a cost was entered
            f.outside = f.cost - m_old_gold;
        f.paid = recorded + m_old_gold + f.outside;
        const double not_paid = unpaid(f.bill, now, today, f.outside);
        f.left = m_is_returned ? 0.0 : not_paid;
        f.to_mark = not_paid;
        f.return_base = std::max(f.cost - not_paid, 0.0);
    }
    else
        f.return_base = f.full_cost;
    f.base = m_is_returned ? f.return_base : f.full_cost;
    f.melted_left = melted_left(today);
    if (m_to_give)
        f.value = f.cost;
    else if (m_is_melted)
        f.value = m_melt_value;
    else if (is_given())
        f.value = given_value(f.bill);
    else if (is_out())
        f.value = f.linked.received;
    else
        // what is still to be paid does not change the value of the piece
        f.value = AssetModel::instance().get_data_value(asset_d).second + f.left;
    // An order that was cancelled before it was paid stays as it is.
    if (m_is_returned && f.value < f.return_base + s_cent)
        f.to_mark = 0.0;
    // a piece that was returned before anything was paid has cost nothing
    f.has_gain = f.full_cost > 0 && !is_given();
    f.gain = f.has_gain ? f.value - f.base : 0.0;
    return f;
}

bool GoldPiece::has_any()
{
    return !gold_pieces().piece_m.empty();
}

bool GoldPiece::has_metal(Metal::ID metal)
{
    const auto& piece_m = gold_pieces().piece_m;
    return std::any_of(piece_m.begin(), piece_m.end(), [metal](const auto& it) {
        return it.second.m_metal == metal && it.second.purity() > 0;
    });
}

wxArrayString GoldPiece::occasions()
{
    wxArrayString text_a;
    for (const auto& it : gold_pieces().piece_m) {
        for (const wxString* text_n : { &it.second.m_gift_occasion, &it.second.m_given_occasion }) {
            if (!text_n->empty() && text_a.Index(*text_n, false) == wxNOT_FOUND)
                text_a.Add(*text_n);
        }
    }
    text_a.Sort();
    return text_a;
}

GoldPiece::Linked GoldPiece::linked(const TrxModel::DataA& trx_a)
{
    Linked l;
    for (const TrxData& trx_d : trx_a) {
        if (!trx_d.is_valid() || trx_d.is_transfer())
            continue;
        const CurrencyData* currency_n = AccountModel::instance().get_id_currency_p(
            trx_d.m_account_id
        );
        double& sum = trx_d.is_deposit() ? l.received :
            DigitalGold::is_gold(trx_d.m_account_id) ? l.digital : l.paid;
        sum += trx_d.m_amount * CurrencyHistoryModel::instance().get_id_date_rate(
            currency_n->m_id, trx_d.m_date()
        );
    }
    return l;
}

double GoldPiece::melted(const mmDate& date) const
{
    double sum = 0.0;
    for (const Melt& melt : m_melt_a) {
        if (melt.m_date <= date.isoDate())
            sum += melt.m_amount;
    }
    return sum;
}

double GoldPiece::left(const Bill& b, const Linked& l, const mmDate& date) const
{
    return (m_is_gift || !b.is_known)
        ? 0.0 : b.total - l.paid - melted(date) - m_old_gold - m_round_off;
}

double GoldPiece::unpaid(
    const Bill& b, const Linked& l, const mmDate& date, double outside
) const {
    const double amount = b.is_known ? left(b, l, date) - outside : 0.0;
    return (amount >= 1.0 - s_cent) ? amount : 0.0;
}

double GoldPiece::due(
    const AssetData& asset_d, const Bill& b, const Linked& l, const mmDate& date
) const {
    if (m_is_gift || (m_is_returned && date.isoDate() >= m_out_date))
        return 0.0;
    double outside = 0.0;
    if (m_is_paid_outside && b.is_known) {
        const mmDate today = mmDate::today();
        if (date >= today)
            return 0.0;
        // the payments that are recorded now, also those after the date
        outside = std::max(left(b, linked(asset_d, today), today), 0.0);
    }
    return unpaid(b, l, date, outside);
}

std::vector<GoldPiece::Melt> GoldPiece::uses(int64 asset_id)
{
    std::vector<Melt> use_a;
    const auto& use_m = gold_pieces().use_m;
    const auto it = use_m.find(asset_id);
    if (it == use_m.end())
        return use_a;
    for (const Melt& use : it->second) {
        // the official MMEX may have deleted the asset, but not its details
        if (AssetModel::instance().get_idN_data_n(use.m_asset_id))
            use_a.push_back(use);
    }
    return use_a;
}

bool GoldPiece::is_paid_with(int64 asset_id, int64 other_id)
{
    const auto& piece_m = gold_pieces().piece_m;
    std::vector<int64> id_a = { asset_id };
    // the list grows with the pieces that have paid; each is there only once
    for (size_t i = 0; i < id_a.size(); ++i) {
        const auto it = piece_m.find(id_a[i]);
        if (it == piece_m.end())
            continue;
        for (const Melt& melt : it->second.m_melt_a) {
            if (melt.m_asset_id == other_id)
                return true;
            if (std::find(id_a.begin(), id_a.end(), melt.m_asset_id) == id_a.end())
                id_a.push_back(melt.m_asset_id);
        }
    }
    return false;
}

wxString GoldPiece::used_by(int64 asset_id)
{
    wxString text;
    for (const Melt& use : uses(asset_id)) {
        const wxString name = "\"" +
            AssetModel::instance().get_idN_data_n(use.m_asset_id)->m_name + "\"";
        if (!text.Contains(name))
            text += (text.empty() ? "" : ", ") + name;
    }
    return text;
}

double GoldPiece::melted_left(const mmDate& date) const
{
    if (!m_is_melted || date.isoDate() < m_out_date)
        return 0.0;
    double amount = m_melt_value;
    for (const Melt& use : uses(m_asset_id)) {
        if (use.m_date <= date.isoDate())
            amount -= use.m_amount;
    }
    return (amount >= s_cent) ? amount : 0.0;
}

double GoldPiece::cost(const AssetData& asset_d) const
{
    return cost(asset_d, bill());
}

// Read the transactions only if they are needed.
double GoldPiece::cost(const AssetData& asset_d, const Bill& b) const
{
    if (m_is_gift)
        return 0.0;
    if (b.is_known && !m_is_minted)
        return b.total - m_round_off;
    return cost(asset_d, b, linked(asset_d));
}

double GoldPiece::cost(const AssetData& asset_d, const Bill& b, const Linked& l) const
{
    if (m_is_gift)
        return 0.0;
    if (!b.is_known)
        return paid(asset_d, l) + m_old_gold;
    return (m_is_minted ? l.digital : 0.0) + b.total - m_round_off;
}

double GoldPiece::paid(const AssetData& asset_d, const Linked& l) const
{
    const double sum = l.paid + l.digital + melted();
    if (sum > 0)
        return sum;
    return (m_typed_cost > 0) ? m_typed_cost : std::max(asset_d.m_value, 0.0);
}

const wxString GoldPiece::status_name(bool with_gift) const
{
    wxString name = _t("Available");
    if (is_given())
        name = _t("Given");
    else if (m_is_returned)
        name = _t("Returned");
    else if (is_exchanged())
        name = _t("Exchanged");
    else if (is_out())
        name = _t("Sold");
    if (with_gift && m_is_gift)
        name += " (" + _t("Gift") + ")";
    return name;
}

// -- JewelleryTotals

void JewelleryTotals::add(const GoldPiece& piece, const GoldPiece::Figures& f)
{
    left   += f.left;
    melted += f.melted_left;
    if (piece.is_out())
        return;
    items += piece.m_qty;
    ++entries;
    cost       += f.full_cost;
    value      += f.value;
    gain       += f.gain;
    diamond_ct += piece.m_diamond_ct;
    if (piece.purity() <= 0)
        return;
    if (piece.m_metal == Metal::GOLD) {
        karat_m[piece.m_karat] += piece.m_weight;
        pure_gold += piece.pure_grams();
    }
    else
        metal_a[piece.m_metal] += piece.m_weight;
}

std::vector<std::pair<wxString, double>> JewelleryTotals::weights() const
{
    std::vector<std::pair<wxString, double>> weight_a;
    auto name = [](double karat) {
        return wxString::Format(_t("%gKT Weight"), karat);
    };
    const std::vector<double> usual_a = { 24.0, 22.0, 18.0, 14.0 };
    for (double karat : usual_a) {
        const auto it = karat_m.find(karat);
        weight_a.push_back({ name(karat), (it != karat_m.end()) ? it->second : 0.0 });
    }
    for (const auto& it : karat_m) {
        if (it.second > 0 && std::find(usual_a.begin(), usual_a.end(), it.first) == usual_a.end())
            weight_a.push_back({ name(it.first), it.second });
    }
    if (metal_a[Metal::SILVER] > 0)
        weight_a.push_back({ _t("Silver Weight"), metal_a[Metal::SILVER] });
    if (metal_a[Metal::PLATINUM] > 0)
        weight_a.push_back({ _t("Platinum Weight"), metal_a[Metal::PLATINUM] });
    return weight_a;
}

// -- MetalGrams

void MetalGrams::add(const MetalGrams& other)
{
    for (int i = 0; i <= Metal::COUNT; ++i)
        gram_a[i] += other.gram_a[i];
}

double MetalGrams::sum() const
{
    double grams = 0.0;
    for (double value : gram_a)
        grams += value;
    return grams;
}

bool MetalGrams::is_gold() const
{
    return sum() - gram_a[Metal::GOLD] < s_gram;
}

wxString MetalGrams::text(const wxString& separator) const
{
    wxString text;
    for (int i = 0; i <= Metal::COUNT; ++i) {
        if (gram_a[i] < s_gram)
            continue;
        if (!text.empty())
            text += separator;
        if (!is_gold())
            text += (i < Metal::COUNT
                ? Metal::name(static_cast<Metal::ID>(i)) : wxString(_t("Other"))
            ) + " ";
        text += CurrencyModel::instance().toString(gram_a[i], nullptr, 3) + " g";
    }
    return text;
}

// -- GoldNames

static const wxString& names_key(GoldNames::KIND kind)
{
    return (kind == GoldNames::TYPES) ? s_types_key :
        (kind == GoldNames::SHOPS) ? s_shops_key : s_persons_key;
}

// The names that were entered. The usual types are there from the beginning.
static wxArrayString stored_names(GoldNames::KIND kind)
{
    wxArrayString name_a;
    const wxString value = GoldInfo::get(names_key(kind));
    if (!value.empty()) {
        Document j_doc;
        j_doc.Parse(value.utf8_str());
        if (!j_doc.HasParseError() && j_doc.IsArray()) {
            for (auto it = j_doc.Begin(); it != j_doc.End(); ++it) {
                if (it->IsString())
                    name_a.Add(wxString::FromUTF8(it->GetString()));
            }
            return name_a;
        }
    }
    if (kind == GoldNames::TYPES) {
        name_a.Add(_t("Necklace"));
        name_a.Add(_t("Earrings"));
        name_a.Add(_t("Ring"));
        name_a.Add(_t("Bangle"));
        name_a.Add(_t("Bracelet"));
        name_a.Add(_t("Chain"));
        name_a.Add(_t("Pendant"));
        name_a.Add(_t("Coin"));
        name_a.Add(_t("Other"));
    }
    return name_a;
}

static bool save_names(GoldNames::KIND kind, const wxArrayString& name_a)
{
    StringBuffer json_buffer;
    Writer<StringBuffer> json_writer(json_buffer);
    json_writer.StartArray();
    for (const wxString& name : name_a)
        json_writer.String(name.utf8_str());
    json_writer.EndArray();
    const wxString value = wxString::FromUTF8(json_buffer.GetString());
    InfoModel::instance().saveRaw(names_key(kind), value);
    return InfoModel::instance().getRaw(names_key(kind), "") == value;
}

// The fields of a piece that have a name of this kind.
static std::vector<wxString*> name_fields(GoldNames::KIND kind, GoldPiece& piece)
{
    if (kind == GoldNames::TYPES)
        return { &piece.m_category };
    if (kind == GoldNames::PERSONS)
        return { &piece.m_owner, &piece.m_billing_name, &piece.m_gift_from, &piece.m_given_to };
    return { &piece.m_shop, &piece.m_melt_shop };
}

// The pieces that exist; the official MMEX may have deleted some assets.
static std::vector<GoldPiece> existing_pieces()
{
    std::vector<GoldPiece> piece_a;
    for (const auto& it : gold_pieces().piece_m) {
        if (AssetModel::instance().get_idN_data_n(it.first))
            piece_a.push_back(it.second);
    }
    return piece_a;
}

// Add the texts that are used in a field of the pieces.
static wxArrayString with_used(wxArrayString text_a, wxString GoldPiece::* field)
{
    for (const GoldPiece& piece : existing_pieces()) {
        const wxString& text = piece.*field;
        if (!text.empty() && text_a.Index(text, false) == wxNOT_FOUND)
            text_a.Add(text);
    }
    return text_a;
}

wxArrayString GoldPiece::places()
{
    wxArrayString place_a;
    place_a.Add(_t("Home"));
    place_a.Add(_t("Locker"));
    place_a.Add(_t("Being Worn"));
    place_a.Add(_t("Other"));
    return with_used(place_a, &GoldPiece::m_kept_at);
}

wxArrayString GoldPiece::stone_types()
{
    wxArrayString type_a;
    type_a.Add(_t("Gemstone"));
    type_a.Add(_t("American Diamond"));
    type_a.Add(_t("Stone"));
    type_a.Add(_t("Ruby"));
    type_a.Add(_t("Other Stone"));
    return with_used(type_a, &GoldPiece::m_stone_type);
}

wxArrayString GoldNames::find_all(KIND kind)
{
    wxArrayString name_a = stored_names(kind);
    for (GoldPiece& piece : existing_pieces()) {
        for (const wxString* name_n : name_fields(kind, piece)) {
            if (!name_n->empty() && name_a.Index(*name_n, false) == wxNOT_FOUND)
                name_a.Add(*name_n);
        }
    }
    if (kind != TYPES)
        std::sort(name_a.begin(), name_a.end(), [](const wxString& x, const wxString& y) {
            return x.CmpNoCase(y) < 0;
        });
    return name_a;
}

int GoldNames::use_count(KIND kind, const wxString& name)
{
    int count = 0;
    for (GoldPiece& piece : existing_pieces()) {
        const auto field_a = name_fields(kind, piece);
        if (std::any_of(field_a.begin(), field_a.end(), [&name](const wxString* name_n) {
            return name_n->IsSameAs(name, false);
        }))
            ++count;
    }
    return count;
}

wxString GoldNames::known(KIND kind, const wxString& name)
{
    const wxArrayString name_a = find_all(kind);
    const int i = name_a.Index(name, false);
    return (i != wxNOT_FOUND) ? name_a[i] : name;
}

bool GoldNames::add(KIND kind, const wxString& name)
{
    wxArrayString name_a = stored_names(kind);
    if (name.empty() || name_a.Index(name, false) != wxNOT_FOUND)
        return true;
    name_a.Add(name);
    return save_names(kind, name_a);
}

bool GoldNames::rename(KIND kind, const wxString& old_name, const wxString& new_name)
{
    wxArrayString name_a = stored_names(kind);
    const int i = name_a.Index(old_name, false);
    if (i != wxNOT_FOUND)
        name_a[i] = new_name;
    else
        name_a.Add(new_name);
    bool ok = save_names(kind, name_a);
    for (GoldPiece& piece : existing_pieces()) {
        bool is_changed = false;
        for (wxString* name_n : name_fields(kind, piece)) {
            if (name_n->IsSameAs(old_name, false)) {
                *name_n = new_name;
                is_changed = true;
            }
        }
        if (is_changed)
            ok = piece.save() && ok;
    }
    return ok;
}

bool GoldNames::remove(KIND kind, const wxString& name)
{
    wxArrayString name_a = stored_names(kind);
    const int i = name_a.Index(name, false);
    if (i != wxNOT_FOUND)
        name_a.RemoveAt(i);
    return save_names(kind, name_a);
}
