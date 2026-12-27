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
#include "InfoModel.h"
#include "StockHistoryModel.h"
#include "TrxLinkModel.h"
#include "TrxModel.h"
#include "TrxShareModel.h"

static const wxString s_digital_prefix = "DIGITAL_GOLD_";
static const wxString s_piece_prefix   = "GOLD_PIECE_";
static const double   s_gram           = 0.00005;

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

// -- GoldRate

const wxString GoldRate::SYMBOL = "GOLD 24K";

double GoldRate::on(const mmDate& date)
{
    for (const StockHistoryData& sh_d : StockHistoryModel::instance().find_data_a(
        StockHistoryCol::WHERE_SYMBOL(OP_EQ, SYMBOL),
        StockHistoryModel::WHERE_DATE(OP_LE, date),
        TableClause::ORDERBY(StockHistoryCol::NAME_DATE, true),
        TableClause::LIMIT(1)
    )) {
        return sh_d.m_price;
    }
    return 0.0;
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

bool GoldRate::save(const mmDate& date, double rate)
{
    const int64 id = StockHistoryModel::instance().save_record(
        SYMBOL, date, rate, UpdateType(UpdateType::e_manual)
    );
    return id > 0 && update_all_digital();
}

bool GoldRate::remove(int64 history_id)
{
    return StockHistoryModel::instance().purge_id(history_id) && update_all_digital();
}

// -- DigitalGold

bool DigitalGold::is_gold(int64 account_id)
{
    return account_id > 0 &&
        !InfoModel::instance().getRaw(s_digital_prefix + account_id.ToString(), "").empty();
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

double DigitalGold::grams() const
{
    const StockData* gold_n = stock_n();
    return gold_n ? gold_n->m_num_shares : 0.0;
}

double DigitalGold::cost() const
{
    const StockData* gold_n = stock_n();
    return gold_n ? gold_n->m_purchase_value : 0.0;
}

double DigitalGold::value() const
{
    const StockData* gold_n = stock_n();
    return gold_n ? gold_n->current_value() : 0.0;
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

GoldPiece GoldPiece::find(int64 asset_id)
{
    GoldPiece piece;
    piece.m_asset_id = asset_id;

    const wxString value = InfoModel::instance().getRaw(
        s_piece_prefix + asset_id.ToString(), ""
    );
    if (value.empty())
        return piece;
    Document j_doc;
    j_doc.Parse(value.utf8_str());
    if (j_doc.HasParseError() || !j_doc.IsObject())
        return piece;

    if (j_doc.HasMember("WEIGHT") && j_doc["WEIGHT"].IsNumber())
        piece.m_weight = j_doc["WEIGHT"].GetDouble();
    if (j_doc.HasMember("KARAT") && j_doc["KARAT"].IsNumber())
        piece.m_karat = j_doc["KARAT"].GetDouble();
    if (j_doc.HasMember("COST") && j_doc["COST"].IsNumber())
        piece.m_typed_cost = j_doc["COST"].GetDouble();
    if (j_doc.HasMember("OUT") && j_doc["OUT"].IsString())
        piece.m_out_date = wxString::FromUTF8(j_doc["OUT"].GetString());
    if (j_doc.HasMember("GIVEN") && j_doc["GIVEN"].IsBool())
        piece.m_given = j_doc["GIVEN"].GetBool();
    if (j_doc.HasMember("MINT") && j_doc["MINT"].IsInt64())
        piece.m_mint_trx_id = int64(static_cast<wxLongLong_t>(j_doc["MINT"].GetInt64()));
    return piece;
}

AssetModel::DataA GoldPiece::find_all()
{
    return AssetModel::instance().find_data_a(
        AssetModel::WHERE_TYPE(OP_EQ, AssetType(AssetType::e_jewellery)),
        TableClause::ORDERBY(AssetCol::NAME_ASSETNAME)
    );
}

const wxString GoldPiece::karat_name(double karat)
{
    return (karat > 0) ? wxString::Format("%gK", karat) : wxString("");
}

bool GoldPiece::save() const
{
    StringBuffer json_buffer;
    PrettyWriter<StringBuffer> json_writer(json_buffer);
    json_writer.StartObject();
    json_writer.Key("WEIGHT");
    json_writer.Double(m_weight);
    json_writer.Key("KARAT");
    json_writer.Double(m_karat);
    json_writer.Key("COST");
    json_writer.Double(m_typed_cost);
    json_writer.Key("OUT");
    json_writer.String(m_out_date.utf8_str());
    json_writer.Key("GIVEN");
    json_writer.Bool(m_given);
    json_writer.Key("MINT");
    json_writer.Int64(m_mint_trx_id.GetValue());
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

void GoldPiece::apply_value(
    const AssetData& asset_d, const mmDate& date, std::pair<double, double>& value
) {
    if (!is_jewellery(asset_d) || date < asset_d.m_start_date)
        return;
    const GoldPiece piece = find(asset_d.m_id);
    if (piece.is_out() && date.isoDate() >= piece.m_out_date) {
        value = { 0.0, 0.0 };
        return;
    }
    // not paid from an account: worth what was typed, until there is a rate
    if (value.first == 0.0 && value.second == 0.0 && piece.m_typed_cost > 0)
        value = { piece.m_typed_cost, piece.m_typed_cost };
    if (piece.m_weight <= 0 || piece.m_karat <= 0)
        return;
    const double rate = GoldRate::on(date);
    if (rate > 0)
        value.second = piece.m_weight * piece.m_karat / 24.0 * rate;
}

static double linked_sum(const AssetData& asset_d, bool deposits)
{
    double sum = 0.0;
    for (const TrxLinkData& tl_d : TrxLinkModel::instance().find_ref_data_a(
        AssetModel::s_ref_type, asset_d.m_id
    )) {
        const TrxData* trx_n = TrxModel::instance().get_idN_data_n(tl_d.m_trx_id);
        if (!trx_n || !trx_n->is_valid() || trx_n->is_transfer() ||
            trx_n->is_deposit() != deposits
        )
            continue;
        const CurrencyData* currency_n = AccountModel::instance().get_id_currency_p(
            trx_n->m_account_id
        );
        sum += trx_n->m_amount * CurrencyHistoryModel::instance().get_id_date_rate(
            currency_n->m_id, trx_n->m_date()
        );
    }
    return sum;
}

double GoldPiece::paid(const AssetData& asset_d)
{
    const double sum = linked_sum(asset_d, false);
    if (sum > 0)
        return sum;
    const GoldPiece piece = find(asset_d.m_id);
    return (piece.m_typed_cost > 0) ? piece.m_typed_cost : std::max(asset_d.m_value, 0.0);
}

double GoldPiece::sold_for(const AssetData& asset_d)
{
    return linked_sum(asset_d, true);
}
