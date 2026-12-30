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
#include <vector>

// A simple Excel workbook (.xlsx): sheets with a bold header row. Numbers and
// dates are real values, and texts are never formulas. It does not depend on
// the number and date formats of the application.
class mmXlsx
{
public:
    enum FORMAT { TEXT = 0, WHOLE, MONEY, GRAMS, PERCENT, DATE, FORMAT_SIZE };

    struct Cell
    {
        FORMAT   format   = TEXT;
        bool     is_blank = true;
        wxString text;
        double   number   = 0.0;
    };
    using Row = std::vector<Cell>;

    struct Column
    {
        wxString name;
        double   width = 12.0;  // in characters
    };
    struct Sheet
    {
        wxString name;
        std::vector<Column> column_a;
        std::vector<Row> row_a;
        bool has_filter = true;
    };

    std::vector<Sheet> m_sheet_a;

public:
    // a blank cell for an empty text
    static auto text(const wxString& value) -> Cell;
    // A blank cell for a number that is not known. 0.05 is 5 percent.
    static auto number(FORMAT format, double value, bool is_known = true) -> Cell;
    // from YYYY-MM-DD
    static auto date(const wxString& iso_date) -> Cell;

    // Write the file. An existing file is replaced only if all was written.
    bool save(const wxString& path) const;

private:
    static auto sheet_xml(const Sheet& sheet, bool is_first) -> const wxString;
    auto sheet_names() const -> std::vector<wxString>;
};
