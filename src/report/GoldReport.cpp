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

#include "GoldReport.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>

#include "util/_util.h"
#include "htmlbuilder.h"

#include "model/AssetModel.h"
#include "model/CurrencyModel.h"
#include "model/Gold.h"

// -- cells

static wxString money(double value)
{
    return CurrencyModel::instance().toString(
        value, CurrencyModel::instance().get_base_data_n()
    );
}

// a part of a sum, in percent; blank if there is no sum
static wxString percent(double part, double sum)
{
    return (sum > 0) ? wxString::Format("%.2f%%", part / sum * 100.0) : wxString("");
}

// an unknown amount is blank
static void add_money(mmHTMLBuilder& hb, double value, bool is_known = true)
{
    hb.addMoneyCell(is_known ? value : -DBL_MAX);
}

static void add_percent(mmHTMLBuilder& hb, double part, double sum)
{
    hb.startTableCell(wxString::Format(
        " class='money' sorttable_customkey='%f' nowrap", (sum > 0) ? part / sum : -DBL_MAX
    ));
    hb.addText(percent(part, sum));
    hb.endTableCell();
}

// each metal is on its own line
static void add_grams(mmHTMLBuilder& hb, const MetalGrams& grams)
{
    hb.startTableCell(wxString::Format(
        " class='text-right' sorttable_customkey='%f' nowrap", grams.sum()
    ));
    hb.addText(grams.text("<br>"));
    hb.endTableCell();
}

static void add_count(mmHTMLBuilder& hb, int count)
{
    hb.addTableCell(wxString::Format("%d", count), true);
}

static void add_note(mmHTMLBuilder& hb, const wxString& text)
{
    hb.addText("<p>" + text + "</p>\n");
}

// the first columns are texts, the others are numbers
static void add_header(mmHTMLBuilder& hb, const std::vector<wxString>& name_a, size_t texts)
{
    hb.startThead();
    hb.startTableRow();
    for (size_t i = 0; i < name_a.size(); ++i)
        hb.addTableHeaderCell(name_a[i], (i < texts) ? "text-left" : "text-right");
    hb.endTableRow();
    hb.endThead();
}

// The groups of a report, by name; upper and lower case letters are the same.
template<class T>
static T& find_group(std::vector<T>& group_a, const wxString& name)
{
    for (T& group : group_a) {
        if (group.name.IsSameAs(name, false))
            return group;
    }
    group_a.push_back(T());
    group_a.back().name = name;
    return group_a.back();
}

// -- GoldReport

const wxString GoldReport::type_name(TYPE type)
{
    switch (type) {
    case TYPE_SOLD:    return _n("Sold and Exchanged Jewellery");
    case TYPE_CHARGES: return _n("Making Charges and Tax");
    case TYPE_GIFTS:   return _n("Gifts Given");
    default:           return _n("Jewellery Summary");
    }
}

ReportBase::REPORT_ID GoldReport::type_id(TYPE type)
{
    switch (type) {
    case TYPE_SOLD:    return REPORT_ID::JewellerySold;
    case TYPE_CHARGES: return REPORT_ID::JewelleryCharges;
    case TYPE_GIFTS:   return REPORT_ID::JewelleryGifts;
    default:           return REPORT_ID::JewellerySummary;
    }
}

GoldReport::GoldReport(TYPE type) :
    ReportBase(type_name(type)),
    m_type(type)
{
    setReportParameters(type_id(type));

    if (type == TYPE_SUMMARY)
        // the choice is saved by its number: add new groups at the end
        m_group_a = {
            GROUP_TYPE, GROUP_PURITY, GROUP_OWNER, GROUP_SHOP, GROUP_SOURCE,
            GROUP_METAL, GROUP_BILLING
        };
    else if (type == TYPE_CHARGES)
        m_group_a = { GROUP_SHOP, GROUP_TYPE };
    if (m_group_a.empty())
        return;
    wxString values;
    for (GROUP group : m_group_a)
        values += (values.empty() ? "" : ",") + group_name(group);
    m_selection_map["name"] = _t("Group By");
    m_selection_map["values"] = values;
    m_selection_map["default"] = group_name(m_group_a.front());
}

const wxString GoldReport::group_name(GROUP group)
{
    switch (group) {
    case GROUP_PURITY:  return _t("Metal and Purity");
    case GROUP_OWNER:   return _t("Belongs To");
    case GROUP_SHOP:    return _t("Shop");
    case GROUP_SOURCE:  return _t("Bought/Gift");
    case GROUP_METAL:   return _t("Metal");
    case GROUP_BILLING: return _t("Billing Name");
    default:            return _t("Jewellery Type");
    }
}

GoldReport::GROUP GoldReport::group() const
{
    const int i = m_generic_selection;
    return (i >= 0 && i < static_cast<int>(m_group_a.size())) ? m_group_a[i] : m_group_a.front();
}

wxString GoldReport::getHTMLText()
{
    mmHTMLBuilder hb;
    hb.init();
    hb.addReportHeader(getTitle());
    switch (m_type) {
    case TYPE_SOLD:    addSold(hb); break;
    case TYPE_CHARGES: addCharges(hb); break;
    case TYPE_GIFTS:   addGifts(hb); break;
    default:           addSummary(hb); break;
    }
    hb.end();
    return hb.getHTMLText();
}

// The jewellery that is owned now.
void GoldReport::addSummary(mmHTMLBuilder& hb) const
{
    struct Group
    {
        wxString name;
        double order = 0.0;
        int    count = 0, qty = 0;
        MetalGrams gross, net, pure;
        double base = 0.0, value = 0.0, gain = 0.0;
    };
    const GROUP by = group();
    std::vector<Group> group_a;
    Group total;
    int no_base = 0, no_gross = 0, no_weight = 0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (!piece.is_owned())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        wxString name =
            (by == GROUP_PURITY)  ? piece.purity_name() :
            (by == GROUP_OWNER)   ? piece.m_owner :
            (by == GROUP_SHOP)    ? piece.m_shop :
            (by == GROUP_BILLING) ? piece.m_billing_name :
            (by == GROUP_SOURCE)  ? wxString(piece.m_is_gift ? _t("Gift") : _t("Bought")) :
            (by == GROUP_METAL)   ? wxString(piece.purity() > 0 ? Metal::name(piece.m_metal) : wxString("")) :
            piece.m_category;
        if (name.empty())
            name = (by == GROUP_PURITY || by == GROUP_METAL) ? _t("Not Gold") : _t("Not Entered");
        // without a gross weight, it has no stones, or they were not weighed
        const double gross = (piece.m_gross > 0) ? piece.m_gross : piece.m_weight;
        if (piece.m_weight <= 0)
            ++no_weight;
        else if (piece.m_gross <= 0)
            ++no_gross;
        if (!f.has_gain)
            ++no_base;
        find_group(group_a, name).order = piece.purity_order();
        for (Group* sum_n : { &find_group(group_a, name), &total }) {
            ++sum_n->count;
            sum_n->qty += piece.m_qty;
            sum_n->gross.add(piece, gross);
            sum_n->net.add(piece, piece.m_weight);
            sum_n->pure.add(piece, piece.pure_grams());
            sum_n->base  += f.has_gain ? f.base : 0.0;
            sum_n->value += f.value;
            sum_n->gain  += f.gain;
        }
    }
    std::stable_sort(group_a.begin(), group_a.end(), [by](const Group& x, const Group& y) {
        return (by == GROUP_PURITY) ? x.order > y.order : x.value > y.value;
    });

    if (getChartSelection() == 0 && total.value > 0) {
        GraphData gd;
        GraphSeries data;
        data.name = _t("Value Today");
        for (const Group& row : group_a) {
            if (row.value <= 0)
                continue;
            gd.labels.push_back(HTMLEncode(row.name));
            data.values.push_back(row.value);
        }
        gd.series.push_back(data);
        gd.type = GraphData::PIE;
        hb.addChart(gd);
    }

    hb.addDivContainer("shadow");
    hb.startSortTable();
    add_header(hb, {
        group_name(by), _t("Entries"), _t("Items"), _t("Gross Weight"), _t("Net Weight"), _t("Pure Metal"),
        _t("Cost"), _t("Value Today"), _t("Gain/Loss"), _t("Gain/Loss %")
    }, 1);
    hb.startTbody();
    for (const Group& row : group_a) {
        hb.startTableRow();
        hb.addTableCell(HTMLEncode(row.name));
        add_count(hb, row.count);
        add_count(hb, row.qty);
        add_grams(hb, row.gross);
        add_grams(hb, row.net);
        add_grams(hb, row.pure);
        add_money(hb, row.base, row.base > 0);
        add_money(hb, row.value);
        add_money(hb, row.gain, row.base > 0);
        add_percent(hb, row.gain, row.base);
        hb.endTableRow();
    }
    hb.endTbody();
    hb.startTfoot();
    hb.addTotalRow(_t("Total:"), 10, std::vector<wxString>{
        wxString::Format("%d", total.count), wxString::Format("%d", total.qty), total.gross.text("<br>"), total.net.text("<br>"),
        total.pure.text("<br>"), money(total.base), money(total.value), money(total.gain),
        percent(total.gain, total.base)
    });
    hb.endTfoot();
    hb.endTable();

    add_note(hb, _t("An entry can have several items, e.g., a pair of earrings. For a gift that you received, the cost is its value on the day you received it."));
    if (no_base > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d entry has no cost. It is in the value today, but not in the gain or loss.",
            "%d entries have no cost. They are in the value today, but not in the gain or loss.",
            no_base), no_base
        ));
    if (no_weight > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d entry has no weight.", "%d entries have no weight.", no_weight), no_weight
        ));
    if (no_gross > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d entry has no gross weight. Its net weight is used.",
            "%d entries have no gross weight. Their net weight is used.", no_gross), no_gross
        ));
    hb.endDiv();
}

void GoldReport::addSold(mmHTMLBuilder& hb) const
{
    struct Row
    {
        wxString name, how, date, shop;
        int qty = 1;
        GoldPiece::Figures f;
    };
    std::vector<Row> row_a;
    double base = 0.0, value = 0.0, gain = 0.0;
    int no_base = 0, qty = 0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (!piece.is_out() || piece.is_given())
            continue;
        Row row;
        row.name = asset_d.m_name;
        row.how  = piece.status_name();
        row.qty  = piece.m_qty;
        qty += piece.m_qty;
        row.date = piece.m_out_date;
        row.shop = piece.m_melt_shop;
        row.f    = piece.figures(asset_d);
        value += row.f.value;
        if (row.f.has_gain) {
            base += row.f.base;
            gain += row.f.gain;
        }
        else
            ++no_base;
        row_a.push_back(row);
    }
    std::stable_sort(row_a.begin(), row_a.end(), [](const Row& x, const Row& y) {
        return x.date > y.date;
    });

    hb.addDivContainer("shadow");
    hb.startSortTable();
    add_header(hb, {
        _t("Name"), _t("Status"), _t("Date"), _t("Shop"), _t("Items"), _t("Cost"),
        _t("Amount Received"), _t("Profit/Loss"), _t("Profit/Loss %")
    }, 4);
    hb.startTbody();
    for (const Row& row : row_a) {
        hb.startTableRow();
        hb.addTableCell(HTMLEncode(row.name));
        hb.addTableCell(row.how);
        hb.addTableCellDate(row.date);
        hb.addTableCell(HTMLEncode(row.shop));
        add_count(hb, row.qty);
        add_money(hb, row.f.base, row.f.has_gain);
        add_money(hb, row.f.value);
        add_money(hb, row.f.gain, row.f.has_gain);
        add_percent(hb, row.f.gain, row.f.base);
        hb.endTableRow();
    }
    hb.endTbody();
    hb.startTfoot();
    hb.addTotalRow(_t("Total:"), 9, std::vector<wxString>{
        wxString::Format("%d", qty), money(base), money(value), money(gain), percent(gain, base)
    });
    hb.endTfoot();
    hb.endTable();
    add_note(hb, _t("Melted and returned items are here too. For an exchanged, melted or returned item, the amount is what the shop gave for it, also as a balance. For a gift that you received, the cost is its value on the day you received it. For an item that was returned before the whole bill was paid, the cost is what was paid."));
    if (no_base > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d entry has no cost. It is not in the profit or loss.",
            "%d entries have no cost. They are not in the profit or loss.",
            no_base), no_base
        ));
    hb.endDiv();
}

// What does not come back when a piece is sold.
void GoldReport::addCharges(mmHTMLBuilder& hb) const
{
    struct Group
    {
        wxString name;
        int    count = 0, qty = 0;
        double cost = 0.0, making = 0.0, extra = 0.0, gst = 0.0, discount = 0.0;
        double charges() const { return making + extra + gst; }
    };
    const GROUP by = group();
    std::vector<Group> group_a;
    Group total;
    int no_parts = 0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (piece.m_is_gift || piece.is_given())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        if (!f.bill.has_parts) {
            ++no_parts;
            continue;
        }
        wxString name = (by == GROUP_TYPE) ? piece.m_category : piece.m_shop;
        if (name.empty())
            name = _t("Not Entered");
        for (Group* sum_n : { &find_group(group_a, name), &total }) {
            ++sum_n->count;
            sum_n->qty      += piece.m_qty;
            sum_n->cost     += f.cost;
            sum_n->making   += piece.m_making;
            sum_n->extra    += piece.m_extra;
            sum_n->gst      += f.bill.gst;
            sum_n->discount += f.bill.discount;
        }
    }
    std::stable_sort(group_a.begin(), group_a.end(), [](const Group& x, const Group& y) {
        return x.charges() > y.charges();
    });

    hb.addDivContainer("shadow");
    hb.startSortTable();
    add_header(hb, {
        group_name(by), _t("Entries"), _t("Items"), _t("Cost"),
        _t("Making Charges"), _t("Making Charges %"), _t("Extra Cost"), _t("GST"),
        _t("Total Charges"), _t("Total Charges %"), _t("Discount")
    }, 1);
    hb.startTbody();
    for (const Group& row : group_a) {
        hb.startTableRow();
        hb.addTableCell(HTMLEncode(row.name));
        add_count(hb, row.count);
        add_count(hb, row.qty);
        add_money(hb, row.cost);
        add_money(hb, row.making);
        add_percent(hb, row.making, row.cost);
        add_money(hb, row.extra);
        add_money(hb, row.gst);
        add_money(hb, row.charges());
        add_percent(hb, row.charges(), row.cost);
        add_money(hb, row.discount);
        hb.endTableRow();
    }
    hb.endTbody();
    hb.startTfoot();
    hb.addTotalRow(_t("Total:"), 11, std::vector<wxString>{
        wxString::Format("%d", total.count), wxString::Format("%d", total.qty), money(total.cost),
        money(total.making), percent(total.making, total.cost), money(total.extra),
        money(total.gst), money(total.charges()), percent(total.charges(), total.cost),
        money(total.discount)
    });
    hb.endTfoot();
    hb.endTable();
    add_note(hb, _t("These charges are a part of the cost, but they do not come back when the jewellery is sold. The percent is of the cost. The discount is not taken off the charges. Bought jewellery that was sold, exchanged, melted or returned is included."));
    if (no_parts > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d bought entry is left out, because its bill has no details.",
            "%d bought entries are left out, because their bills have no details.",
            no_parts), no_parts
        ));
    hb.endDiv();
}

void GoldReport::addGifts(mmHTMLBuilder& hb) const
{
    struct Row
    {
        wxString date, name, occasion, metal, purity, shop, notes;
        MetalGrams gross, net;
        int    qty = 1;
        bool   is_own = false;  // it was the user's own jewellery
        double cost = 0.0;
    };
    struct Person
    {
        wxString name;
        std::vector<Row> row_a;
        int    count = 0, qty = 0;
        MetalGrams gross, net;
        double cost = 0.0, left = 0.0;
    };
    std::vector<Person> person_a;
    Person total;
    int no_cost = 0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (!piece.is_given())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        Row row;
        row.is_own   = !piece.m_to_give;
        row.date     = piece.given_date(asset_d);
        row.name     = asset_d.m_name;
        row.occasion = piece.m_given_occasion;
        row.metal    = piece.metal_name();
        row.purity   = (piece.purity() > 0) ? piece.purity_text() : wxString("");
        row.shop     = piece.m_shop;
        row.notes    = asset_d.m_notes;
        row.gross.add(piece, std::max(piece.m_gross, 0.0));
        row.net.add(piece, piece.m_weight);
        row.cost     = f.full_cost;
        row.qty      = piece.m_qty;
        if (row.cost <= 0)
            ++no_cost;
        Person& person = find_group(person_a, piece.m_given_to);
        person.row_a.push_back(row);
        for (Person* sum_n : { &person, &total }) {
            ++sum_n->count;
            sum_n->qty += row.qty;
            sum_n->gross.add(row.gross);
            sum_n->net.add(row.net);
            sum_n->cost += row.cost;
            sum_n->left += f.left;
        }
    }
    // those without a name are the last
    std::stable_sort(person_a.begin(), person_a.end(), [](const Person& x, const Person& y) {
        if (x.name.empty() != y.name.empty())
            return y.name.empty();
        return x.name.CmpNoCase(y.name) < 0;
    });

    auto total_cells = [](const Person& sum) {
        // the columns after the name
        return std::vector<wxString>{
            wxString::Format("%d", sum.qty), "", "", "",
            sum.gross.text("<br>"), sum.net.text("<br>"), "", money(sum.cost), "", ""
        };
    };
    hb.addDivContainer("shadow");
    hb.startTable();
    const std::vector<std::pair<wxString, bool>> column_a = {   // name, is a number
        { _t("Date"), false }, { _t("Name"), false }, { _t("Items"), true },
        { _t("Occasion"), false }, { _t("Metal"), false }, { _t("Purity"), false },
        { _t("Gross Weight"), true }, { _t("Net Weight"), true }, { _t("How"), false },
        { _t("Cost"), true }, { _t("Shop"), false }, { _t("Notes"), false }
    };
    const int cols = static_cast<int>(column_a.size());
    hb.startThead();
    hb.startTableRow();
    for (const auto& column : column_a)
        hb.addTableHeaderCell(column.first, column.second ? "text-right" : "text-left");
    hb.endTableRow();
    hb.endThead();
    for (Person& person : person_a) {
        std::stable_sort(person.row_a.begin(), person.row_a.end(), [](const Row& x, const Row& y) {
            return x.date < y.date;
        });
        hb.startThead();
        hb.startTableRow();
        hb.addTableHeaderCell(
            person.name.empty() ? wxString(_t("Person Not Entered")) : HTMLEncode(person.name),
            "text-left", cols
        );
        hb.endTableRow();
        hb.endThead();
        hb.startTbody();
        for (const Row& row : person.row_a) {
            hb.startTableRow();
            hb.addTableCellDate(row.date);
            hb.addTableCell(HTMLEncode(row.name));
            add_count(hb, row.qty);
            hb.addTableCell(HTMLEncode(row.occasion));
            hb.addTableCell(row.metal);
            hb.addTableCell(row.purity);
            add_grams(hb, row.gross);
            add_grams(hb, row.net);
            hb.addTableCell(row.is_own ? _t("From My Jewellery") : _t("Bought as a Gift"));
            add_money(hb, row.cost, row.cost > 0);
            hb.addTableCell(HTMLEncode(row.shop));
            hb.addTableCell(HTMLEncode(row.notes));
            hb.endTableRow();
        }
        hb.addTotalRow(wxString::Format(
            wxPLURAL("Total: %d gift", "Total: %d gifts", person.count), person.count
        ), cols, total_cells(person));
        hb.endTbody();
    }
    hb.startTfoot();
    hb.addTotalRow(wxString::Format("%s %d", _t("Grand Total:"), total.count),
        cols, total_cells(total)
    );
    hb.endTfoot();
    hb.endTable();
    add_note(hb, _t("The cost is what was paid, or the bill. For a gift that you received and gave to someone, it is the value on the day you received it. Only what you bought as a gift is an expense."));
    if (total.left > 0)
        add_note(hb, _t("Left to Pay") + ": " + money(total.left));
    if (no_cost > 0)
        add_note(hb, wxString::Format(wxPLURAL(
            "%d entry has no cost.", "%d entries have no cost.", no_cost), no_cost
        ));
    hb.endDiv();
}
