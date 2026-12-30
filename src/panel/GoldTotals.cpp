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

// the most that a page shows
static const size_t s_pairs = 18;

GoldTotals::GoldTotals(wxWindow* win) :
    w_sizer(new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES))
{
    // all are created now, to get the colours of the theme with the window
    for (size_t i = 0; i < s_pairs; ++i) {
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

void set_button_label(wxButton* btn, const wxString& label)
{
    btn->SetLabelText(label);
    btn->SetMinSize(wxDefaultSize);
    btn->InvalidateBestSize();
    btn->SetMinSize(btn->GetBestSize());
}
