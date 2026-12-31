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
#include "GoldExport.h"

#include <algorithm>
#include <cmath>

#include "util/mmXlsx.h"
#include "model/AccountModel.h"
#include "model/AssetModel.h"
#include "model/CurrencyHistoryModel.h"
#include "model/Gold.h"
#include "model/TrxModel.h"

static const double s_cent = 0.005;

// An unknown amount or weight is 0, and it is left blank.
static mmXlsx::Cell money(double value, bool is_known)
{
    return mmXlsx::number(mmXlsx::MONEY, value, is_known);
}

static mmXlsx::Cell money(double value)
{
    return money(value, value > 0);
}

static mmXlsx::Cell grams(double value)
{
    return mmXlsx::number(mmXlsx::GRAMS, value, value > 0);
}

static mmXlsx::Cell whole(int value)
{
    return mmXlsx::number(mmXlsx::WHOLE, value);
}

// the latest first; of the same day, what was added last
template<class T>
static void sort_latest(std::vector<T>& item_a)
{
    std::sort(item_a.begin(), item_a.end(), [](const T& x, const T& y) {
        return (x.date != y.date) ? x.date > y.date : x.id > y.id;
    });
}

struct SheetRow
{
    int64 id = -1;
    wxString date;
    bool is_out = false;
    mmXlsx::Row row;
};

static void add_rows(mmXlsx::Sheet& sheet, std::vector<SheetRow>& row_a)
{
    sort_latest(row_a);
    // what is owned is above the others, as on the page
    std::stable_partition(row_a.begin(), row_a.end(), [](const SheetRow& row) {
        return !row.is_out;
    });
    for (const SheetRow& row : row_a)
        sheet.row_a.push_back(row.row);
}

static mmXlsx::Sheet jewellery_sheet(JewelleryTotals& totals)
{
    mmXlsx::Sheet sheet;
    sheet.name = _t("Jewellery");
    sheet.column_a = {
        { _t("Date"), 12 }, { _t("Name"), 28 }, { _t("Type"), 14 }, { _t("Qty"), 7 },
        { _t("Shop"), 20 }, { _t("Metal"), 10 }, { _t("Purity"), 9 },
        { _t("Gross Weight (Grams)"), 13 }, { _t("Net Weight (Grams)"), 13 },
        { _t("Cost"), 15 }, { _t("Paid Amount"), 15 }, { _t("Left to Pay"), 14 },
        { _t("Metal Value"), 15 }, { _t("Stone Value"), 14 }, { _t("Value Today"), 15 },
        { _t("Gain/Loss"), 14 }, { _t("Gain/Loss %"), 11 }, { _t("Status"), 18 },
        { _t("Shop Balance"), 14 }, { _t("Notes"), 40 },
        { _t("Belongs To"), 16 }, { _t("Where It's Kept"), 18 }, { _t("Billing Name"), 16 },
        { _t("Bill No."), 16 }, { _t("Rate per Gram"), 13 },
        { _t("Diamond Type"), 12 }, { _t("Diamonds (Carat)"), 11 }, { _t("Diamond Cost"), 14 },
        { _t("Est. Diamond Recovery"), 14 },
        { _t("Other Stone Type"), 16 }, { _t("Other Stones (Carat)"), 13 }, { _t("Other Stone Cost"), 14 },
        { _t("Est. Other Stone Recovery"), 14 },
        { _t("Making Charges"), 14 }, { _t("Extra Cost"), 13 }, { _t("Discount"), 13 },
        { _t("GST %"), 9 }, { _t("GST"), 13 }, { _t("Bill Total"), 15 },
        { _t("Gift From"), 16 }, { _t("Occasion"), 16 },
        { _t("Date Sold, Exchanged, etc."), 15 },
        { _t("Amount When Sold, Exchanged, etc."), 18 }
    };
    const mmDate today = mmDate::today();
    std::vector<SheetRow> row_a;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (piece.is_given())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        const GoldPiece::Bill& b = f.bill;
        totals.add(piece, f);
        const bool is_out = piece.is_out();
        const double metal = is_out ? 0.0 : piece.metal_value(piece.rate_on(today));
        const double stones = is_out ? 0.0 : piece.stone_value(b);

        SheetRow row;
        row.id     = asset_d.m_id;
        row.date   = asset_d.m_start_date.isoDate();
        row.is_out = is_out;
        row.row = {
            mmXlsx::date(row.date), mmXlsx::text(asset_d.m_name), mmXlsx::text(piece.m_category),
            whole(piece.m_qty), mmXlsx::text(piece.m_shop), mmXlsx::text(piece.metal_name()),
            mmXlsx::text(piece.purity() > 0 ? piece.purity_text() : wxString("")),
            grams(piece.m_gross), grams(piece.m_weight),
            money(f.full_cost), money(f.paid), money(f.left),
            money(metal), money(stones), money(f.value, true),
            money(f.gain, f.has_gain),
            mmXlsx::number(mmXlsx::PERCENT,
                f.base > 0 ? f.gain / f.base : 0.0, f.has_gain && f.base > 0
            ),
            mmXlsx::text(piece.status_name()), money(f.melted_left), mmXlsx::text(asset_d.m_notes),
            mmXlsx::text(piece.m_owner), mmXlsx::text(piece.m_kept_at),
            mmXlsx::text(piece.m_billing_name),
            mmXlsx::text(piece.m_bill_no), money(piece.m_rate),
            mmXlsx::text(GoldPiece::diamond_name(piece.m_diamond_type)),
            grams(piece.m_diamond_ct), money(piece.m_diamond_cost),
            money(is_out ? piece.m_diamond_recovery : piece.diamond_recovery(b)),
            mmXlsx::text(piece.m_stone_type),
            grams(piece.m_stone_ct), money(piece.m_stone_cost),
            money(is_out ? piece.m_stone_recovery : piece.stone_recovery(b)),
            money(piece.m_making), money(piece.m_extra),
            money(b.has_parts ? b.discount : piece.m_discount),
            // it has a value also if nothing was entered
            mmXlsx::number(mmXlsx::PERCENT, piece.m_gst / 100.0, b.has_parts && b.gst != 0),
            money(b.gst, b.has_parts && b.gst != 0), money(b.total, b.is_known),
            mmXlsx::text(piece.m_gift_from), mmXlsx::text(piece.m_gift_occasion),
            mmXlsx::date(piece.m_out_date), money(f.value, is_out)
        };
        row_a.push_back(row);
    }
    add_rows(sheet, row_a);
    return sheet;
}

static mmXlsx::Sheet gifts_sheet(int& items, double& cost)
{
    mmXlsx::Sheet sheet;
    sheet.name = _t("Gifts Given");
    sheet.column_a = {
        { _t("Date"), 12 }, { _t("Name"), 28 }, { _t("Qty"), 7 }, { _t("Given To"), 18 },
        { _t("Occasion"), 16 }, { _t("Metal"), 10 }, { _t("Purity"), 9 },
        { _t("Gross Weight (Grams)"), 13 }, { _t("Net Weight (Grams)"), 13 },
        { _t("How"), 20 }, { _t("Cost"), 15 }, { _t("Shop"), 20 }, { _t("Notes"), 40 }
    };
    std::vector<SheetRow> row_a;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (!piece.is_given())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        items += piece.m_qty;
        cost  += f.full_cost;
        SheetRow row;
        row.id   = asset_d.m_id;
        row.date = piece.given_date(asset_d);
        row.row = {
            mmXlsx::date(row.date), mmXlsx::text(asset_d.m_name), whole(piece.m_qty),
            mmXlsx::text(piece.m_given_to), mmXlsx::text(piece.m_given_occasion),
            mmXlsx::text(piece.metal_name()),
            mmXlsx::text(piece.purity() > 0 ? piece.purity_text() : wxString("")),
            grams(piece.m_gross), grams(piece.m_weight),
            mmXlsx::text(piece.m_to_give ? _t("Bought as a Gift") : _t("From My Jewellery")),
            money(f.full_cost), mmXlsx::text(piece.m_shop), mmXlsx::text(asset_d.m_notes)
        };
        row_a.push_back(row);
    }
    add_rows(sheet, row_a);
    return sheet;
}

// All payments for jewellery and for gifts, in the base currency.
static mmXlsx::Sheet payments_sheet()
{
    mmXlsx::Sheet sheet;
    sheet.name = _t("Payments");
    sheet.column_a = {
        { _t("Date"), 12 }, { _t("Item Name"), 28 }, { _t("Paid From"), 32 }, { _t("Amount"), 15 }
    };
    std::vector<SheetRow> row_a;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        auto add = [&](const wxString& date, const wxString& from, double amount) {
            SheetRow row;
            row.id   = asset_d.m_id;
            row.date = date;
            row.row  = {
                mmXlsx::date(date), mmXlsx::text(asset_d.m_name), mmXlsx::text(from),
                // a round off can be negative
                money(amount, true)
            };
            row_a.push_back(row);
        };
        for (const TrxData& trx_d : GoldPiece::linked_trx(asset_d)) {
            // the same as in GoldPiece::linked()
            if (!trx_d.is_valid() || trx_d.is_transfer() || trx_d.is_deposit())
                continue;
            const CurrencyData* currency_n = AccountModel::instance().get_id_currency_p(
                trx_d.m_account_id
            );
            add(trx_d.m_date().isoDate(), AccountModel::instance().get_id_name(trx_d.m_account_id),
                trx_d.m_amount * CurrencyHistoryModel::instance().get_id_date_rate(
                    currency_n->m_id, trx_d.m_date()
                )
            );
        }
        for (const GoldPiece::Melt& melt : piece.m_melt_a) {
            const AssetData* source_n = AssetModel::instance().get_idN_data_n(melt.m_asset_id);
            add(melt.m_date, (source_n ? source_n->m_name : wxString("?")) + " (" +
                GoldPiece::find(melt.m_asset_id).status_name(false) + ")", melt.m_amount
            );
        }
        if (piece.m_is_gift)
            continue;
        if (piece.m_old_gold > 0)
            add(asset_d.m_start_date.isoDate(), _t("Old Jewellery Not in My List"), piece.m_old_gold);
        if (std::abs(piece.m_round_off) >= s_cent)
            add(piece.m_round_off_date, _t("Round Off"), piece.m_round_off);
        const double outside = piece.figures(asset_d).outside;
        if (outside >= s_cent)
            add(asset_d.m_start_date.isoDate(), _t("Marked as Paid"), outside);
    }
    add_rows(sheet, row_a);
    return sheet;
}

static mmXlsx::Sheet summary_sheet(const JewelleryTotals& totals, int gift_items, double gift_cost)
{
    mmXlsx::Sheet sheet;
    sheet.name = _t("Summary");
    sheet.has_filter = false;
    sheet.column_a = { { _t("Summary"), 36 }, { _t("Value"), 18 }, { _t("Date"), 14 } };
    auto add = [&sheet](const wxString& name, const mmXlsx::Cell& value, const wxString& date = "") {
        sheet.row_a.push_back({ mmXlsx::text(name), value, mmXlsx::date(date) });
    };
    // a weight of the header is shown also if there is none
    auto weight = [](double value) { return mmXlsx::number(mmXlsx::GRAMS, value); };

    const wxString today = mmDate::today().isoDate();
    add(_t("Total Items"), whole(totals.items), today);
    if (totals.entries != totals.items)
        add(_t("Entries"), whole(totals.entries));
    add(_t("Total Cost"), money(totals.cost, true));
    add(_t("Current Value"), money(totals.value, true));
    add(_t("Profit/Loss"), money(totals.gain, true));
    add(_t("Profit/Loss %"), mmXlsx::number(mmXlsx::PERCENT,
        totals.cost > 0 ? totals.gain / totals.cost : 0.0, totals.cost > 0
    ));
    for (const auto& it : totals.weights())
        add(it.first + " (g)", weight(it.second));
    add(_t("Total Diamond Ct"), weight(totals.diamond_ct));
    add(_t("Total Pure Gold (24KT Eq.)") + " (g)", weight(totals.pure_gold));
    if (totals.left > 0)
        add(_t("Left to Pay"), money(totals.left));
    if (totals.melted > 0)
        add(_t("Balance with Shops"), money(totals.melted));
    add(_t("Counted in Total Worth"), money(totals.worth(), true));
    if (gift_items > 0) {
        add(_t("Gifts Given") + ": " + _t("Total Items"), whole(gift_items));
        add(_t("Gifts Given") + ": " + _t("Total Cost"), money(gift_cost, true));
    }
    for (int i = 0; i < Metal::COUNT; ++i) {
        const Metal::ID metal = static_cast<Metal::ID>(i);
        const double rate = GoldRate::today(metal);
        if (rate > 0)
            add(wxString::Format(_t("%s Rate per Gram (Pure)"), Metal::name(metal)),
                money(rate), GoldRate::today_date(metal)
            );
    }
    return sheet;
}

bool GoldExport::save(const wxString& path)
{
    JewelleryTotals totals;
    int gift_items = 0;
    double gift_cost = 0.0;
    mmXlsx book;
    book.m_sheet_a.push_back(jewellery_sheet(totals));
    book.m_sheet_a.push_back(gifts_sheet(gift_items, gift_cost));
    book.m_sheet_a.push_back(payments_sheet());
    book.m_sheet_a.push_back(summary_sheet(totals, gift_items, gift_cost));
    return book.save(path);
}
