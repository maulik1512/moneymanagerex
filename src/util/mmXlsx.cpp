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
#include "mmXlsx.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

#include <wx/file.h>
#include <wx/log.h>
#include <wx/mstream.h>
#include <wx/zipstrm.h>

static const wxString s_xml_head =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
static const wxString s_main_ns =
    "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
static const wxString s_doc_ns =
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
static const wxString s_package_ns =
    "http://schemas.openxmlformats.org/package/2006/";

// the style of the header row; the styles before it are those of mmXlsx::FORMAT
static const int s_header_style = mmXlsx::FORMAT_SIZE;

// -- texts and numbers in XML

static bool is_hex(wxUint32 c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Excel reads _x0041_ as a character
static bool is_escape(const std::vector<wxUint32>& char_a, size_t i)
{
    return i + 6 < char_a.size() && char_a[i] == '_' && char_a[i + 1] == 'x' &&
        is_hex(char_a[i + 2]) && is_hex(char_a[i + 3]) &&
        is_hex(char_a[i + 4]) && is_hex(char_a[i + 5]) && char_a[i + 6] == '_';
}

// The text in XML, without the characters that are not allowed there.
static wxString xml_text(const wxString& text)
{
    // the most that a cell can have
    const size_t most = 32000;
    // on Windows, these are parts of UTF-16
    std::vector<wxUint32> char_a;
    for (const wxUniChar c : text) {
        if (char_a.size() >= most)
            break;
        char_a.push_back(static_cast<wxUint32>(c.GetValue()));
    }

    wxString xml;
    for (size_t i = 0; i < char_a.size(); ++i) {
        const wxUint32 c = char_a[i];
        if (c >= 0xD800 && c <= 0xDBFF) {
            // only together with the second part
            if (i + 1 < char_a.size() && char_a[i + 1] >= 0xDC00 && char_a[i + 1] <= 0xDFFF) {
                const wxUint32 full = 0x10000 + ((c - 0xD800) << 10) + (char_a[i + 1] - 0xDC00);
                xml += wxString::Format("&#%u;", static_cast<unsigned int>(full));
                ++i;
            }
        }
        else if ((c < 0x20 && c != '\t' && c != '\n') ||
            (c >= 0xDC00 && c <= 0xDFFF) || c == 0xFFFE || c == 0xFFFF
        )
            continue;
        else if (c == '&')
            xml += "&amp;";
        else if (c == '<')
            xml += "&lt;";
        else if (c == '>')
            xml += "&gt;";
        else if (c == '"')
            xml += "&quot;";
        else if (is_escape(char_a, i))
            xml += "_x005F_";
        else
            xml += wxUniChar(c);
    }
    return xml;
}

// with a point, for any language
static wxString xml_number(double value)
{
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(15) << value;
    return wxString::FromAscii(stream.str().c_str());
}

// The number of a date in Excel: 1 is 1900-01-01, and 25569 is 1970-01-01. It
// is right from March 1900. 0 if it is not a date.
static double date_number(const wxString& iso_date)
{
    long year = 0, month = 0, day = 0;
    if (iso_date.length() < 10 || !iso_date.Mid(0, 4).ToLong(&year) ||
        !iso_date.Mid(5, 2).ToLong(&month) || !iso_date.Mid(8, 2).ToLong(&day) ||
        year < 1901 || month < 1 || month > 12 || day < 1 || day > 31
    )
        return 0.0;
    // the days until the date, in years that begin in March
    if (month <= 2) {
        --year;
        month += 12;
    }
    const long days = 365 * year + year / 4 - year / 100 + year / 400 +
        (153 * (month - 3) + 2) / 5 + day - 1;
    // 719468 is 1970-01-01
    return static_cast<double>(days - 719468 + 25569);
}

// A, B, ..., Z, AA, AB, ...
static wxString column_name(size_t col)
{
    wxString name;
    for (size_t i = col + 1; i > 0; i = (i - 1) / 26)
        name = wxString(static_cast<char>('A' + (i - 1) % 26)) + name;
    return name;
}

static wxString cell_name(size_t col, size_t row)
{
    return column_name(col) + wxString::Format("%d", static_cast<int>(row));
}

static wxString text_cell(size_t col, size_t row, int style, const wxString& text)
{
    return "<c r=\"" + cell_name(col, row) + "\" s=\"" + wxString::Format("%d", style) +
        "\" t=\"inlineStr\"><is><t xml:space=\"preserve\">" + xml_text(text) + "</t></is></c>";
}

// -- the parts of the file

static wxString styles_xml()
{
    // in the order of mmXlsx::FORMAT. The formats below 164 are in Excel; 14 is
    // the short date of the computer, and 49 is text.
    static const int format_a[mmXlsx::FORMAT_SIZE] = { 49, 3, 4, 164, 10, 14 };
    wxString xf;
    for (int format : format_a)
        xf += wxString::Format(
            "<xf numFmtId=\"%d\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>",
            format
        );
    xf += "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" "
        "applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\">"
        "<alignment vertical=\"center\" wrapText=\"1\"/></xf>";

    return s_xml_head + "<styleSheet xmlns=\"" + s_main_ns + "\">"
        "<numFmts count=\"1\"><numFmt numFmtId=\"164\" formatCode=\"#,##0.000\"/></numFmts>"
        "<fonts count=\"2\">"
        "<font><sz val=\"11\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "</fonts>"
        "<fills count=\"3\">"
        "<fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE7E6E6\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "</fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"" + wxString::Format("%d", s_header_style + 1) + "\">" + xf + "</cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
        "</styleSheet>";
}

const wxString mmXlsx::sheet_xml(const Sheet& sheet, bool is_first)
{
    const size_t cols = std::max<size_t>(sheet.column_a.size(), 1);
    const wxString range = "A1:" + cell_name(cols - 1, sheet.row_a.size() + 1);

    wxString xml = s_xml_head + "<worksheet xmlns=\"" + s_main_ns + "\">"
        "<dimension ref=\"" + range + "\"/>"
        "<sheetViews><sheetView " + (is_first ? "tabSelected=\"1\" " : "") + "workbookViewId=\"0\">"
        "<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/>"
        "<selection pane=\"bottomLeft\" activeCell=\"A2\" sqref=\"A2\"/>"
        "</sheetView></sheetViews>"
        "<sheetFormatPr defaultRowHeight=\"15\"/>";
    if (!sheet.column_a.empty()) {
        xml += "<cols>";
        for (size_t i = 0; i < sheet.column_a.size(); ++i) {
            const wxString col = wxString::Format("%d", static_cast<int>(i) + 1);
            xml += "<col min=\"" + col + "\" max=\"" + col + "\" width=\"" +
                xml_number(sheet.column_a[i].width) + "\" customWidth=\"1\"/>";
        }
        xml += "</cols>";
    }

    // the header has two lines, because some names are longer than the numbers
    xml += "<sheetData><row r=\"1\" ht=\"32\" customHeight=\"1\">";
    for (size_t i = 0; i < sheet.column_a.size(); ++i)
        xml += text_cell(i, 1, s_header_style, sheet.column_a[i].name);
    xml += "</row>";
    for (size_t i = 0; i < sheet.row_a.size(); ++i) {
        const size_t row = i + 2;
        xml += "<row r=\"" + wxString::Format("%d", static_cast<int>(row)) + "\">";
        for (size_t col = 0; col < sheet.row_a[i].size(); ++col) {
            const Cell& cell = sheet.row_a[i][col];
            if (cell.is_blank)
                continue;
            if (cell.format == TEXT)
                xml += text_cell(col, row, TEXT, cell.text);
            else
                xml += "<c r=\"" + cell_name(col, row) + "\" s=\"" +
                    wxString::Format("%d", static_cast<int>(cell.format)) +
                    "\"><v>" + xml_number(cell.number) + "</v></c>";
        }
        xml += "</row>";
    }
    xml += "</sheetData>";

    if (sheet.has_filter)
        xml += "<autoFilter ref=\"" + range + "\"/>";
    xml += "<pageMargins left=\"0.5\" right=\"0.5\" top=\"0.5\" bottom=\"0.5\" header=\"0.3\" footer=\"0.3\"/>"
        "<pageSetup orientation=\"landscape\"/>"
        // e.g., a bill number is a text, and Excel should not mark it
        "<ignoredErrors><ignoredError sqref=\"" + range + "\" numberStoredAsText=\"1\"/></ignoredErrors>"
        "</worksheet>";
    return xml;
}

// Excel does not allow some characters, long names, or two sheets with one name.
std::vector<wxString> mmXlsx::sheet_names() const
{
    std::vector<wxString> name_a;
    for (const Sheet& sheet : m_sheet_a) {
        wxString name = sheet.name;
        for (const char* c : { "[", "]", ":", "*", "?", "/", "\\", "'" })
            name.Replace(c, " ");
        name = name.Left(31).Trim().Trim(false);
        const bool is_used = std::any_of(name_a.begin(), name_a.end(),
            [&name](const wxString& other) { return other.IsSameAs(name, false); }
        );
        if (name.empty() || is_used)
            name = wxString::Format("Sheet%d", static_cast<int>(name_a.size()) + 1);
        name_a.push_back(name);
    }
    return name_a;
}

// -- cells

mmXlsx::Cell mmXlsx::text(const wxString& value)
{
    Cell cell;
    cell.text     = value;
    cell.is_blank = value.empty();
    return cell;
}

mmXlsx::Cell mmXlsx::number(FORMAT format, double value, bool is_known)
{
    Cell cell;
    cell.format   = format;
    cell.number   = value;
    cell.is_blank = !is_known || !std::isfinite(value);
    return cell;
}

mmXlsx::Cell mmXlsx::date(const wxString& iso_date)
{
    const double value = date_number(iso_date);
    return number(DATE, value, value > 0);
}

// -- the file

static bool add_part(wxZipOutputStream& zip, const wxString& name, const wxString& xml)
{
    // the zip stream owns the entry
    wxZipEntry* entry = new wxZipEntry();
    entry->SetName(name, wxPATH_UNIX);
    if (!zip.PutNextEntry(entry))
        return false;
    const std::string buffer = xml.utf8_string();
    zip.Write(buffer.data(), buffer.length());
    return zip.IsOk() && zip.LastWrite() == buffer.length() && zip.CloseEntry();
}

bool mmXlsx::save(const wxString& path) const
{
    if (m_sheet_a.empty())
        return false;

    const wxString part_type = "application/vnd.openxmlformats-officedocument.spreadsheetml.";
    wxString types = s_xml_head + "<Types xmlns=\"" + s_package_ns + "content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"" + part_type + "sheet.main+xml\"/>";
    wxString rels = s_xml_head + "<Relationships xmlns=\"" + s_package_ns + "relationships\">";
    wxString book = s_xml_head + "<workbook xmlns=\"" + s_main_ns + "\" xmlns:r=\"" + s_doc_ns + "\">"
        "<bookViews><workbookView xWindow=\"0\" yWindow=\"0\" windowWidth=\"24000\" windowHeight=\"12000\"/></bookViews>"
        "<sheets>";
    const std::vector<wxString> name_a = sheet_names();
    for (size_t i = 0; i < m_sheet_a.size(); ++i) {
        const wxString id = wxString::Format("%d", static_cast<int>(i) + 1);
        types += "<Override PartName=\"/xl/worksheets/sheet" + id + ".xml\" ContentType=\"" +
            part_type + "worksheet+xml\"/>";
        rels += "<Relationship Id=\"rId" + id + "\" Type=\"" + s_doc_ns +
            "/worksheet\" Target=\"worksheets/sheet" + id + ".xml\"/>";
        book += "<sheet name=\"" + xml_text(name_a[i]) + "\" sheetId=\"" + id +
            "\" r:id=\"rId" + id + "\"/>";
    }
    types += "<Override PartName=\"/xl/styles.xml\" ContentType=\"" + part_type + "styles+xml\"/></Types>";
    rels += "<Relationship Id=\"rId" + wxString::Format("%d", static_cast<int>(m_sheet_a.size()) + 1) +
        "\" Type=\"" + s_doc_ns + "/styles\" Target=\"styles.xml\"/></Relationships>";
    book += "</sheets></workbook>";
    const wxString root_rels = s_xml_head + "<Relationships xmlns=\"" + s_package_ns + "relationships\">"
        "<Relationship Id=\"rId1\" Type=\"" + s_doc_ns + "/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    // the caller shows one message, and not those of the system
    wxLogNull no_log;
    wxMemoryOutputStream memory;
    {
        wxZipOutputStream zip(memory);
        bool ok = add_part(zip, "[Content_Types].xml", types) &&
            add_part(zip, "_rels/.rels", root_rels) &&
            add_part(zip, "xl/workbook.xml", book) &&
            add_part(zip, "xl/_rels/workbook.xml.rels", rels) &&
            add_part(zip, "xl/styles.xml", styles_xml());
        for (size_t i = 0; ok && i < m_sheet_a.size(); ++i)
            ok = add_part(zip,
                wxString::Format("xl/worksheets/sheet%d.xml", static_cast<int>(i) + 1),
                sheet_xml(m_sheet_a[i], i == 0)
            );
        if (!zip.Close() || !ok)
            return false;
    }

    const size_t size = memory.GetSize();
    std::vector<char> data_a(size);
    if (size == 0 || memory.CopyTo(data_a.data(), size) != size)
        return false;
    // it is written beside the old file, which is then replaced
    wxTempFile file;
    if (!file.Open(path))
        return false;
    if (!file.Write(data_a.data(), size) || !file.Commit()) {
        file.Discard();
        return false;
    }
    return true;
}
