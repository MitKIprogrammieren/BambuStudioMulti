#include "FilamentTilePanel.hpp"

#include <algorithm>
#include <memory>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

#include "GUI_App.hpp"
#include "I18N.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"

namespace Slic3r { namespace GUI {

namespace {

constexpr int ROW_HEIGHT    = 54;
constexpr int SLOT_HEIGHT   = 20; // more if a tile shows its AMS slot
constexpr int SWATCH_HEIGHT = 24;
constexpr int LINE_HEIGHT   = 30;

// hit() results: tile index, plus COLOR on the colour field
constexpr int COLOR = 1000;
constexpr int SYNC  = 2000;
constexpr int LIST  = 2001;
constexpr int MIX   = 2002;

bool is_light(const wxColour &c) { return 0.299 * c.Red() + 0.587 * c.Green() + 0.114 * c.Blue() > 150; }

} // namespace

FilamentTilePanel::FilamentTilePanel(wxWindow *parent, Callbacks callbacks) : wxPanel(parent, wxID_ANY), m_do(std::move(callbacks)), m_timer(this)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(-1, FromDIP(ROW_HEIGHT + LINE_HEIGHT + 6)));

    Bind(wxEVT_PAINT, &FilamentTilePanel::on_paint, this);
    Bind(wxEVT_MOTION, &FilamentTilePanel::on_motion, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        layout_tiles();
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &evt) {
        m_hover = -1;
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &evt) {
        const int what = hit(evt.GetPosition());
        if (what < 0) return;
        // after this event: the actions open windows or rebuild the filament list
        CallAfter([this, what]() {
            const int count = int(m_tiles.size());
            if (what == SYNC)
                m_do.sync();
            else if (what == MIX)
                m_do.mix();
            else if (what == LIST)
                m_do.toggle_list();
            else if (what == count)
                m_do.add();
            else if (what >= COLOR && what - COLOR < count)
                m_do.color(what - COLOR);
            else if (what < count)
                m_do.choose(what, m_rects[what]);
            update_tiles();
            Refresh();
        });
    });
    Bind(wxEVT_RIGHT_UP, [this](wxMouseEvent &evt) {
        int what = hit(evt.GetPosition());
        if (what >= COLOR && what < SYNC) what -= COLOR;
        if (what < 0 || what >= int(m_tiles.size())) return;
        const wxPoint pos = evt.GetPosition();
        CallAfter([this, what, pos]() {
            if (what < int(m_tiles.size())) m_do.menu(what, pos);
            update_tiles();
        });
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
        if (IsShownOnScreen()) update_tiles();
    });
    m_timer.Start(1000);
}

int FilamentTilePanel::columns() const { return GetClientSize().x >= FromDIP(360) ? 5 : 4; }

int FilamentTilePanel::rows() const { return (int(m_tiles.size()) + 1 + columns() - 1) / columns(); }

int FilamentTilePanel::row_height() const
{
    bool slots = m_ams_known;
    for (const Tile &tile : m_tiles) slots = slots || !tile.slot.empty() || tile.remain > 0;
    return FromDIP(ROW_HEIGHT + (slots ? SLOT_HEIGHT : 0));
}

void FilamentTilePanel::update_tiles()
{
    std::vector<Tile> tiles = m_do.collect();
    const bool        known = m_do.ams_known();
    const bool        mix   = m_do.can_mix();
    if (tiles == m_tiles && known == m_ams_known && mix == m_can_mix) return;
    const bool count_changed = tiles.size() != m_tiles.size();
    m_tiles                  = std::move(tiles);
    m_ams_known              = known;
    m_can_mix                = mix;
    if (count_changed) m_hover = -1;
    layout_tiles();
    Refresh();
}

void FilamentTilePanel::layout_tiles()
{
    const int margin = FromDIP(8), gap = FromDIP(6), row = row_height(), count = columns();
    const int width  = std::max(1, (GetClientSize().x - 2 * margin - (count - 1) * gap) / count);
    m_rects.clear();
    for (int i = 0; i <= int(m_tiles.size()); ++i)
        m_rects.emplace_back(margin + i % count * (width + gap), i / count * row + FromDIP(4), width, row - FromDIP(6));

    const int y = rows() * row + FromDIP(3), h = FromDIP(LINE_HEIGHT - 4), w = GetClientSize().x - 2 * margin;
    const int buttons = m_can_mix ? 3 : 2, part = std::max(1, (w - (buttons - 1) * gap) / buttons);
    m_sync_rect = wxRect(margin, y, part, h);
    m_mix_rect  = m_can_mix ? wxRect(margin + part + gap, y, part, h) : wxRect();
    m_list_rect = wxRect(margin + w - part, y, part, h);

    const int height = rows() * row + FromDIP(LINE_HEIGHT + 6);
    if (GetMinSize().y != height) {
        SetMinSize(wxSize(-1, height));
        CallAfter([this]() { m_do.height_changed(); });
    }
}

int FilamentTilePanel::hit(const wxPoint &pos) const
{
    if (m_tiles.empty()) return -1; // not filled yet
    if (m_sync_rect.Contains(pos)) return SYNC;
    if (m_mix_rect.Contains(pos)) return MIX;
    if (m_list_rect.Contains(pos)) return LIST;
    for (size_t i = 0; i < m_rects.size(); ++i)
        if (m_rects[i].Contains(pos))
            return i < m_tiles.size() && pos.y < m_rects[i].y + FromDIP(SWATCH_HEIGHT + 6) ? COLOR + int(i) : int(i);
    return -1;
}

void FilamentTilePanel::on_motion(wxMouseEvent &evt)
{
    evt.Skip();
    const int hover = hit(evt.GetPosition());
    if (hover == m_hover) return;
    m_hover = hover;
    SetCursor(hover >= 0 ? wxCURSOR_HAND : wxCURSOR_ARROW);
    const int count = int(m_tiles.size());
    if (hover < 0)
        UnsetToolTip();
    else if (hover == SYNC)
        SetToolTip(_L("Synchronize filament list from AMS"));
    else if (hover == MIX)
        SetToolTip(_L("Add Mixed Filament"));
    else if (hover == LIST)
        SetToolTip(_L("Show the filaments as a list with all options"));
    else if (hover == count)
        SetToolTip(_L("Add one filament"));
    else {
        const Tile &tile = m_tiles[hover >= COLOR ? hover - COLOR : hover];
        wxString    tip  = tile.tip;
        if (tile.problem) tip += "\n" + _L("This filament does not support printing with the current nozzle");
        tip += "\n" + (hover >= COLOR ? _L("Click to change the color") : _L("Click to choose another filament"));
        tip += "\n" + _L("Right click: edit or delete");
        SetToolTip(tip);
    }
    Refresh();
}

void FilamentTilePanel::on_paint(wxPaintEvent &)
{
    wxAutoBufferedPaintDC dc(this);
    const bool dark  = wxGetApp().dark_mode();
    auto       color = [](const wxColour &c) { return StateColor::darkModeColorFor(c); };
    dc.SetBackground(wxBrush(color(ThemeColor::White)));
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;

    const wxColour text = color(ThemeColor::TextPrimary), muted = color(wxColour("#6B6B6A")), accent = color(ThemeColor::BrandGreen);
    const wxColour rim  = dark ? wxColour(255, 255, 255, 46) : wxColour(0, 0, 0, 46); // white on white, black on black
    const wxString dots = wxString::FromUTF8("\u2026");
    auto fit = [&gc, &dots](wxString s, double w) {
        double tw = 0, th = 0;
        gc->GetTextExtent(s, &tw, &th);
        if (tw <= w) return s;
        while (s.length() > 1) {
            s.RemoveLast();
            gc->GetTextExtent(s + dots, &tw, &th);
            if (tw <= w) break;
        }
        return s + dots;
    };
    auto centered = [&gc, &fit](const wxString &s, double x, double y, double w) {
        double         tw = 0, th = 0;
        const wxString line = fit(s, w);
        gc->GetTextExtent(line, &tw, &th);
        gc->DrawText(line, x + (w - tw) / 2, y);
        return th;
    };

    for (size_t i = 0; i < m_tiles.size() && i < m_rects.size(); ++i) {
        const Tile & tile  = m_tiles[i];
        const bool   hover = m_hover == int(i) || m_hover == COLOR + int(i);
        const double x = m_rects[i].x + 1, y = m_rects[i].y + 1, w = m_rects[i].width - 2, h = m_rects[i].height - 2;
        gc->SetPen(tile.problem ? wxPen(color(ThemeColor::Danger), FromDIP(2)) :
                   tile.used    ? wxPen(accent, FromDIP(2)) :
                   hover        ? wxPen(color(ThemeColor::Grey400), 1) :
                                  *wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(color(ThemeColor::Grey250)));
        gc->DrawRoundedRectangle(x, y, w, h, FromDIP(10));

        const double sx = x + FromDIP(5), sy = y + FromDIP(5), sw = w - FromDIP(10), sh = FromDIP(SWATCH_HEIGHT), r = FromDIP(7);
        wxColour     first = tile.colors.empty() ? wxColour(128, 128, 128) : tile.colors.front(), middle = first;
        first              = wxColour(first.Red(), first.Green(), first.Blue());
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(first));
        gc->DrawRoundedRectangle(sx, sy, sw, sh, r);
        if (tile.colors.size() > 1) {
            // the further colours as stripes; each one covers the rest up to the rounded right edge
            const double part = sw / tile.colors.size();
            for (size_t k = 1; k < tile.colors.size(); ++k) {
                const wxColour &c    = tile.colors[k];
                const double    left = sx + k * part;
                gc->SetBrush(wxBrush(wxColour(c.Red(), c.Green(), c.Blue())));
                gc->DrawRoundedRectangle(left, sy, sx + sw - left, sh, std::min(r, (sx + sw - left) / 2));
                gc->DrawRectangle(left, sy, std::min(r, (sx + sw - left) / 2), sh);
                if (left <= sx + sw / 2) middle = c;
            }
        }
        gc->SetPen(wxPen(rim, 1));
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        gc->DrawRoundedRectangle(sx + 0.5, sy + 0.5, sw - 1, sh - 1, r);

        double tw = 0, th = 0;
        gc->SetFont(Label::Head_14, is_light(middle) ? wxColour(23, 32, 27) : wxColour(255, 255, 255));
        const wxString number = wxString::Format("%d", int(i) + 1);
        gc->GetTextExtent(number, &tw, &th);
        gc->DrawText(number, sx + (sw - tw) / 2, sy + (sh - th) / 2);

        double ty = sy + sh + FromDIP(3);
        gc->SetFont(Label::Head_11, text);
        ty += centered(tile.slot.empty() ? tile.name : tile.slot, sx, ty, sw);
        gc->SetFont(Label::Body_10, muted);
        const wxString second = !tile.slot.empty() ? tile.name : m_ams_known ? _L("not in AMS") : wxString();
        if (!second.empty()) centered(second, sx, ty, sw);

        if (tile.remain > 0) {
            const double bh = FromDIP(4), by = y + h - bh - FromDIP(4);
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(wxBrush(dark ? wxColour(74, 80, 77) : wxColour(207, 213, 210)));
            gc->DrawRoundedRectangle(sx, by, sw, bh, bh / 2);
            gc->SetBrush(wxBrush(muted));
            gc->DrawRoundedRectangle(sx, by, std::max(bh, sw * std::min(tile.remain, 100) / 100.), bh, bh / 2);
        }
    }

    if (!m_rects.empty()) { // add
        const wxRect &r     = m_rects.back();
        const bool    hover = m_hover == int(m_tiles.size());
        wxPen         pen(hover ? accent : color(ThemeColor::Grey400), FromDIP(1), wxPENSTYLE_SHORT_DASH);
        gc->SetPen(pen);
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        gc->DrawRoundedRectangle(r.x + 1, r.y + 1, r.width - 2, r.height - 2, FromDIP(10));
        const double cx = r.x + r.width / 2., cy = r.y + r.height / 2., a = FromDIP(7);
        gc->SetPen(wxPen(hover ? accent : muted, FromDIP(2)));
        gc->StrokeLine(cx - a, cy, cx + a, cy);
        gc->StrokeLine(cx, cy - a, cx, cy + a);
    }

    auto button = [&](const wxRect &r, bool hover) {
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(color(hover ? ThemeColor::LightGreen : ThemeColor::Grey250)));
        gc->DrawRoundedRectangle(r.x, r.y, r.width, r.height, FromDIP(8));
    };
    double tw = 0, th = 0;
    button(m_sync_rect, m_hover == SYNC);
    gc->SetFont(Label::Body_12, text);
    const wxString sync = fit(_L("Fetch from AMS"), m_sync_rect.width - FromDIP(12));
    gc->GetTextExtent(sync, &tw, &th);
    gc->DrawText(sync, m_sync_rect.x + (m_sync_rect.width - tw) / 2, m_sync_rect.y + (m_sync_rect.height - th) / 2);

    if (!m_mix_rect.IsEmpty()) {
        button(m_mix_rect, m_hover == MIX);
        gc->SetFont(Label::Body_12, text);
        const wxString mix = fit("+ " + _L("Mixed colors"), m_mix_rect.width - FromDIP(12));
        gc->GetTextExtent(mix, &tw, &th);
        gc->DrawText(mix, m_mix_rect.x + (m_mix_rect.width - tw) / 2, m_mix_rect.y + (m_mix_rect.height - th) / 2);
    }

    button(m_list_rect, m_hover == LIST);
    const wxString list = fit(_L("List"), m_list_rect.width - FromDIP(30));
    gc->SetFont(Label::Body_12, text);
    gc->GetTextExtent(list, &tw, &th);
    gc->DrawText(list, m_list_rect.x + (m_list_rect.width - FromDIP(14) - tw) / 2, m_list_rect.y + (m_list_rect.height - th) / 2);
    const double cx = m_list_rect.x + (m_list_rect.width - FromDIP(14) + tw) / 2 + FromDIP(12), cy = m_list_rect.y + m_list_rect.height / 2., a = FromDIP(4), up = m_do.list_open() ? -1 : 1;
    gc->SetPen(wxPen(muted, FromDIP(2)));
    wxGraphicsPath arrow = gc->CreatePath();
    arrow.MoveToPoint(cx - a, cy - up * a / 2);
    arrow.AddLineToPoint(cx, cy + up * a / 2);
    arrow.AddLineToPoint(cx + a, cy - up * a / 2);
    gc->StrokePath(arrow);
}

}} // namespace Slic3r::GUI
