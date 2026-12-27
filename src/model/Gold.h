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
#include "AssetModel.h"
#include "StockModel.h"

// Gold is kept in the ordinary tables, so that it counts in every total and the
// official MMEX still opens the database:
//   gold rate    = price history of the symbol GoldRate::SYMBOL (24K, per gram)
//   digital gold = an Investment account with one stock, whose shares are grams
//   jewellery    = an Asset of type Jewellery
// Only the details without a column are stored separately, in INFOTABLE_V1.
// Values are always calculated; they are never stored.

struct GoldRate
{
    static const wxString SYMBOL;

    // the last rate entered on or before a date, or 0
    static double on(const mmDate& date);
    static double today() { return on(mmDate::today()); }
    static bool save(const mmDate& date, double rate);
    static bool remove(int64 history_id);
};

struct DigitalGold
{
    enum KIND { KIND_BUY = 0, KIND_HELD, KIND_SELL, KIND_MINT };

    struct Entry
    {
        TrxData trx_d = TrxData();
        double  grams = 0.0;    // negative when gold leaves
        double  price = 0.0;    // per gram
        KIND    kind  = KIND_BUY;
    };

    int64 m_account_id = -1;

    static bool is_gold(int64 account_id);
    static auto find_all() -> std::vector<DigitalGold>;
    static bool mark(int64 account_id);

    auto account_n() const -> const AccountData*;
    auto stock_n() const -> const StockData*;
    // valid entries, in the order of their dates
    auto entries() const -> std::vector<Entry>;

    double grams() const;
    double cost() const;
    double value() const;
    // the most that can be taken out on a date without going below zero later
    double available(const mmDate& date) const;

    // Add grams (positive) or take them out (negative) with a transaction that
    // was filled by the caller. The transaction is saved.
    bool add_entry(TrxData& trx_d, double grams) const;
    // calculate the grams, the cost and the price again from the entries
    static bool update(int64 stock_id);
};

struct GoldPiece
{
    int64    m_asset_id    = -1;
    double   m_weight      = 0.0;    // net gold, in grams
    double   m_karat       = 0.0;    // 24 is pure; 0 is not gold
    double   m_typed_cost  = 0.0;    // if it was not paid from an account
    wxString m_out_date;             // when it was sold or given; empty if owned
    bool     m_given       = false;
    int64    m_mint_trx_id = -1;     // the digital gold it was made of

    // the details of an asset; empty details if nothing was entered
    static auto find(int64 asset_id) -> GoldPiece;
    static bool is_jewellery(const AssetData& asset_d) {
        return asset_d.m_type.id() == AssetType::e_jewellery;
    }
    static auto find_all() -> AssetModel::DataA;
    static auto karat_name(double karat) -> const wxString;

    bool is_out() const { return !m_out_date.empty(); }
    bool save() const;
    static bool remove(int64 asset_id);

    // replace the value of the asset by the value of its gold
    static void apply_value(
        const AssetData& asset_d, const mmDate& date, std::pair<double, double>& value
    );
    // what was paid for it, also after it was sold
    static double paid(const AssetData& asset_d);
    static double sold_for(const AssetData& asset_d);
};
