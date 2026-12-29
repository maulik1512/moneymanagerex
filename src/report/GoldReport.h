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

#include <vector>

#include "_ReportBase.h"

class mmHTMLBuilder;

// The reports of "Jewellery & Gold". All figures come from GoldPiece::figures(),
// so they are the same as on the pages. What was given to others is only in the
// report of the gifts.
class GoldReport : public ReportBase
{
public:
    enum TYPE { TYPE_SUMMARY = 0, TYPE_SOLD, TYPE_CHARGES, TYPE_GIFTS, TYPE_SIZE };

    // not translated
    static auto type_name(TYPE type) -> const wxString;
    static auto type_id(TYPE type) -> REPORT_ID;

private:
    enum GROUP {
        GROUP_TYPE = 0, GROUP_PURITY, GROUP_OWNER, GROUP_SHOP, GROUP_SOURCE,
        GROUP_METAL, GROUP_BILLING
    };

    TYPE m_type;
    std::vector<GROUP> m_group_a;   // the choices of the report

public:
    explicit GoldReport(TYPE type);
    virtual wxString getHTMLText() override;

private:
    auto group() const -> GROUP;
    static auto group_name(GROUP group) -> const wxString;

    void addSummary(mmHTMLBuilder& hb) const;
    void addSold(mmHTMLBuilder& hb) const;
    void addCharges(mmHTMLBuilder& hb) const;
    void addGifts(mmHTMLBuilder& hb) const;
};
