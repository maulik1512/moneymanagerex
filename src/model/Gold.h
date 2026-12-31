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
#include <vector>

#include "base/_defs.h"
#include "base/mmDate.h"
#include "AccountModel.h"
#include "AssetModel.h"
#include "StockModel.h"
#include "TrxModel.h"

// Gold is kept in the ordinary tables, so that it counts in every total and the
// official MMEX still opens the database:
//   gold rate    = price history of the symbol GoldRate::SYMBOL (24K, per gram);
//                  silver and platinum have their own symbols, see Metal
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

// The metal of a piece. Its purity is in karat for gold (0 is not gold), and in
// parts per 1000 for the others.
struct Metal
{
    enum ID { GOLD = 0, SILVER, PLATINUM, COUNT };

    static auto name(ID id) -> const wxString;
    // the symbol of its rates in the price history
    static auto symbol(ID id) -> const wxString;
    static auto purities(ID id) -> const std::vector<double>&;
    static double usual_purity(ID id);
    // e.g., "22K" or "Silver 925"; empty if it is not gold
    static auto purity_name(ID id, double purity) -> const wxString;
};

// The rates that the user has entered, per gram of the pure metal.
struct GoldRate
{
    static const wxString SYMBOL;   // of gold

    // the last rate entered on or before a date, or 0
    static double on(const mmDate& date, Metal::ID metal = Metal::GOLD);
    static double today(Metal::ID metal = Metal::GOLD) {
        return on(mmDate::today(), metal);
    }
    // the date of that rate, YYYY-MM-DD; empty if there is none
    static auto today_date(Metal::ID metal) -> wxString;
    static bool save(const mmDate& date, double rate, Metal::ID metal);
    static bool remove(int64 history_id);
    // the symbol of one of the metals
    static bool is_symbol(const wxString& symbol);
};

struct DigitalGold
{
    enum KIND { KIND_BUY = 0, KIND_HELD, KIND_SELL, KIND_MINT };
    // what a change of an entry would do to the other entries
    enum CHANGE {
        CHANGE_OK = 0,
        CHANGE_SHORT,       // more gold would go out than there is on that day
        CHANGE_MINT_COST    // jewellery made of this gold would have another cost
    };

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
    // Save an entry that exists, after the caller has changed its transaction.
    bool update_entry(TrxData& trx_d, double grams) const;
    // Look at such a change before it is saved.
    auto check_change(const TrxData& trx_d, double grams) const -> CHANGE;
    // calculate the grams, the cost and the price again from the entries
    static bool update(int64 stock_id);
};

struct GoldPiece
{
    enum DIAMOND { DIAMOND_UNKNOWN = 0, DIAMOND_LAB, DIAMOND_NATURAL, DIAMOND_SIZE };

    // What is worked out from the typed fields of a bill. It is never stored.
    struct Bill
    {
        bool   has_parts = false;   // the parts are known, not only the total
        bool   is_known  = false;   // there is a total
        double gold      = 0.0;     // or the other metal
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

    // A payment with the value that a shop owes for a piece it has taken. In a
    // piece, m_asset_id is the one the shop took; in uses(), it is the piece that
    // was bought. In the code and in the stored text, "melt" is this value: it
    // was first made for jewellery that a shop melts.
    struct Melt
    {
        int64    m_asset_id = -1;
        double   m_amount   = 0.0;
        wxString m_date;
    };

    // What the pages and the reports show for a piece today.
    struct Figures
    {
        Bill   bill;
        Linked linked;
        double cost        = 0.0;   // the money spent; a gift has none
        // what is shown as the cost: also the value of a gift when it was received
        double full_cost   = 0.0;
        // for the gain: the same, but a piece that was returned before the whole
        // bill was paid has cost only what was paid
        double base        = 0.0;
        double return_base = 0.0;   // the base, if the piece is returned
        double value       = 0.0;   // today, or what it was sold, exchanged, etc. for
        bool   has_gain    = false; // the base is known, and it was not given
        double gain        = 0.0;
        double paid        = 0.0;   // until today
        double outside     = 0.0;   // the part of it that no account has paid
        double left        = 0.0;   // still to be paid; it is taken off the total worth
        double melted_left = 0.0;   // still owed by the shop
        // What the user can mark as paid: what is left. Also what was not paid for
        // a returned piece, if the shop gave back more than the known payments.
        double to_mark     = 0.0;
    };

    int64    m_asset_id    = -1;
    int      m_qty         = 1;      // how many items; all else is for the whole entry
    double   m_weight      = 0.0;    // of the metal only, in grams
    double   m_gross       = 0.0;    // with stones, in grams
    Metal::ID m_metal      = Metal::GOLD;
    double   m_karat       = 0.0;    // gold: 24 is pure; 0 is not gold
    double   m_fineness    = 0.0;    // the other metals: parts per 1000
    wxString m_category;             // necklace, ring, etc.
    wxString m_owner;                // the person it belongs to
    wxString m_kept_at;              // home, locker, etc.; it stays when it is sold or given
    // From an earlier version, if there is no bill and no payment. It was not paid
    // from an account. When the piece is edited, it becomes the total of the bill.
    double   m_typed_cost  = 0.0;
    bool     m_is_gift     = false;  // received as a gift, or inherited
    wxString m_out_date;             // when it was sold or given; empty if owned
    bool     m_given       = false;
    int64    m_mint_trx_id = -1;     // the digital gold it was made of

    // The bill, as it was typed; 0 or empty if it is not on the bill.
    wxString m_shop;
    wxString m_bill_no;
    wxString m_billing_name;         // the person on the bill
    double   m_rate         = 0.0;   // per gram, of the purity of the piece
    double   m_diamond_ct   = 0.0;
    double   m_diamond_cost = 0.0;
    wxString m_stone_type;           // of the other stones: ruby, etc.
    double   m_stone_ct     = 0.0;
    double   m_stone_cost   = 0.0;
    DIAMOND  m_diamond_type = DIAMOND_UNKNOWN;
    // What the user thinks that the stones would bring today, also 0. If it was not
    // typed, it is a percentage of their cost, see diamond_recovery().
    bool     m_has_diamond_recovery = false;
    double   m_diamond_recovery     = 0.0;
    bool     m_has_stone_recovery   = false;
    double   m_stone_recovery       = 0.0;
    double   m_making       = 0.0;
    double   m_extra        = 0.0;   // hallmark, etc.
    double   m_discount     = 0.0;
    double   m_gst          = 3.0;   // percent
    // Before the discount, from an earlier version. The stones are what is left of
    // it, if they have no cost. When the piece is edited, that becomes their cost.
    double   m_price        = 0.0;
    double   m_total        = 0.0;
    // The round off that was typed for a bill with details. Otherwise the bill is
    // rounded up. It is not used if there is a typed total.
    bool     m_has_bill_round = false;
    double   m_bill_round     = 0.0;
    double   m_old_gold     = 0.0;   // given in exchange; it moves no money
    std::vector<Melt> m_melt_a;      // paid with exchanged or returned pieces
    // The rest of the bill was paid, but not from an account; since the first day.
    bool     m_is_paid_outside = false;
    // A small part of the bill that the shop did not ask for: the bill is 156882,
    // and 156880 was paid. It moves no money, but nothing is left to pay for it. It
    // is negative if a little more than the bill was paid. The date is only shown.
    double   m_round_off    = 0.0;
    wxString m_round_off_date;

    // If a shop has it, and owes its value until it is used for other pieces:
    // it was exchanged, or it was returned and the shop keeps the refund.
    // m_out_date is the date.
    bool     m_is_melted    = false;
    double   m_melt_value   = 0.0;
    wxString m_melt_shop;

    // If it was returned to the shop. The refund went to an account, as in a
    // sale, or the shop keeps it; then m_is_melted is set too.
    bool     m_is_returned  = false;

    // If it was received as a gift. Nothing was paid; these are used only to
    // know what it was worth on that day, if there is no bill.
    wxString m_gift_from;
    wxString m_gift_occasion;
    // from an earlier version; they cannot be typed any more, but they are kept
    double   m_gift_gold    = 0.0;   // of the metal, without stones
    double   m_gift_value   = 0.0;   // of the whole piece

    // If it was given to somebody (m_given), or bought for somebody (m_to_give).
    // A piece that was bought for somebody was never owned. Its payments are
    // ordinary expenses without a link to the asset, so the asset has no value,
    // also in the official MMEX.
    wxString m_given_to;
    wxString m_given_occasion;
    bool     m_to_give      = false;
    std::vector<int64> m_give_trx_a; // the payments, if m_to_give

    // not stored
    bool     m_is_minted   = false;  // the bill has only the charges
    bool     m_has_origin  = false;  // it is known whether it was a gift

    // the details of an asset; empty details if nothing was entered
    static auto find(int64 asset_id) -> GoldPiece;
    static bool is_jewellery(const AssetData& asset_d) {
        return asset_d.m_type.id() == AssetType::e_jewellery;
    }
    static auto find_all() -> AssetModel::DataA;
    // empty if it is not known
    static auto diamond_name(DIAMOND type) -> const wxString;
    // the usual types of other stones, and those of all pieces
    static auto stone_types() -> wxArrayString;
    // the usual places where jewellery is kept, and those of all pieces
    static auto places() -> wxArrayString;

    // what was sold, given, exchanged or returned
    bool is_out() const { return !m_out_date.empty(); }
    bool is_exchanged() const { return m_is_melted && !m_is_returned; }
    bool is_owned() const { return !is_out() && !m_to_give; }
    // it belongs to somebody else now
    bool is_given() const { return m_to_give || (is_out() && m_given); }
    bool save() const;
    static bool remove(int64 asset_id);
    // "Available", "Sold", "Given", etc.; with "(Gift)" if it was received as a gift
    auto status_name(bool with_gift = true) const -> const wxString;
    // the day it was given, YYYY-MM-DD; what was bought as a gift, on that day
    auto given_date(const AssetData& asset_d) const -> const wxString {
        return m_to_give ? asset_d.m_start_date.isoDate() : m_out_date;
    }

    auto bill() const -> Bill;
    // in karat or in parts per 1000, see Metal; 0 if it is not of a metal
    double purity() const { return (m_metal == Metal::GOLD) ? m_karat : m_fineness; }
    auto purity_name() const -> const wxString { return Metal::purity_name(m_metal, purity()); }
    // without the name of the metal
    auto purity_text() const -> const wxString {
        return (m_metal == Metal::GOLD) ? purity_name() : wxString::Format("%g", purity());
    }
    auto metal_name() const -> const wxString {
        return (purity() > 0) ? Metal::name(m_metal) : wxString("");
    }
    // for sorting: from pure gold down to platinum
    double purity_order() const { return purity() - 10000.0 * m_metal; }
    // The rates are for 24K and 999, so these are the pure metal.
    double pure_grams() const {
        return (m_metal == Metal::GOLD) ? m_weight * m_karat / 24.0 :
            (m_fineness >= 999.0) ? m_weight : m_weight * m_fineness / 1000.0;
    }
    // the rate of its own metal; 0 if there is none until this date
    double rate_on(const mmDate& date) const { return GoldRate::on(date, m_metal); }
    double metal_value(double pure_rate) const { return pure_grams() * pure_rate; }
    // the cost of the diamonds and of the other stones, also if it is worked out
    // from the price of an earlier version
    auto stone_costs(const Bill& b) const -> std::pair<double, double>;
    // What the stones count for in the value of the piece: the typed amount, or
    // else the percentage of their cost.
    double diamond_recovery(const Bill& b) const;
    double stone_recovery(const Bill& b) const;
    double stone_value(const Bill& b) const { return diamond_recovery(b) + stone_recovery(b); }
    // The cost, also after it was sold: the total of the bill, or else what was
    // paid. The round off is taken off, because it was never spent. A piece made of digital gold costs what those grams did cost, and
    // the charges. A gift has no cost.
    double cost(const AssetData& asset_d) const;
    double cost(const AssetData& asset_d, const Bill& b) const;
    double cost(const AssetData& asset_d, const Bill& b, const Linked& l) const;

    // What a gift was worth when it was received, on this date: the total of the
    // bill, or else the metal with its rate of that day and the cost of the stones.
    // It is 0 if there was no rate yet. The amounts that were typed in an earlier
    // version are used before the rate.
    double received_value(const Bill& b, const mmDate& date) const;
    // the value on the day it was given; 0 if there was no rate of its metal
    double given_value(const Bill& b) const;
    auto figures(const AssetData& asset_d) const -> Figures;
    // the occasions of all gifts
    static auto occasions() -> wxArrayString;
    // there is at least one piece with details
    static bool has_any();
    // there is a piece of this metal
    static bool has_metal(Metal::ID metal);

    // The percentage of the cost that diamonds, or other stones, would bring; for
    // all pieces without a typed amount.
    static int recovery_percent(bool is_diamond);
    static bool save_recovery_percent(bool is_diamond, int percent);

    // What the asset counts in all totals on a date: the value of its metal and
    // the recovery of its stones, or what the shop still owes for it; less what is
    // still to be paid.
    // trx_a: the transactions of the asset until that date.
    static void apply_value(
        const AssetData& asset_d, const mmDate& date, const TrxModel::DataA& trx_a,
        std::pair<double, double>& value
    );
    static auto linked(const AssetData& asset_d, const mmDate& date = mmDate::max()) -> Linked;
    static auto linked(const TrxModel::DataA& trx_a) -> Linked;
    static auto linked_trx(const AssetData& asset_d) -> TrxModel::DataA;
    // what was paid or typed, without looking at the bill
    double paid(const AssetData& asset_d, const Linked& l) const;

    // paid with exchanged or returned pieces, until a date
    double melted(const mmDate& date = mmDate::max()) const;
    // The part of the bill that has no payment and is not rounded off; negative if
    // too much was paid.
    double left(const Bill& b, const Linked& l, const mmDate& date = mmDate::max()) const;
    // What is still to be paid, without what was paid outside of the accounts. It
    // is 0 if less than 1 is left, which is only a different rounding.
    double unpaid(
        const Bill& b, const Linked& l, const mmDate& date, double outside
    ) const;
    // The same, on a date; nothing is due any more after the piece was returned.
    double due(
        const AssetData& asset_d, const Bill& b, const Linked& l, const mmDate& date
    ) const;

    // the pieces that were paid with this one
    static auto uses(int64 asset_id) -> std::vector<Melt>;
    // The piece was paid with the other one, or with a piece that was, etc. Then
    // it cannot pay for the other one.
    static bool is_paid_with(int64 asset_id, int64 other_id);
    // their names, for a message; empty if there are none
    static auto used_by(int64 asset_id) -> wxString;
    // what the shop still owes for this piece on a date
    double melted_left(const mmDate& date = mmDate::max()) const;
};

// Weights of many pieces. Different metals are never added together.
struct MetalGrams
{
    double gram_a[Metal::COUNT + 1] = {};   // the last is for what has no metal

    void add(const GoldPiece& piece, double grams) {
        gram_a[piece.purity() > 0 ? static_cast<int>(piece.m_metal) : Metal::COUNT] += grams;
    }
    void add(const MetalGrams& other);
    // only for sorting
    double sum() const;
    // there is nothing else than gold
    bool is_gold() const;
    // e.g., "5.000 g" if there is only gold, or else "Gold 5.000 g, Silver 20.000 g"
    auto text(const wxString& separator = ", ") const -> wxString;
};

// The figures of the jewellery page. What was given to others is not a part.
struct JewelleryTotals
{
    // of what is owned now
    int    items      = 0;      // an entry can have several items
    int    entries    = 0;
    double cost       = 0.0;
    double value      = 0.0;
    double gain       = 0.0;
    double diamond_ct = 0.0;
    double pure_gold  = 0.0;
    std::map<double, double> karat_m;           // net weight of gold
    double metal_a[Metal::COUNT] = {};          // net weight of the other metals
    // also of what is not owned any more
    double left       = 0.0;    // still to be paid
    double melted     = 0.0;    // still owed by shops

    void add(const GoldPiece& piece, const GoldPiece::Figures& f);
    // what counts in all totals of the application
    double worth() const { return value + melted - left; }
    // The weights with their names. 24, 22, 18 and 14 karat are always there.
    auto weights() const -> std::vector<std::pair<wxString, double>>;
};

// The names of jewellery types, shops and persons: those that were entered, and
// those that are used in a piece. Upper and lower case letters are the same.
struct GoldNames
{
    enum KIND { TYPES = 0, SHOPS, PERSONS, KIND_SIZE };

    static auto find_all(KIND kind) -> wxArrayString;
    // the number of pieces that have this name
    static int  use_count(KIND kind, const wxString& name);
    // the name as it is in the list, or else as it was typed
    static auto known(KIND kind, const wxString& name) -> wxString;
    static bool add(KIND kind, const wxString& name);
    // also in all pieces
    static bool rename(KIND kind, const wxString& old_name, const wxString& new_name);
    static bool remove(KIND kind, const wxString& name);
};
