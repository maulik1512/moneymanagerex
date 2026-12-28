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

#include <map>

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

// The details in INFOTABLE_V1. They are asked for every account and asset, so
// they are read once and kept until that table is changed.
struct GoldInfo
{
    // the text of a key; empty if there is none
    static auto get(const wxString& key) -> wxString;
    // the text of all keys that begin with a prefix, by the id after the prefix
    static auto find(const wxString& prefix) -> std::map<int64, wxString>;
};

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

    // what is in the account now
    struct Held
    {
        double grams = 0.0;
        double cost  = 0.0;
        double value = 0.0;
    };

    int64 m_account_id = -1;

    static bool is_gold(int64 account_id);
    static auto find_all() -> std::vector<DigitalGold>;
    static bool mark(int64 account_id);

    auto account_n() const -> const AccountData*;
    auto stock_n() const -> const StockData*;
    // valid entries, in the order of their dates
    auto entries() const -> std::vector<Entry>;

    auto held() const -> Held;
    double grams() const { return held().grams; }
    double cost() const { return held().cost; }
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
    // What is worked out from the typed fields of a bill. It is never stored.
    struct Bill
    {
        bool   has_parts = false;   // the parts are known, not only the total
        bool   is_known  = false;   // there is a total
        double gold      = 0.0;
        double stones    = 0.0;     // diamonds and other stones
        double subtotal  = 0.0;
        double discount  = 0.0;
        double taxable   = 0.0;
        double gst       = 0.0;
        double round_off = 0.0;
        double total     = 0.0;
    };

    // the transactions of a piece, in the base currency
    struct Linked
    {
        double paid     = 0.0;  // from accounts and gold plans
        double digital  = 0.0;  // the cost of the digital gold
        double received = 0.0;  // when it was sold
    };

    int64    m_asset_id    = -1;
    double   m_weight      = 0.0;    // net gold, in grams
    double   m_gross       = 0.0;    // with stones, in grams
    double   m_karat       = 0.0;    // 24 is pure; 0 is not gold
    wxString m_category;             // necklace, ring, etc.
    wxString m_owner;                // the person it belongs to
    double   m_typed_cost  = 0.0;    // if there is no bill and no payment
    bool     m_is_gift     = false;  // received as a gift, or inherited
    wxString m_out_date;             // when it was sold or given; empty if owned
    bool     m_given       = false;
    int64    m_mint_trx_id = -1;     // the digital gold it was made of

    // The bill, as it was typed; 0 or empty if it is not on the bill.
    wxString m_shop;
    wxString m_bill_no;
    double   m_rate         = 0.0;   // per gram, of the purity of the piece
    double   m_diamond_ct   = 0.0;
    double   m_diamond_cost = 0.0;
    double   m_stone_ct     = 0.0;
    double   m_stone_cost   = 0.0;
    double   m_making       = 0.0;
    double   m_extra        = 0.0;   // hallmark, etc.
    double   m_discount     = 0.0;
    double   m_gst          = 3.0;   // percent
    double   m_price        = 0.0;   // before the discount
    double   m_total        = 0.0;
    double   m_old_gold     = 0.0;   // given in exchange; it moves no money

    // not stored
    bool     m_is_minted   = false;  // the bill has only the charges
    bool     m_has_origin  = false;  // it is known whether it was a gift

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

    auto bill() const -> Bill;
    double pure_grams() const { return m_weight * m_karat / 24.0; }
    double gold_value(double rate_24k) const { return pure_grams() * rate_24k; }
    // the cost of the stones, or the part of it that they count for
    double stone_value() const { return stone_value(bill()); }
    double stone_value(const Bill& b) const { return b.stones * stone_resale() / 100.0; }
    // The cost, also after it was sold: the total of the bill, or else what was
    // paid. A piece made of digital gold costs what those grams did cost, and
    // the charges. A gift has no cost.
    double cost(const AssetData& asset_d) const;
    double cost(const AssetData& asset_d, const Bill& b) const;
    double cost(const AssetData& asset_d, const Bill& b, const Linked& l) const;

    // the percentage of the cost that stones count for; one setting for all
    static int stone_resale();
    static bool save_stone_resale(int percent);

    // replace the value of the asset by the value of its gold and stones
    static void apply_value(
        const AssetData& asset_d, const mmDate& date, std::pair<double, double>& value
    );
    static auto linked(const AssetData& asset_d) -> Linked;
    // what was paid or typed, without looking at the bill
    double paid(const AssetData& asset_d, const Linked& l) const;
};
