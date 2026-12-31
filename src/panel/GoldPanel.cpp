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

#include "GoldPanel.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <wx/bmpbndl.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/image.h>
#include <wx/msgdlg.h>
#include <wx/srchctrl.h>
#include <wx/utils.h>
#include <wx/wrapsizer.h>

#include "base/_constants.h"
#include "util/_util.h"
#include "util/mmAttachment.h"
#include "util/mmImage.h"
#include "util/mmSplitterWindow.h"
#include "app/mmFrame.h"
#include "dialog/AttachmentDialog.h"
#include "model/AssetModel.h"
#include "model/AttachmentModel.h"
#include "model/Gold.h"
#include "model/GoldPlan.h"
#include "model/PrefModel.h"
#include "report/GoldExport.h"
#include "report/GoldReport.h"
#include "manager/DateRangeManager.h"
#include "JournalPanel.h"

static const double s_cent = 0.005;

GoldFilter& GoldPanel::filter()
{
    static GoldFilter s_filter;
    return s_filter;
}

static wxString money(double value)
{
    return CurrencyModel::instance().toCurrency(value);
}

static wxString grams(double value)
{
    // nothing is shown for no weight
    return (std::abs(value) < 0.00005)
        ? wxString("")
        : wxString(CurrencyModel::instance().toString(value, nullptr, 3) + " g");
}

static wxString show_date(const mmDate& date)
{
    return mmGetDateForDisplay(date.isoDate());
}

// dates are sorted by this number, e.g., 20261231
static double date_number(const mmDate& date)
{
    wxString digits = date.isoDate();
    digits.Replace("-", "");
    double number = 0.0;
    digits.ToCDouble(&number);
    return number;
}

// A picture of the theme, a little smaller, in the middle of its usual place. The
// size of the place does not change, and so the rows are as high as elsewhere.
class SmallerImage : public wxBitmapBundleImpl
{
private:
    const wxBitmapBundle m_bundle;

public:
    explicit SmallerImage(const wxBitmapBundle& bundle) : m_bundle(bundle) {}

    virtual wxSize GetDefaultSize() const override { return m_bundle.GetDefaultSize(); }
    virtual wxSize GetPreferredBitmapSizeAtScale(double scale) const override {
        return m_bundle.GetPreferredBitmapSizeAtScale(scale);
    }
    virtual wxBitmap GetBitmap(const wxSize& size) override;
};

wxBitmap SmallerImage::GetBitmap(const wxSize& size)
{
    // an even space on both sides
    auto small_size = [](int full) {
        const int space = static_cast<int>(std::lround(full * 0.125));
        return std::max(full - 2 * space, 1);
    };
    const wxSize inner(small_size(size.x), small_size(size.y));
    wxImage image = m_bundle.GetBitmap(inner).ConvertToImage();
    if (!image.IsOk())
        return m_bundle.GetBitmap(size);
    if (!image.HasAlpha())
        image.InitAlpha();

    wxImage canvas(size);
    canvas.InitAlpha();
    const int left = (size.x - image.GetWidth()) / 2;
    const int top  = (size.y - image.GetHeight()) / 2;
    for (int y = 0; y < size.y; ++y) {
        for (int x = 0; x < size.x; ++x) {
            const int from_x = x - left, from_y = y - top;
            if (from_x < 0 || from_y < 0 ||
                from_x >= image.GetWidth() || from_y >= image.GetHeight()
            ) {
                canvas.SetAlpha(x, y, wxIMAGE_ALPHA_TRANSPARENT);
                continue;
            }
            canvas.SetRGB(x, y, image.GetRed(from_x, from_y),
                image.GetGreen(from_x, from_y), image.GetBlue(from_x, from_y)
            );
            canvas.SetAlpha(x, y, image.GetAlpha(from_x, from_y));
        }
    }
    return wxBitmap(canvas);
}

static wxBitmapBundle smaller_image(int ref)
{
    return wxBitmapBundle::FromImpl(new SmallerImage(mmImage::bitmapBundle(ref)));
}

const wxString GoldPanel::page_name(int64 page)
{
    if (page == PAGE_PLANS)     return _t("Gold Savings Plans");
    if (page == PAGE_DIGITAL)   return _t("Digital Gold");
    if (page == PAGE_JEWELLERY) return _t("Jewellery");
    if (page == PAGE_GIFTS)     return _t("Gifts Given");
    if (page > 0)               return AccountModel::instance().get_id_name(page);
    return _t("Jewellery & Gold");
}

GoldList::LAYOUT GoldPanel::page_layout(int64 page)
{
    if (page == PAGE_PLANS)     return GoldList::LAYOUT_PLANS;
    if (page == PAGE_DIGITAL)   return GoldList::LAYOUT_DIGITAL;
    if (page == PAGE_JEWELLERY) return GoldList::LAYOUT_JEWELLERY;
    if (page == PAGE_GIFTS)     return GoldList::LAYOUT_GIFTS;
    if (page > 0)               return GoldList::LAYOUT_ENTRIES;
    return GoldList::LAYOUT_ALL;
}

GoldPanel::GoldPanel(mmFrame* frame, wxWindow* parent_win, wxWindowID win_id, int64 page) :
    m_page(page),
    w_frame(frame)
{
    SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
    wxPanel::Create(parent_win, win_id,
        wxDefaultPosition, wxDefaultSize, wxNO_BORDER | wxTAB_TRAVERSAL
    );

    this->windowsFreezeThaw();
    createCommands();
    createControls();
    refreshList();
    this->windowsFreezeThaw();
    GetSizer()->Fit(this);
    GetSizer()->SetSizeHints(this);
    mmThemeAutoColour(this);
    colourLegend();
}

void GoldPanel::createCommands()
{
    const auto action = Command::KIND_ACTION;
    const Command open = { Command::KIND_OPEN, GoldAction::RATE,
        _t("&Open "), _t("Open the selected item"), _t("&Open")
    };
    const Command reports = { Command::KIND_REPORTS, GoldAction::RATE,
        _t("Re&ports"), _t("Summary by type or purity, sold and exchanged items, making charges and tax, gifts given"),
        _tu("Re&ports…")
    };
    const Command paid = { action, GoldAction::PIECE_PAID, _t("Mark as P&aid"),
        _t("Use it if you paid the selected entries before you kept records here. No account changes. You can select many entries with Ctrl or Shift."),
        _tu("Mark as P&aid…")
    };
    const Command to_excel = { Command::KIND_EXPORT, GoldAction::RATE,
        _tu("E&xcel…"),
        _t("Export to Excel: save the jewellery, the gifts given, the payments and a summary in an Excel file"),
        _tu("E&xport to Excel…")
    };
    const Command attachments = { Command::KIND_ATTACHMENTS, GoldAction::RATE,
        "", _t("Open attachments"), _tu("&Organize Attachments…")
    };

    switch (page_layout(m_page)) {
    case GoldList::LAYOUT_ALL:
        m_tip = _t("Gold savings plans, digital gold and jewellery are your own money, so they are added to your total financial worth. Double-click a line to open it.");
        m_command_a = {
            open,
            { action, GoldAction::PLAN_NEW, _t("New &Plan"),
                _t("A jeweller's monthly plan, kept like a recurring deposit"), _tu("New Gold &Plan…") },
            { action, GoldAction::DIGITAL_NEW, _t("New &Digital Gold"),
                _t("Gold that an app or a company keeps for you"), _tu("New &Digital Gold…") },
            { action, GoldAction::PIECE_NEW, _t("New &Jewellery"),
                _t("Jewellery or a coin that you have"), _tu("New &Jewellery…") },
            reports,
        };
        break;
    case GoldList::LAYOUT_PLANS:
        m_tip = _t("A gold savings plan is a jeweller's monthly plan, kept like a recurring deposit. The jeweller's bonus counts only after you add it. If the final value is higher or lower than the balance, add the gain or loss of the whole plan.");
        m_command_a = {
            { action, GoldAction::PLAN_NEW, _t("&New "), _t("New Gold Savings Plan"), _tu("&New Plan…") },
            open,
            { action, GoldAction::PLAN_PAY, _t("&Pay Instalment"),
                _t("Pay the next instalment of the selected plan"), _tu("&Pay Instalment…") },
            { action, GoldAction::PLAN_BONUS, _t("Add &Bonus"),
                _t("Add what the jeweller gives on top of your instalments"), _tu("Add &Bonus…") },
            { action, GoldAction::PLAN_GAIN, _t("&Gain or Loss"),
                _t("Enter the final value that the jeweller gives for the whole plan"), _tu("Add &Gain or Loss…") },
            { action, GoldAction::PLAN_BUY, _t("Buy &Jewellery"),
                _t("Pay for jewellery or a coin with this plan"), _tu("Buy &Jewellery…") },
            { action, GoldAction::PLAN_EDIT, _t("&Edit "), _t("Edit Gold Savings Plan"), _tu("&Edit Plan…") },
        };
        break;
    case GoldList::LAYOUT_JEWELLERY:
        m_tip = _t("Jewellery is valued by the weight and the purity of its gold, silver or platinum, with the rate of that metal, and by the estimated recovery of its diamonds and other stones. If you do not enter the recovery, it is a percentage of their cost, which is set with the metal rates. Making charges, GST and discount are not a part of the value. For a gift that you received, the cost is its value on the day you received it: the bill, or else the metal with the rate of that day and the cost of its stones. What you sold, exchanged or returned stays in the list below the others. What you gave away is in Gifts Given.");
        m_command_a = {
            { action, GoldAction::PIECE_NEW, _t("&New "), _t("New Jewellery"), _tu("&New Jewellery…") },
            { action, GoldAction::PIECE_EDIT, _t("&Edit "), _t("Edit Jewellery"), _tu("&Edit Jewellery…") },
            { action, GoldAction::PIECE_OUT, _t("&Sell, Exchange or Give"),
                _t("Sell the selected item, exchange it for other jewellery, give it away, or return it"), _tu("&Sell, Exchange or Give…") },
            { action, GoldAction::PIECE_DELETE, _t("&Delete "), _t("Delete Jewellery"), _tu("&Delete Jewellery…") },
            attachments,
            { action, GoldAction::LISTS, _t("Manage &Lists"),
                _t("Add, rename or delete jewellery types, shops and persons"), _tu("Manage &Lists…") },
            paid,
            to_excel,
            // it is the last, so that the others do not move when it is shown
            { action, GoldAction::PIECE_OWNED, _t("Undo Sale"),
                _t("The selected item counts as yours again"), _tu("Undo Sale…") },
        };
        break;
    case GoldList::LAYOUT_GIFTS:
        m_tip = _t("Jewellery and coins that you gave to others. What you bought as a gift is an expense. What you gave from your own jewellery is not counted as yours any more. To give something from your jewellery, use Sell, Exchange or Give on the Jewellery page.");
        m_command_a = {
            { action, GoldAction::PIECE_GIVE, _t("&New "),
                _t("Buy jewellery or a coin as a gift for someone"), _tu("&New Gift…") },
            { action, GoldAction::PIECE_EDIT, _t("&Edit "),
                _t("Edit the item, the person, the occasion, the bill and the payments"), _tu("&Edit Gift…") },
            { action, GoldAction::PIECE_DELETE, _t("&Delete "),
                _t("Delete a gift that was bought, with its payments"), _tu("&Delete Gift…") },
            attachments,
            paid,
            reports,
            to_excel,
            // it is the last, so that the others do not move when it is shown
            { action, GoldAction::PIECE_OWNED, _t("Take Back into My Jewellery"),
                _t("Undo this gift. The item was yours before, and it counts as yours again."),
                _tu("&Take Back into My Jewellery…") },
        };
        break;
    default: {
        const bool is_list = (m_page == PAGE_DIGITAL);
        m_tip = _t("Digital gold is kept for you by an app or a company. It is valued with the gold rate and added to your total financial worth.");
        if (is_list) {
            m_command_a.push_back({ action, GoldAction::DIGITAL_NEW,
                _t("&New "), _t("New Digital Gold"), _tu("&New Digital Gold…")
            });
            m_command_a.push_back(open);
        }
        m_command_a.push_back({ action, GoldAction::DIGITAL_BUY,
            _t("&Buy"), _t("Buy Digital Gold"), _tu("&Buy…")
        });
        m_command_a.push_back({ action, GoldAction::DIGITAL_SELL,
            _t("&Sell"), _t("Sell Digital Gold"), _tu("&Sell…")
        });
        m_command_a.push_back({ action, GoldAction::DIGITAL_MINT,
            _t("&Make Jewellery"), _t("Make a coin or jewellery of this gold"),
            _tu("&Make Coin or Jewellery…")
        });
        if (!is_list) {
            m_command_a.push_back({ action, GoldAction::DIGITAL_EDIT,
                _t("&Edit "), _t("Edit the selected entry"), _tu("&Edit Entry…")
            });
            m_command_a.push_back({ action, GoldAction::DIGITAL_DELETE,
                _t("&Delete "), _t("Delete the selected entry"), _tu("&Delete Entry…")
            });
        }
    }
    }
}

void GoldPanel::createControls()
{
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);
    this->SetSizer(main_sizer);

    // Header: the title, the gold rate and the totals have the same left edge
    // and the same space between them. On the jewellery page, the filters are in
    // the place of the gold rate, which is at the bottom.
    const int gap = FromDIP(10);
    const wxSizerFlags flags = wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, gap);
    w_title = new wxStaticText(this, wxID_STATIC, "");
    w_title->SetFont(this->GetFont().Larger().Bold());
    main_sizer->Add(w_title, flags);

    w_rate_btn = new wxButton(this, wxID_ANY, _t("Gold Rate"));
    w_rate_btn->SetBitmap(mmImage::bitmapBundle(mmImage::png::CURRATES, mmImage::bitmapButtonSize));
    w_rate_btn->SetBitmapMargins(FromDIP(6), FromDIP(2));
    mmToolTip(w_rate_btn,
        _t("Today's rates for 1 gram of the pure metal. Jewellery and digital gold are valued with them. Click to change the rate of gold, silver or platinum.")
    );
    w_rate_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        w_frame->runGoldAction(GoldAction::RATE, -1);
    });
    if (m_page == PAGE_JEWELLERY) {
        // The legend is on the right of the filters. They go on the next line if
        // it is too narrow.
        wxWrapSizer* filter_sizer = new wxWrapSizer(wxHORIZONTAL,
            wxREMOVE_LEADING_SPACES | wxEXTEND_LAST_ON_EACH_LINE
        );
        addFilters(filter_sizer);
        addLegend(filter_sizer);
        main_sizer->Add(filter_sizer, wxSizerFlags(flags).Expand());

        m_totals_grid = std::make_unique<GoldTotalsGrid>(this, 2 * gap);
        main_sizer->Add(m_totals_grid->sizer(), wxSizerFlags(flags).Expand());
        main_sizer->AddSpacer(FromDIP(10));
    }
    else {
        main_sizer->Add(w_rate_btn, flags);
        m_totals = std::make_unique<GoldTotals>(this);
        main_sizer->Add(m_totals->sizer(), wxSizerFlags(flags).Expand());
        main_sizer->AddSpacer(FromDIP(6));
    }

    // List. On the pages with items, what is below it takes only the height that
    // it needs. The others have details with several lines.
    mmSplitterWindow* splitter = nullptr;
    if (!isItemPage())
        splitter = new mmSplitterWindow(this, wxID_ANY,
            wxDefaultPosition, FromDIP(wxSize(200, 280)),
            wxSP_3DBORDER | wxSP_3DSASH | wxNO_BORDER,
            mmImage::themeMetaColour(mmImage::COLOR_LISTPANEL)
        );
    wxWindow* list_parent = splitter ? static_cast<wxWindow*>(splitter) : this;
    w_list = new GoldList(this, list_parent, page_layout(m_page));
    if (w_legend)
        fillLegend();

    // in the order of GoldList::ICON
    wxVector<wxBitmapBundle> images;
    images.push_back(smaller_image(mmImage::png::TERM_NORMAL));
    images.push_back(smaller_image(mmImage::png::ACC_COINS));
    images.push_back(smaller_image(mmImage::png::JEWELLERY));
    images.push_back(smaller_image(mmImage::png::ACCOUNT_CLOSED));
    images.push_back(mmImage::bitmapBundle(mmImage::png::UPARROW));
    images.push_back(mmImage::bitmapBundle(mmImage::png::DOWNARROW));
    w_list->SetSmallImages(images);

    // Buttons and details
    wxBoxSizer* bottom_sizer = main_sizer;
    if (splitter) {
        w_bottom = new wxPanel(splitter, wxID_ANY,
            wxDefaultPosition, wxDefaultSize, wxNO_BORDER | wxTAB_TRAVERSAL
        );
        splitter->SplitHorizontally(w_list, w_bottom);
        // the details may have several lines
        splitter->SetMinimumPaneSize(FromDIP(130));
        splitter->SetSashGravity(1.0);
        main_sizer->Add(splitter, g_flagsExpandBorder1);

        bottom_sizer = new wxBoxSizer(wxVERTICAL);
        w_bottom->SetSizer(bottom_sizer);
    }
    else {
        w_bottom = this;
        // not the width of all its columns
        w_list->SetMinSize(FromDIP(wxSize(200, 100)));
        main_sizer->Add(w_list, g_flagsExpandBorder1);
    }
    // on a narrow window, the buttons go on two lines
    // the last one on a line is extended, so that the rates are at the right end
    const bool has_rates = (m_page == PAGE_JEWELLERY);
    wxWrapSizer* button_sizer = new wxWrapSizer(wxHORIZONTAL, has_rates
        ? wxREMOVE_LEADING_SPACES | wxEXTEND_LAST_ON_EACH_LINE
        : wxREMOVE_LEADING_SPACES
    );
    bottom_sizer->Add(button_sizer, wxSizerFlags(g_flagsExpandBorder1).Proportion(0));
    // each has a sizer of its own then, or else the button itself gets wider
    auto place = [button_sizer, has_rates]() -> wxSizer* {
        if (!has_rates)
            return button_sizer;
        wxBoxSizer* sizer = new wxBoxSizer(wxHORIZONTAL);
        button_sizer->Add(sizer, wxSizerFlags().CentreVertical());
        return sizer;
    };

    int btn_height = -1;
    for (size_t i = 0; i < m_command_a.size(); ++i) {
        const bool is_action = (m_command_a[i].kind == Command::KIND_ACTION);
        // the button that is not always there is the last one
        if (isItemPage() && is_action && m_command_a[i].action == GoldAction::PIECE_OWNED)
            addSearch(w_bottom, place(), btn_height);
        const bool is_attachments = (m_command_a[i].kind == Command::KIND_ATTACHMENTS);
        wxButton* btn = is_attachments
            ? new wxBitmapButton(w_bottom, wxID_ANY,
                mmImage::bitmapBundle(mmImage::png::CLIP, mmImage::bitmapButtonSize),
                wxDefaultPosition, wxSize(FromDIP(30), btn_height)
            )
            : new wxButton(w_bottom, wxID_ANY, m_command_a[i].button);
        mmToolTip(btn, m_command_a[i].tip);
        btn->Bind(wxEVT_BUTTON, [this, i, is_attachments](wxCommandEvent&) {
            if (is_attachments)
                openAttachments(true);
            else
                runCommand(m_command_a[i]);
        });
        place()->Add(btn, 0, wxRIGHT, 5);
        btn_height = btn->GetSize().GetHeight();
        m_command_a[i].btn = btn;
    }
    if (has_rates) {
        wxBoxSizer* right_sizer = new wxBoxSizer(wxHORIZONTAL);
        right_sizer->AddStretchSpacer();
        right_sizer->Add(w_rate_btn, wxSizerFlags().CentreVertical().Border(wxRIGHT, 5));
        button_sizer->Add(right_sizer, wxSizerFlags().CentreVertical());
        w_rate_btn->MoveAfterInTabOrder(m_command_a.back().btn);
    }

    if (isItemPage()) {
        // one line, also if it is blank; the explanation is with the title
        mmToolTip(w_title, m_tip);
        w_info = new wxStaticText(this, wxID_STATIC, "",
            wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END
        );
        w_info->SetMinSize(wxSize(FromDIP(200), w_info->GetCharHeight()));
        // half a row of space above the line, and a whole row below it
        const int row_height = w_info->GetCharHeight();
        bottom_sizer->AddSpacer(row_height / 2);
        bottom_sizer->Add(w_info, wxSizerFlags().Expand().Border(wxALL, FromDIP(3)));
        bottom_sizer->AddSpacer(row_height);
        return;
    }

    // Infobar
    w_info = new wxStaticText(w_bottom, wxID_STATIC, "",
        wxDefaultPosition, wxSize(200, -1), wxTE_MULTILINE | wxTE_WORDWRAP
    );
    bottom_sizer->Add(w_info, g_flagsExpandBorder1);
}

void GoldPanel::addLegend(wxSizer* sizer)
{
    w_legend = new wxPanel(this, wxID_STATIC);
    w_legend->SetSizer(new wxBoxSizer(wxHORIZONTAL));
    mmToolTip(w_legend, _t("What the colours in the list mean. A line through a row: the item is not in stock any more."));

    wxBoxSizer* right_sizer = new wxBoxSizer(wxHORIZONTAL);
    right_sizer->AddStretchSpacer();
    right_sizer->Add(w_legend, wxSizerFlags().CentreVertical());
    sizer->Add(right_sizer, wxSizerFlags().CentreVertical());
}

void GoldPanel::fillLegend()
{
    const wxFont font = GetFont().Smaller();
    for (const GoldList::Look& look : w_list->looks()) {
        wxStaticText* w_text = new wxStaticText(w_legend, wxID_STATIC, look.name);
        w_text->SetFont(look.has_line ? font.Strikethrough() : font);
        w_text->SetToolTip(w_legend->GetToolTipText());
        w_legend->GetSizer()->Add(w_text,
            wxSizerFlags().CentreVertical().Border(wxALL, FromDIP(5))
        );
    }
}

// After the theme is applied: the same colours as in the list.
void GoldPanel::colourLegend()
{
    if (!w_legend)
        return;
    const wxColour background = w_list->rowBackground();
    w_legend->SetBackgroundColour(background);
    const std::vector<GoldList::Look> look_a = w_list->looks();
    size_t i = 0;
    for (wxWindow* w_text : w_legend->GetChildren()) {
        if (i >= look_a.size())
            break;
        w_text->SetBackgroundColour(background);
        w_text->SetForegroundColour(look_a[i++].colour);
    }
}

// The same controls as above the transactions of a bank account. Each is on its
// own in the sizer, to go on the next line if the window is narrow.
void GoldPanel::addFilters(wxSizer* sizer)
{
    const wxSizerFlags flags = wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(5));

    wxBoxSizer* date_sizer = new wxBoxSizer(wxHORIZONTAL);
    w_date_btn = new wxButton(this, wxID_ANY);
    mmToolTip(w_date_btn,
        _t("Show only what was bought in this time. For a gift, it is the day you received it.")
    );
    w_date_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showDateMenu(); });
    date_sizer->Add(w_date_btn, wxSizerFlags().CentreVertical());
    sizer->Add(date_sizer, flags);

    wxBoxSizer* picker_sizer = new wxBoxSizer(wxHORIZONTAL);
    w_start_date = new wxDatePickerCtrl(this, wxID_ANY,
        wxDefaultDateTime, wxDefaultPosition, wxDefaultSize,
        wxDP_DROPDOWN | wxDP_ALLOWNONE
    );
    w_start_date->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent&) { onDatePicked(true); });
    picker_sizer->Add(w_start_date, flags);
    w_end_date = new wxDatePickerCtrl(this, wxID_ANY,
        wxDefaultDateTime, wxDefaultPosition, wxDefaultSize,
        wxDP_DROPDOWN | wxDP_ALLOWNONE
    );
    w_end_date->Bind(wxEVT_DATE_CHANGED, [this](wxDateEvent&) { onDatePicked(false); });
    picker_sizer->Add(w_end_date, flags);
    sizer->Add(picker_sizer, wxSizerFlags().CentreVertical());

    w_sort_text = new wxStaticText(this, wxID_STATIC, "");
    sizer->Add(w_sort_text, wxSizerFlags().CentreVertical().Border(wxLEFT | wxRIGHT, FromDIP(8)));

    wxBoxSizer* filter_sizer = new wxBoxSizer(wxHORIZONTAL);
    w_filter_btn = new wxButton(this, wxID_ANY, _tu("Filter…"));
    w_filter_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { openFilter(); });
    filter_sizer->Add(w_filter_btn, flags);
    w_clear_btn = new wxBitmapButton(this, wxID_ANY,
        mmImage::bitmapBundle(mmImage::png::CLEAR, mmImage::bitmapButtonSize)
    );
    mmToolTip(w_clear_btn, _t("Switch all filters off, also the date range"));
    w_clear_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        filter() = GoldFilter();
        refreshList();
    });
    filter_sizer->Add(w_clear_btn, flags);
    sizer->Add(filter_sizer, wxSizerFlags().CentreVertical());

    w_filter_info = new wxStaticText(this, wxID_STATIC, "");
    w_filter_info->SetFont(GetFont().Bold());
    w_filter_info->Hide();
    sizer->Add(w_filter_info, wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(10)));
}

// The date ranges are those of the bank accounts.
void GoldPanel::showDateMenu()
{
    std::vector<mmDateRange2::Range> range_a;
    int range_m = 0;
    JournalPanel::loadDateRanges(&range_a, &range_m);

    const int count = static_cast<int>(range_a.size());
    const int edit_id = count + 1;
    wxMenu menu;
    for (int i = 0; i < range_m && i < count; ++i)
        menu.Append(i + 1, range_a[i].getName());
    if (range_m < count) {
        menu.AppendSeparator();
        wxMenu* more_menu = new wxMenu;
        for (int i = range_m; i < count; ++i)
            more_menu->Append(i + 1, range_a[i].getName());
        menu.AppendSubMenu(more_menu, _tu("More date ranges…"));
    }
    menu.AppendSeparator();
    menu.Append(edit_id, _tu("Edit date ranges…"));

    const int id = w_date_btn->GetPopupMenuSelectionFromUser(menu,
        wxPoint(0, w_date_btn->GetSize().GetHeight())
    );
    if (id >= 1 && id <= count)
        filter().set_range(range_a[id - 1]);
    else if (id == edit_id) {
        DateRangeManager dlg(this, DateRangeManager::TYPE_ID_CHECKING);
        if (dlg.ShowModal() != wxID_OK)
            return;
        if (filter().has_date && !filter().is_custom) {
            // the range may have been changed or deleted
            const wxString name = filter().range.getName();
            filter().has_date = false;
            JournalPanel::loadDateRanges(&range_a, &range_m);
            for (const mmDateRange2::Range& range : range_a) {
                if (range.getName() == name) {
                    filter().set_range(range);
                    break;
                }
            }
        }
    }
    else
        return;
    refreshList();
}

void GoldPanel::onDatePicked(bool is_start)
{
    wxDateTime start = w_start_date->GetValue();
    wxDateTime end   = w_end_date->GetValue();
    if (start.IsValid() && end.IsValid() && start.IsLaterThan(end)) {
        if (is_start)
            end = start;
        else
            start = end;
    }
    filter().set_dates(mmDateN(start), mmDateN(end));
    refreshList();
}

void GoldPanel::openFilter()
{
    std::vector<mmDateRange2::Range> range_a;
    int range_m = 0;
    JournalPanel::loadDateRanges(&range_a, &range_m);
    GoldFilterDialog dlg(this, filter(), range_a);
    if (dlg.ShowModal() != wxID_OK)
        return;
    filter() = dlg.filter();
    refreshList();
}

void GoldPanel::updateFilters()
{
    if (m_page != PAGE_JEWELLERY)
        return;
    const GoldFilter& f = filter();
    auto set_button = [](wxButton* btn, const wxString& label, bool is_on, int width) {
        btn->SetBitmap(mmImage::bitmapBundle(
            is_on ? mmImage::png::TRANSFILTER_ACTIVE : mmImage::png::TRANSFILTER,
            mmImage::bitmapButtonSize
        ));
        set_button_label(btn, label);
        const wxSize size = btn->GetMinSize();
        btn->SetMinSize(wxSize(
            std::max(size.x, width + PrefModel::instance().getIconSize() * 2), size.y
        ));
    };
    // the same widths as above the transactions
    set_button(w_date_btn,
        !f.has_date ? wxString(_t("All")) :
        f.is_custom ? wxString(_t("Date range")) : wxString(f.range.getName()),
        f.has_date, 200
    );
    set_button(w_filter_btn, _tu("Filter…"), f.is_on(), 150);

    // What is right is not touched: the user may be typing in it.
    auto set_date = [](wxDatePickerCtrl* w_date, mmDateN date_n) {
        if (mmDateN(w_date->GetValue()) != date_n)
            w_date->SetValue(date_n.dateTimeN());
    };
    set_date(w_start_date, f.has_date ? f.start_n : mmDateN());
    set_date(w_end_date, f.has_date ? f.end_n : mmDateN());

    w_clear_btn->Enable(f.is_on());
    if (f.is_on())
        mmToolTip(w_filter_btn, f.text());
    else
        w_filter_btn->UnsetToolTip();

    wxString info = wxString::Format(_t("Filter on: %d of %d entries shown"),
        static_cast<int>(m_row_a.size()), m_entry_count
    );
    // or else the zeros in the header are not clear
    if (f.has_status && f.status == GoldFilter::STATUS_GONE)
        info += " " + _t("(the items, amounts and weights at the top are only of what is in stock)");
    w_filter_info->SetLabelText(info);
    w_filter_info->Show(f.is_on());
}

void GoldPanel::updateSortText()
{
    if (!w_sort_text || w_list->m_sort_col_id.empty())
        return;
    w_sort_text->SetLabelText(wxString::Format("%s:  %s %s",
        _t("Sorted by"),
        w_list->getColHeader(w_list->getSortColId(), true),
        w_list->getSortAsc() ? L"\u25B2" : L"\u25BC"
    ));
}

void GoldPanel::addSearch(wxWindow* win, wxSizer* sizer, int height)
{
    const wxSizerFlags flags = wxSizerFlags().CentreVertical().Border(wxRIGHT, 5);
    wxSearchCtrl* search = new wxSearchCtrl(win, wxID_ANY, wxEmptyString,
        wxDefaultPosition, wxSize(FromDIP(150), height), wxTE_NOHIDESEL
    );
    search->SetDescriptiveText(_t("Search"));
    mmToolTip(search,
        _t("Enter any text and press Enter to find the next item with it. The name, type, shop, bill number, persons and notes are searched.") + "\n\n" +
        _tu("Tip: Wildcard characters such as the question mark (?) and the asterisk (*) can be used in search criteria.") + "\n" +
        _tu("The question mark (?) is used to match a single character, for example \"s?t\" finds both \"sat\" and \"set\".") + "\n" +
        _tu("The asterisk (*) is used to match any number of characters, for example \"s*d\" finds both \"sad\" and \"started\".")
    );
    search->Bind(wxEVT_SEARCH, [this, search](wxCommandEvent&) {
        searchText(search->GetValue());
    });
    sizer->Add(search, flags);
}

void GoldPanel::showPage(int64 page)
{
    if (page != m_page) {
        m_page = page;
        w_list->selectRow(-1);
    }
    refreshList();
}

void GoldPanel::refreshList()
{
    const std::vector<int64> select_id_a = selectedIds();

    m_row_a.clear();
    m_worth_text = "";
    if (m_page == PAGE_JEWELLERY)
        filter().refresh_dates();
    if (m_page == PAGE_ALL)            loadAll();
    else if (m_page == PAGE_PLANS)     loadPlans();
    else if (m_page == PAGE_DIGITAL)   loadDigital();
    else if (m_page == PAGE_JEWELLERY) loadJewellery();
    else if (m_page == PAGE_GIFTS)     loadGifts();
    else                               loadEntries();
    sortList();
    updateFilters();
    updateSortText();

    w_title->SetLabelText(page_name(m_page));
    const double rate = GoldRate::today();
    wxString rate_text = (rate > 0)
        ? wxString::Format(_t("24K Gold: %s / g"), money(rate))
        : wxString(_t("Set Gold Rate"));
    // the others only if they are used
    for (Metal::ID metal : { Metal::SILVER, Metal::PLATINUM }) {
        const double metal_rate = hasPieces() ? GoldRate::today(metal) : 0.0;
        if (metal_rate > 0)
            rate_text += wxString::Format("   |   %s: %s / g", Metal::name(metal), money(metal_rate));
        else if (hasPieces() && GoldPiece::has_metal(metal))
            rate_text += wxString::Format("   |   %s: %s", Metal::name(metal), _t("No rate yet"));
    }
    set_button_label(w_rate_btn, rate_text);
    if (m_totals_grid)
        m_totals_grid->setToolTip(m_worth_text);
    else
        m_totals->setToolTip(m_worth_text);
    w_list->doRefreshItems(select_id_a);
    this->Layout();
}


// The three parts, with their totals.
void GoldPanel::loadAll()
{
    double total_in = 0.0, total_value = 0.0, total_gain = 0.0;
    auto add = [&](int64 id, int count, double put_in, double value, double gain) {
        const int icon = (id == PAGE_PLANS) ? GoldList::ICON_PLAN :
            (id == PAGE_DIGITAL) ? GoldList::ICON_DIGITAL : GoldList::ICON_JEWELLERY;
        m_row_a.push_back({ id, icon, false, {
            { page_name(id) },
            { wxString::Format("%d", count), static_cast<double>(count) },
            { money(put_in), put_in }, { money(value), value },
            { money(gain), gain }
        }, "" });
        total_in    += put_in;
        total_value += value;
        total_gain  += gain;
    };

    int count = 0;
    double put_in = 0.0, value = 0.0, gain = 0.0;
    for (const GoldPlan& plan : GoldPlan::find_all()) {
        if (plan.account_n()->is_closed())
            continue;
        const GoldPlan::State s = plan.state();
        ++count;
        // used money is not in the plan any more
        put_in += s.put_in();
        value  += s.balance;
    }
    add(PAGE_PLANS, count, put_in, value, value - put_in);

    count = 0; put_in = 0.0; value = 0.0;
    for (const DigitalGold& gold : DigitalGold::find_all()) {
        if (gold.account_n()->is_closed())
            continue;
        ++count;
        const DigitalGold::Held held = gold.held();
        put_in += held.cost;
        value  += held.value;
    }
    add(PAGE_DIGITAL, count, put_in, value, value - put_in);

    count = 0; put_in = 0.0; value = 0.0; gain = 0.0;
    int given_count = 0;
    double given_left = 0.0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        const GoldPiece::Figures f = piece.figures(asset_d);
        if (piece.is_given()) {
            given_count += piece.m_qty;
            given_left += f.left;
            continue;
        }
        // What a shop still owes for an item that it has, and what is still to
        // be paid, are in the value. They are neither a gain nor a loss.
        const double net_value = (piece.is_out() ? f.melted_left : f.value) - f.left;
        value += net_value;
        if (piece.is_out()) {
            put_in += net_value;
            continue;
        }
        count += piece.m_qty;
        // for a gift, its value when it was received
        put_in += f.full_cost - f.left;
        gain   += f.gain;
    }
    add(PAGE_JEWELLERY, count, put_in, value, gain);
    // only what is still to be paid counts
    if (given_count > 0)
        add(PAGE_GIFTS, given_count, 0.0 - given_left, 0.0 - given_left, 0.0);

    m_totals->show({
        { _t("Value Today"), money(total_value) },
        { _t("Put In"), money(total_in) },
        { _t("Gain/Loss"), money(total_gain) }
    });
}

void GoldPanel::loadPlans()
{
    const mmDate today = mmDate::today();
    double total = 0.0, total_in = 0.0, total_profit = 0.0;
    for (const GoldPlan& plan : GoldPlan::find_all()) {
        const AccountData account_d = *plan.account_n();
        const GoldPlan::State s = plan.state();
        const bool is_closed = account_d.is_closed();
        auto cash = [&account_d](double value) -> Cell {
            return { AccountModel::instance().value_number_currency(account_d, value), value };
        };

        wxString status;
        if (is_closed)
            status = _t("Closed");
        else if (!s.complete)
            status = (s.next_due < today) ? _t("Instalment Overdue") : _t("Running");
        else if (s.bonus_in + s_cent < plan.m_bonus)
            status = _t("Bonus to Be Added");
        else
            status = _t("Ready to Use");
        if (!is_closed) {
            total    += s.balance;
            total_in += s.paid_in;
        }
        total_profit += s.profit();
        // blank until there is a bonus, a gain or a loss
        const Cell gain = s.has_gain ? cash(s.gain) : Cell();
        const Cell profit = s.has_profit()
            ? Cell{ plan.profit_text(s.profit(), s.paid_in), s.profit() } : Cell();

        const bool has_due = !s.complete && !is_closed;
        const mmDate last_date = plan.due_date(plan.m_months - 1);
        wxString info;
        if (!is_closed)
            info = wxString::Format(
                _t("Left to Pay: %s, Bonus of the Plan: %s"),
                cash(std::max(plan.m_monthly * plan.m_months - s.paid_in, 0.0)).text,
                cash(plan.m_bonus).text
            );
        if (s.has_profit())
            info += (info.empty() ? "" : ", ") + _t("Profit/Loss") + ": " + profit.text;
        if (!account_d.m_notes.empty())
            info += (info.empty() ? "" : "\n") + account_d.m_notes;
        const int icon = is_closed ? GoldList::ICON_CLOSED : GoldList::ICON_PLAN;
        m_row_a.push_back({ account_d.m_id, icon, is_closed, {
            { account_d.m_name }, { account_d.m_held_at }, cash(plan.m_monthly),
            { wxString::Format("%d / %d", s.paid, plan.m_months), static_cast<double>(s.paid) },
            { has_due ? show_date(s.next_due) : wxString(""), has_due ? date_number(s.next_due) : 0.0 },
            { show_date(last_date), date_number(last_date) },
            cash(s.paid_in), cash(s.bonus_in), cash(s.balance), { status }, gain, profit
        }, info, s.has_gain });
    }
    m_totals->show({
        { _t("Balance"), money(total) },
        { _t("Paid In"), money(total_in) },
        // also what the closed plans have given
        { _t("Profit/Loss of All Plans"), money(total_profit) }
    });
}

void GoldPanel::loadDigital()
{
    double total_grams = 0.0, total_cost = 0.0, total_value = 0.0;
    for (const DigitalGold& gold : DigitalGold::find_all()) {
        const AccountData account_d = *gold.account_n();
        const DigitalGold::Held now = gold.held();
        const double held = now.grams, cost = now.cost, value = now.value;
        const double average = (held > 0) ? cost / held : 0.0;
        const int icon = account_d.is_closed() ? GoldList::ICON_CLOSED : GoldList::ICON_DIGITAL;
        m_row_a.push_back({ account_d.m_id, icon, account_d.is_closed(), {
            { account_d.m_name }, { account_d.m_held_at }, { grams(held), held },
            { money(average), average }, { money(cost), cost }, { money(value), value },
            { money(value - cost), value - cost }
        }, account_d.m_notes });
        if (account_d.is_closed())
            continue;
        total_grams += held;
        total_cost  += cost;
        total_value += value;
    }
    std::vector<GoldTotals::Item> item_a = {
        { _t("Value Today"), money(total_value) },
        { _t("Cost"), money(total_cost) },
        { _t("Gain/Loss"), money(total_value - total_cost) }
    };
    if (total_grams > 0)
        item_a.push_back({ _t("Gold Weight"), grams(total_grams) });
    m_totals->show(item_a);
}


void GoldPanel::loadEntries()
{
    DigitalGold gold;
    gold.m_account_id = m_page;
    if (!gold.account_n()) {
        m_totals->show({});
        return;
    }
    for (const DigitalGold::Entry& entry : gold.entries()) {
        const TrxData& trx_d = entry.trx_d;
        const wxString kind =
            entry.kind == DigitalGold::KIND_BUY  ? _t("Bought") :
            entry.kind == DigitalGold::KIND_HELD ? _t("Already Held") :
            entry.kind == DigitalGold::KIND_SELL ? _t("Sold") :
                                                   _t("Made: ") + trx_d.m_number;
        const int icon = (entry.kind == DigitalGold::KIND_MINT)
            ? GoldList::ICON_JEWELLERY : GoldList::ICON_DIGITAL;
        const bool is_inside = (trx_d.m_account_id == m_page);
        m_row_a.push_back({ trx_d.m_id, icon, false, {
            { show_date(trx_d.m_date()), date_number(trx_d.m_date()) }, { kind }, { grams(entry.grams), entry.grams },
            { money(entry.price), entry.price }, { money(trx_d.m_amount), trx_d.m_amount },
            { is_inside ? wxString("") : AccountModel::instance().get_id_name(trx_d.m_account_id) },
            { trx_d.m_notes }
        }, trx_d.m_notes });
    }

    const DigitalGold::Held held = gold.held();
    std::vector<GoldTotals::Item> item_a = {
        { _t("Value Today"), money(held.value) },
        { _t("Cost"), money(held.cost) },
        { _t("Gain/Loss"), money(held.value - held.cost) }
    };
    if (held.grams > 0)
        item_a.push_back({ _t("Gold Weight"), grams(held.grams) });
    m_totals->show(item_a);
}

// e.g., "14 (11 entries)", because an entry can have several items
static wxString items_text(int items, int entries)
{
    wxString text = wxString::Format("%d", items);
    if (entries != items)
        text += " (" + wxString::Format(
            wxPLURAL("%d entry", "%d entries", entries), entries
        ) + ")";
    return text;
}

// the texts of a row that are searched
static std::vector<wxString> search_texts(const AssetData& asset_d, const GoldPiece& piece)
{
    std::vector<wxString> text_a;
    for (const wxString* text_n : {
        &asset_d.m_name, &asset_d.m_notes, &piece.m_category, &piece.m_shop,
        &piece.m_bill_no, &piece.m_billing_name, &piece.m_owner, &piece.m_kept_at,
        &piece.m_given_to, &piece.m_given_occasion
    }) {
        if (!text_n->empty())
            text_a.push_back(text_n->Lower());
    }
    return text_a;
}

// The notes, marked if there are attachments, as in the other lists.
static wxString notes_text(
    const AssetData& asset_d, const std::map<int64, AttachmentModel::DataA>& att_m
) {
    return (att_m.count(asset_d.m_id) > 0)
        ? mmAttachment::getMarker() + asset_d.m_notes : asset_d.m_notes;
}

static wxString percent(double part, double sum)
{
    return (sum > 0) ? wxString::Format("%.2f%%", part / sum * 100.0) : wxString("");
}

// a weight in the header is shown also if there is none
static wxString header_grams(double value)
{
    return CurrencyModel::instance().toString(value, nullptr, 3) + " g";
}

void GoldPanel::loadJewellery()
{
    JewelleryTotals t;
    m_entry_count = 0;
    const mmDate today = mmDate::today();
    const auto att_m = AttachmentModel::instance().find_refType_mRefId(AssetModel::s_ref_type);
    // blank if it is not known, or there is none
    auto cell = [](bool is_shown, double amount) -> Cell {
        return { is_shown ? money(amount) : wxString(""), amount };
    };
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        // see loadGifts()
        if (piece.is_given())
            continue;
        ++m_entry_count;
        // the figures in the header are of what is shown
        if (filter().is_on() && !filter().accepts(asset_d, piece))
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        const double rate = piece.rate_on(today);
        const bool has_metal = !piece.is_out() && rate > 0 && piece.pure_grams() > 0;
        const double metal = has_metal ? piece.metal_value(rate) : 0.0;
        const double stones = piece.is_out() ? 0.0 : piece.stone_value(f.bill);
        const double gross = (piece.m_gross > 0) ? piece.m_gross : 0.0;
        const wxString gain_percent = f.has_gain ? percent(f.gain, f.base) : wxString("");
        // the colour of a row is not about its gain, so the sign is always shown
        const wxString plus = (f.has_gain && f.gain >= s_cent) ? "+" : "";

        wxString status = piece.status_name(false);
        if (piece.is_out())
            status += " " + show_date(mmDate(piece.m_out_date));
        if (piece.m_is_gift)
            status += " (" + _t("Gift") + ")";

        Row row;
        row.id     = asset_d.m_id;
        row.icon   = GoldList::ICON_JEWELLERY;
        row.is_dim = piece.is_out();
        row.cell_a = {
            { asset_d.m_name }, { piece.m_category },
            { wxString::Format("%d", piece.m_qty), static_cast<double>(piece.m_qty) },
            { piece.m_shop },
            { show_date(asset_d.m_start_date), date_number(asset_d.m_start_date) },
            { piece.metal_name(), static_cast<double>(piece.m_metal) },
            { piece.purity() > 0 ? piece.purity_text() : wxString(""), piece.purity_order() },
            { grams(gross), gross }, { grams(piece.m_weight), piece.m_weight },
            cell(f.full_cost > 0, f.full_cost), cell(f.paid > 0, f.paid), cell(f.left > 0, f.left),
            cell(has_metal, metal), cell(stones > 0, stones), cell(true, f.value),
            { f.has_gain ? plus + money(f.gain) : wxString(""), f.gain },
            { gain_percent.empty() ? wxString("") : plus + gain_percent, gain_percent.empty() ? 0.0 : f.gain / f.base },
            { status }, cell(f.melted_left > 0, f.melted_left), { notes_text(asset_d, att_m) },
            { piece.m_owner }, { piece.m_billing_name }
        };
        row.search_a    = search_texts(asset_d, piece);
        row.is_gift     = piece.m_is_gift;
        row.is_returned = piece.m_is_returned;
        row.is_traded   = piece.m_is_melted;
        row.qty   = piece.m_qty;
        row.cost  = f.full_cost;
        row.value = f.value;
        row.gain  = f.gain;
        // without a rate, the value today is only the cost
        row.is_gain_known = f.has_gain &&
            (piece.is_out() || piece.pure_grams() <= 0 || rate > 0);
        row.to_mark = f.to_mark;
        m_row_a.push_back(row);
        t.add(piece, f);
    }

    // the first two lines always have the same figures, also if they are zero
    const wxString gain_percent = percent(t.gain, t.cost);
    const std::vector<GoldTotals::Item> total_item_a = {
        { _t("Total Items"), items_text(t.items, t.entries) },
        { _t("Total Cost"), money(t.cost) },
        { _t("Current Value"), money(t.value) },
        { _t("Profit/Loss"), money(t.gain) +
            (gain_percent.empty() ? wxString("") : wxString(" (" + gain_percent + ")")) },
        { _t("Left To Pay"), money(t.left) }
    };

    // of the weights, the first four are always there
    std::vector<GoldTotals::Item> weight_item_a, other_item_a;
    const auto weight_a = t.weights();
    for (size_t i = 0; i < weight_a.size(); ++i)
        (i < 4 ? weight_item_a : other_item_a).push_back(
            { weight_a[i].first, header_grams(weight_a[i].second) }
        );
    weight_item_a.push_back({ _t("Total Diamond Cts"),
        CurrencyModel::instance().toString(t.diamond_ct, nullptr, 3)
    });
    weight_item_a.push_back({ _t("Total Pure Gold (24KT Eq.)"), header_grams(t.pure_gold) });

    // the last line is there only if it has something to show
    if (t.melted > 0)
        other_item_a.push_back({ _t("Balance with Shops"), money(t.melted) });
    m_totals_grid->show({ total_item_a, weight_item_a, other_item_a });

    // a part of the jewellery is not what counts in the total worth
    if (filter().is_on() || (t.left <= 0 && t.melted <= 0))
        return;
    // how the current value becomes the value in all other totals
    m_worth_text = wxString::Format(
        _t("Counted in your total worth: %s = %s current value + %s balance kept by shops - %s left to pay."),
        money(t.worth()), money(t.value), money(t.melted), money(t.left)
    );
}

// What was bought for others, and what was given from the user's own jewellery.
void GoldPanel::loadGifts()
{
    const auto att_m = AttachmentModel::instance().find_refType_mRefId(AssetModel::s_ref_type);
    int total_qty = 0;
    double total_cost = 0.0, total_left = 0.0;
    for (const AssetData& asset_d : GoldPiece::find_all()) {
        const GoldPiece piece = GoldPiece::find(asset_d.m_id);
        if (!piece.is_given())
            continue;
        const GoldPiece::Figures f = piece.figures(asset_d);
        const bool is_own = !piece.m_to_give;
        const mmDate date = mmDate(piece.given_date(asset_d));
        const double gross = (piece.m_gross > 0) ? piece.m_gross : 0.0;
        Row row;
        row.id     = asset_d.m_id;
        row.icon   = GoldList::ICON_JEWELLERY;
        row.cell_a = {
            { show_date(date), date_number(date) }, { asset_d.m_name },
            { wxString::Format("%d", piece.m_qty), static_cast<double>(piece.m_qty) },
            { piece.m_given_to }, { piece.m_given_occasion },
            { piece.metal_name(), static_cast<double>(piece.m_metal) },
            { piece.purity() > 0 ? piece.purity_text() : wxString(""), piece.purity_order() },
            { grams(gross), gross }, { grams(piece.m_weight), piece.m_weight },
            { is_own ? _t("From My Jewellery") : _t("Bought as a Gift") },
            // for what was received as a gift, its value on that day
            { f.full_cost > 0 ? money(f.full_cost) : wxString(""), f.full_cost },
            { piece.m_shop }, { notes_text(asset_d, att_m) }
        };
        row.search_a = search_texts(asset_d, piece);
        row.is_given = is_own;
        row.qty      = piece.m_qty;
        row.cost     = f.full_cost;
        row.to_mark  = f.to_mark;
        m_row_a.push_back(row);
        total_cost += f.full_cost;
        total_left += f.left;
        total_qty  += piece.m_qty;
    }
    std::vector<GoldTotals::Item> item_a = {
        { _t("Total Items"), items_text(total_qty, static_cast<int>(m_row_a.size())) },
        { _t("Total Cost"), money(total_cost) }
    };
    if (total_left > 0)
        item_a.push_back({ _t("Left to Pay"), money(total_left) });
    m_totals->show(item_a);
}

void GoldPanel::sortList()
{
    if (w_list->m_sort_col_id.empty())
        return;
    const int col = w_list->getSortColId() - 1;
    // of the same day, what was added last is the latest
    const bool is_by_id = isItemPage() &&
        w_list->getSortColId() == w_list->dateColId();
    auto is_less = [col, is_by_id](const Row& x, const Row& y) {
        if (col < 0 || col >= static_cast<int>(std::min(x.cell_a.size(), y.cell_a.size())))
            return false;
        const Cell& a = x.cell_a[col];
        const Cell& b = y.cell_a[col];
        if (a.number != b.number)
            return a.number < b.number;
        if (is_by_id)
            return x.id < y.id;
        return a.text.CmpNoCase(b.text) < 0;
    };
    std::stable_sort(m_row_a.begin(), m_row_a.end(), is_less);
    if (!w_list->getSortAsc())
        std::reverse(m_row_a.begin(), m_row_a.end());
    // what is not owned any more stays below
    std::stable_partition(m_row_a.begin(), m_row_a.end(), [](const Row& row) {
        return !row.is_dim;
    });
}

wxString GoldPanel::buildPage() const
{
    return w_list->buildPage(page_name(m_page));
}

const GoldPanel::Row* GoldPanel::row(long item) const
{
    return (item >= 0 && item < static_cast<long>(m_row_a.size())) ? &m_row_a[item] : nullptr;
}

const GoldPanel::Row* GoldPanel::selected() const
{
    const std::vector<const Row*> row_a = selectedRows();
    return (row_a.size() == 1) ? row_a.front() : nullptr;
}

std::vector<const GoldPanel::Row*> GoldPanel::selectedRows() const
{
    std::vector<const Row*> row_a;
    for (long item : w_list->selectedRows()) {
        if (const Row* row_n = row(item))
            row_a.push_back(row_n);
    }
    return row_a;
}

std::vector<int64> GoldPanel::selectedIds() const
{
    std::vector<int64> id_a;
    for (const Row* row_n : selectedRows())
        id_a.push_back(row_n->id);
    return id_a;
}

const wxString GoldPanel::rowsInfo(
    const wxString& label, const std::vector<const Row*>& row_a
) const {
    int qty = 0, no_gain = 0;
    double cost = 0.0, value = 0.0, gain = 0.0;
    for (const Row* row_n : row_a) {
        qty   += row_n->qty;
        cost  += row_n->cost;
        value += row_n->value;
        if (row_n->is_gain_known)
            gain += row_n->gain;
        else
            ++no_gain;
    }
    const int entries = static_cast<int>(row_a.size());
    const wxString separator = "   |   ";
    wxString text = label + ": " + items_text(qty, entries) +
        separator + _t("Total Cost") + ": " + money(cost);
    if (m_page != PAGE_JEWELLERY)
        return text;
    text += separator + _t("Value Today") + ": " + money(value);
    // nothing is said about a gain that is not known
    if (no_gain < entries) {
        text += separator + _t("Profit/Loss") + ": " + money(gain);
        if (no_gain > 0)
            text += " (" + wxString::Format(
                wxPLURAL("without %d entry", "without %d entries", no_gain), no_gain
            ) + ")";
    }
    return text;
}

wxString GoldPanel::getItem(long item, int col_id) const
{
    const Row* row_n = row(item);
    // the first column is the icon
    if (!row_n || col_id < 1 || col_id > static_cast<int>(row_n->cell_a.size()))
        return "";
    // notes may have many lines
    wxString text = row_n->cell_a[col_id - 1].text;
    text.Replace("\n", " ");
    return text;
}

bool GoldPanel::isEnabled(const Command& command) const
{
    const Row* row_n = selected();
    if (command.kind == Command::KIND_OPEN || command.kind == Command::KIND_ATTACHMENTS)
        return row_n != nullptr;
    if (command.kind == Command::KIND_REPORTS || command.kind == Command::KIND_EXPORT)
        return true;

    // only a gift from the user's own jewellery can be taken back
    if (m_page == PAGE_GIFTS && command.action == GoldAction::PIECE_OWNED)
        return row_n && row_n->is_given;

    switch (command.action) {
    case GoldAction::PLAN_EDIT:
    case GoldAction::PLAN_PAY:
    case GoldAction::PLAN_BONUS:
    case GoldAction::PLAN_GAIN:
    case GoldAction::PLAN_BUY:
        return row_n && !row_n->is_dim;
    case GoldAction::PIECE_OUT:
        return row_n && (!row_n->is_dim || row_n->is_traded);
    case GoldAction::PIECE_OWNED:
        return row_n && row_n->is_dim;
    case GoldAction::PIECE_PAID: {
        const std::vector<const Row*> row_a = selectedRows();
        return std::any_of(row_a.begin(), row_a.end(), [](const Row* a_row_n) {
            return a_row_n->to_mark > 0;
        });
    }
    case GoldAction::PIECE_EDIT:
    case GoldAction::PIECE_DELETE:
    case GoldAction::DIGITAL_EDIT:
    case GoldAction::DIGITAL_DELETE:
        return row_n != nullptr;
    case GoldAction::DIGITAL_BUY:
    case GoldAction::DIGITAL_SELL:
    case GoldAction::DIGITAL_MINT:
        // the page of an account does not need a selected entry
        return m_page > 0 || (row_n && !row_n->is_dim);
    default:
        return true;
    }
}

bool GoldPanel::isShown(const Command& command) const
{
    return command.kind != Command::KIND_ACTION ||
        command.action != GoldAction::PIECE_OWNED || isEnabled(command);
}

void GoldPanel::updateBottomPanel()
{
    if (!w_info)
        return;
    const Row* row_n = selected();
    for (Command& command : m_command_a) {
        command.btn->Enable(isEnabled(command));
        command.btn->Show(isShown(command));
        if (command.kind == Command::KIND_ACTION && command.action == GoldAction::PIECE_OWNED &&
            m_page == PAGE_JEWELLERY && isShown(command)
        ) {
            command.menu = row_n->is_returned ? _tu("Undo Return…") :
                row_n->is_exchanged() ? _tu("Undo Exchange…") : _tu("Undo Sale…");
            set_button_label(command.btn, row_n->is_returned ? _t("Undo Return") :
                row_n->is_exchanged() ? _t("Undo Exchange") : _t("Undo Sale")
            );
        }
        if (command.action == GoldAction::PLAN_GAIN && command.kind == Command::KIND_ACTION) {
            const bool has_gain = row_n && row_n->has_gain;
            command.menu = has_gain ? _tu("Edit &Gain or Loss…") : _tu("Add &Gain or Loss…");
            set_button_label(command.btn, has_gain ? _t("Edit Gain or Loss") : _t("Add Gain or Loss"));
        }
        if (command.action == GoldAction::PIECE_OUT && m_page == PAGE_JEWELLERY) {
            const bool is_traded = row_n && row_n->is_traded;
            const bool is_returned = row_n && row_n->is_returned;
            command.menu = !is_traded ? _tu("&Sell, Exchange or Give…") :
                is_returned ? _tu("Edit &Return…") : _tu("Edit E&xchange…");
            set_button_label(command.btn, !is_traded ? _t("Sell, Exchange or Give") :
                is_returned ? _t("Edit Return") : _t("Edit Exchange")
            );
        }
    }

    wxString missing;
    if (isItemPage() && GoldRate::today() <= 0)
        missing = Metal::name(Metal::GOLD);
    for (Metal::ID metal : { Metal::SILVER, Metal::PLATINUM }) {
        if (hasPieces() && GoldPiece::has_metal(metal) && GoldRate::today(metal) <= 0)
            missing += (missing.empty() ? "" : ", ") + Metal::name(metal);
    }
    if (isItemPage()) {
        const std::vector<const Row*> row_a = selectedRows();
        wxString text;
        if (!row_a.empty())
            text = rowsInfo(_t("Selected"), row_a);
        else {
            // the header has the totals, but not of what is gone
            const bool has_gone = std::any_of(m_row_a.begin(), m_row_a.end(),
                [](const Row& a_row) { return a_row.is_dim; }
            );
            if (m_page == PAGE_JEWELLERY && filter().is_on() && has_gone) {
                std::vector<const Row*> shown_a;
                for (const Row& a_row : m_row_a)
                    shown_a.push_back(&a_row);
                text = rowsInfo(_t("Shown"), shown_a);
            }
            if (!missing.empty())
                text += (text.empty() ? "" : "   |   ") + wxString::Format(
                    _t("No rate yet: %s. Until you add it, jewellery of this metal is shown at its cost."), missing
                );
        }
        w_info->SetLabelText(text);
        // the last button may be there now, or not any more
        this->Layout();
        return;
    }

    wxString info = row_n ? row_n->info : wxString("");
    if (info.empty())
        info = m_tip;
    if (!missing.empty())
        info = wxString::Format(
            _t("No rate yet: %s. Until you add it, jewellery of this metal is shown at its cost."), missing
        ) + "\n" + info;
    if (GoldRate::today() <= 0)
        info = _t("No gold rate yet. Until you add one, gold is shown at what you paid for it.") +
            "\n" + info;
    w_info->SetLabelText(info);
    // the text is wrapped to the width of the panel
    w_bottom->Layout();
}

void GoldPanel::showPopupMenu(wxWindow* win, const wxPoint& pos)
{
    wxMenu menu;
    for (size_t i = 0; i < m_command_a.size(); ++i) {
        const Command& command = m_command_a[i];
        if (!isShown(command))
            continue;
        if (i > 0 && (
            command.action == GoldAction::PIECE_DELETE ||
            command.action == GoldAction::DIGITAL_DELETE
        ))
            menu.AppendSeparator();
        menu.Append(static_cast<int>(i) + 1, command.menu);
        menu.Enable(static_cast<int>(i) + 1, isEnabled(command));
    }
    menu.AppendSeparator();
    const int rate_id = static_cast<int>(m_command_a.size()) + 1;
    menu.Append(rate_id, _tu("Metal &Rates…"));

    const int i = win->GetPopupMenuSelectionFromUser(menu, pos);
    if (i == rate_id)
        w_frame->runGoldAction(GoldAction::RATE, -1);
    else if (i >= 1 && i < rate_id)
        runCommand(m_command_a[i - 1]);
}

void GoldPanel::runCommand(const Command& command)
{
    // the selection may have changed just now
    if (!isEnabled(command))
        return;
    if (command.kind == Command::KIND_OPEN)
        return onListItemActivated();
    if (command.kind == Command::KIND_REPORTS) {
        // under the button
        if (command.btn)
            showReportMenu(command.btn, wxPoint(0, command.btn->GetSize().y));
        return;
    }

    if (command.kind == Command::KIND_EXPORT)
        return exportExcel();
    if (command.kind == Command::KIND_ATTACHMENTS)
        return openAttachments(false);
    if (command.action == GoldAction::PIECE_PAID)
        return w_frame->markGoldPaid(selectedIds());

    const Row* row_n = selected();
    int64 id = row_n ? row_n->id : int64(-1);
    // these are for the entry, and the others are for the account
    if (m_page > 0 && command.action != GoldAction::DIGITAL_EDIT &&
        command.action != GoldAction::DIGITAL_DELETE
    )
        id = m_page;
    if (m_page == PAGE_ALL)
        id = -1;
    w_frame->runGoldAction(command.action, id);
}

// The same files as on the page of the assets.
void GoldPanel::openAttachments(bool is_direct)
{
    const Row* row_n = selected();
    if (!row_n)
        return;
    const int64 asset_id = row_n->id;
    if (is_direct)
        mmAttachment::openFromPanelIcon(this, AssetModel::s_ref_type, asset_id);
    else {
        AttachmentDialog dlg(this, AssetModel::s_ref_type, asset_id);
        dlg.ShowModal();
    }
    refreshList();
}

// It goes on after the selected row, and at the end it starts at the top again.
void GoldPanel::searchText(const wxString& value)
{
    const wxString text = wxString(value).Trim().Trim(false).Lower();
    if (text.empty())
        return;
    const wxString pattern = "*" + text + "*";
    const std::vector<long> selected_a = w_list->selectedRows();
    const long start = selected_a.empty() ? -1 : selected_a.front();
    const long count = static_cast<long>(m_row_a.size());
    for (long i = 1; i <= count; ++i) {
        const long item = (start + i) % count;
        const std::vector<wxString>& search_a = m_row_a[item].search_a;
        if (std::any_of(search_a.begin(), search_a.end(), [&pattern](const wxString& a_text) {
            return a_text.Matches(pattern);
        }))
            return w_list->selectRow(item);
    }
    w_list->selectRow(-1);
}

void GoldPanel::exportExcel()
{
    const wxString title = _t("Export to Excel");
    wxFileDialog dlg(this, title, "",
        _t("Jewellery") + " " + mmDate::today().isoDate() + ".xlsx",
        _t("Excel Workbook") + " (*.xlsx)|*.xlsx",
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT
    );
    if (dlg.ShowModal() != wxID_OK)
        return;
    wxString path = dlg.GetPath();
    if (!path.Lower().EndsWith(".xlsx")) {
        // the dialog has not asked for this name
        path += ".xlsx";
        if (wxFileName::FileExists(path) && wxMessageBox(
            wxString::Format(_t("The file \"%s\" exists. Do you want to replace it?"), path),
            title, wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this
        ) != wxYES)
            return;
    }

    bool ok = false;
    {
        wxBusyCursor busy;
        ok = GoldExport::save(path);
    }
    if (!ok) {
        wxMessageBox(wxString::Format(
            _t("The file \"%s\" could not be saved. If it is open in Excel, close it and try again. Otherwise choose another folder."),
            path
        ), title, wxOK | wxICON_WARNING, this);
        return;
    }
    if (wxMessageBox(_t("The file was saved. Do you want to open it now?"),
        title, wxYES_NO | wxICON_QUESTION, this
    ) == wxYES)
        wxLaunchDefaultApplication(path);
}

void GoldPanel::showReportMenu(wxWindow* win, const wxPoint& pos)
{
    wxMenu menu;
    for (int type = 0; type < GoldReport::TYPE_SIZE; ++type)
        menu.Append(type + 1, wxGetTranslation(
            GoldReport::type_name(static_cast<GoldReport::TYPE>(type))
        ));
    const int i = win->GetPopupMenuSelectionFromUser(menu, pos);
    if (i >= 1 && i <= GoldReport::TYPE_SIZE)
        w_frame->openGoldReport(i - 1);
}

// Double-click: open the part or the account, or edit the item or the entry.
void GoldPanel::onListItemActivated()
{
    const Row* row_n = selected();
    if (!row_n)
        return;
    if (m_page == PAGE_ALL || m_page == PAGE_DIGITAL)
        w_frame->openGoldPage(row_n->id);
    else if (m_page == PAGE_PLANS) {
        wxCommandEvent event(wxEVT_COMMAND_MENU_SELECTED, MENU_GOTOACCOUNT);
        event.SetInt(mmNavigatorItem::TYPE_ID_CHECKING);
        event.SetString(row_n->id.ToString());
        wxPostEvent(w_frame, event);
    }
    else if (isItemPage())
        w_frame->runGoldAction(GoldAction::PIECE_EDIT, row_n->id);
    else if (m_page > 0)
        w_frame->runGoldAction(GoldAction::DIGITAL_EDIT, row_n->id);
}

// The key Delete. Return false if there is nothing to delete.
bool GoldPanel::deleteSelected()
{
    for (const Command& command : m_command_a) {
        if (command.kind == Command::KIND_ACTION && isEnabled(command) && (
            command.action == GoldAction::PIECE_DELETE ||
            command.action == GoldAction::DIGITAL_DELETE
        )) {
            runCommand(command);
            return true;
        }
    }
    return false;
}
