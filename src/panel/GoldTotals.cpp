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

#include "GoldTotals.h"
#include <algorithm>

GoldTotals::GoldTotals(wxWindow* win, size_t pairs) :
    w_sizer(new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES))
{
    // all are created now, to get the colours of the theme with the window
    for (size_t i = 0; i < pairs; ++i) {
        Pair pair;
        pair.w_label = new wxStaticText(win, wxID_STATIC, "");
        pair.w_value = new wxStaticText(win, wxID_STATIC, "");
        pair.w_value->SetFont(win->GetFont().Bold());

        wxBoxSizer* pair_sizer = new wxBoxSizer(wxHORIZONTAL);
        pair_sizer->Add(pair.w_label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, win->FromDIP(5));
        pair_sizer->Add(pair.w_value, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, win->FromDIP(24));
        w_sizer->Add(pair_sizer, 0, wxBOTTOM, win->FromDIP(4));
        m_pair_a.push_back(pair);
    }
}

void GoldTotals::show(const std::vector<Item>& item_a)
{
    w_sizer->ShowItems(true);
    for (size_t i = 0; i < m_pair_a.size(); ++i) {
        const bool is_used = i < item_a.size();
        m_pair_a[i].w_label->SetLabelText(is_used ? item_a[i].first + ":" : wxString(""));
        m_pair_a[i].w_value->SetLabelText(is_used ? item_a[i].second : wxString(""));
        m_pair_a[i].w_label->Show(is_used);
        m_pair_a[i].w_value->Show(is_used);
    }
}

void GoldTotals::setToolTip(const wxString& text)
{
    for (const Pair& pair : m_pair_a) {
        for (wxStaticText* w_text : { pair.w_label, pair.w_value }) {
            if (text.empty())
                w_text->UnsetToolTip();
            else
                w_text->SetToolTip(text);
        }
    }
}

// The window may be narrower than the lines: the grid is filled again for the
// width that there is, so the lines must not set the least width of the window.
class LinesSizer : public wxFlexGridSizer
{
public:
    explicit LinesSizer(int vgap) : wxFlexGridSizer(2, vgap, 0) {}

    wxSize CalcMin() override
    {
        return wxSize(1, wxFlexGridSizer::CalcMin().y);
    }
};

GoldTotalsGrid::GoldTotalsGrid(wxWindow* win, int margin, size_t pairs) :
    w_win(win),
    m_margin(margin),
    w_sizer(new LinesSizer(win->FromDIP(4)))
{
    // all are created now, to get the colours of the theme with the window
    for (size_t i = 0; i < pairs; ++i) {
        Pair pair;
        pair.w_label = new wxStaticText(win, wxID_STATIC, "");
        pair.w_value = new wxStaticText(win, wxID_STATIC, "");
        pair.w_value->SetFont(win->GetFont().Bold());
        pair.w_label->Hide();
        pair.w_value->Hide();
        m_pair_a.push_back(pair);
    }

    // before the window does its layout
    win->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        const size_t columns = fittingColumns();
        if (columns != m_columns)
            fill(columns);
    });
}

void GoldTotalsGrid::show(const std::vector<std::vector<Item>>& line_a)
{
    m_line_a.clear();
    size_t i = 0;
    for (const std::vector<Item>& item_a : line_a) {
        size_t count = 0;
        for (const Item& item : item_a) {
            if (i >= m_pair_a.size())
                break;
            m_pair_a[i].w_label->SetLabelText(item.first + ":");
            m_pair_a[i].w_value->SetLabelText(item.second);
            ++i;
            ++count;
        }
        if (count > 0)
            m_line_a.push_back(count);
    }
    for (size_t j = 0; j < m_pair_a.size(); ++j) {
        m_pair_a[j].w_label->Show(j < i);
        m_pair_a[j].w_value->Show(j < i);
    }
    fill(fittingColumns());
}

void GoldTotalsGrid::setToolTip(const wxString& text)
{
    for (const Pair& pair : m_pair_a) {
        for (wxStaticText* w_text : { pair.w_label, pair.w_value }) {
            if (text.empty())
                w_text->UnsetToolTip();
            else
                w_text->SetToolTip(text);
        }
    }
}

// The width of all lines with this number of totals beside each other.
int GoldTotalsGrid::neededWidth(size_t columns) const
{
    std::vector<int> label_a(columns, 0), value_a(columns, 0);
    size_t i = 0;
    for (size_t count : m_line_a) {
        for (size_t j = 0; j < count; ++j, ++i) {
            const size_t column = j % columns;
            label_a[column] = std::max(label_a[column], m_pair_a[i].w_label->GetBestSize().x);
            value_a[column] = std::max(value_a[column], m_pair_a[i].w_value->GetBestSize().x);
        }
    }
    int width = 0;
    for (size_t column = 0; column < columns; ++column)
        width += label_a[column] + value_a[column] + w_win->FromDIP(5 + 18);
    return width;
}

size_t GoldTotalsGrid::fittingColumns() const
{
    const int width = w_win->GetClientSize().x - m_margin;
    // not 4 or 5: only one or two totals would be left for the next line
    if (neededWidth(6) <= width)
        return 6;
    return neededWidth(3) <= width ? 3 : 2;
}

void GoldTotalsGrid::fill(size_t columns)
{
    m_columns = columns;
    // the controls are only taken out of the sizer
    w_sizer->Clear(false);
    w_sizer->SetCols(static_cast<int>(columns * 2));

    size_t i = 0;
    for (size_t count : m_line_a) {
        for (size_t j = 0; j < count; ++j, ++i) {
            w_sizer->Add(m_pair_a[i].w_label, 0,
                wxALIGN_CENTER_VERTICAL | wxRIGHT, w_win->FromDIP(5)
            );
            w_sizer->Add(m_pair_a[i].w_value, 0,
                wxALIGN_CENTER_VERTICAL | wxRIGHT, w_win->FromDIP(18)
            );
        }
        // the next line starts in the first column
        for (size_t j = count; j % columns != 0; ++j) {
            w_sizer->Add(0, 0);
            w_sizer->Add(0, 0);
        }
    }
}

void set_button_label(wxButton* btn, const wxString& label)
{
    btn->SetLabelText(label);
    btn->SetMinSize(wxDefaultSize);
    btn->InvalidateBestSize();
    btn->SetMinSize(btn->GetBestSize());
}
