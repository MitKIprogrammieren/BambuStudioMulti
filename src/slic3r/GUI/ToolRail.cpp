#include "ToolRail.hpp"

#include <algorithm>
#include <memory>

#include <boost/algorithm/string.hpp>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/image.h>
#include <wx/menu.h>

#include "libslic3r/AppConfig.hpp"

#include "GUI_App.hpp"
#include "I18N.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"
#include "wxExtensions.hpp"

namespace Slic3r { namespace GUI {

namespace {
constexpr int         MORE      = 1000;
constexpr int         WIDTH     = 84;
constexpr int         ICON      = 22;
constexpr const char *ORDER_KEY = "tool_rail_order"; // "add,move,...|text,measure,..." shown | below "More"
} // namespace

ToolRail::ToolRail(wxWindow *parent, StateGetter state, Action run)
    : wxPanel(parent, wxID_ANY), m_state(std::move(state)), m_run(std::move(run)), m_timer(this)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(FromDIP(WIDTH), -1));

    m_tools = {
        {"add", "add", _L("New part"), {"add"}},
        {"addplate", "addplate", _L("New plate"), {"addplate"}},
        {"arrange", "arrange", _L("Arrange"), {"arrange"}},
        {"move", "move", _L("Move"), {"Move"}},
        {"rotate", "rotate", _L("Rotate"), {"Rotate"}},
        {"scale", "scale", _L("Size"), {"Scale"}},
        {"cut", "cut", _L("Cut apart"), {"Cut"}},
        {"split", "split", _L("Split up"), {"splitobjects", "splitvolumes"}},
        {"paint", "paint", _L("Painting"), {"Color Painting"}},
        {"repair", "repair", _L("Repair"), {"repair"}}, // not in the original toolbar, see View3D::init
        {"flatten", "flatten", _L("On face"), {"Flatten"}, true},
        {"orient", "orient", _L("Orient part"), {"orient"}, true},
        {"text", "text", _L("Text"), {"Text"}, true},
        {"support", "support", _L("Supports"), {"FdmSupports"}, true},
        {"seam", "seam", _L("Seam"), {"Seam"}, true},
        {"layers", "layer", _L("Layer height"), {"layersediting"}, true},
        {"measure", "measure", _L("Measure"), {"Mesause"}, true}, // spelled like this in the original
        {"boolean", "boolean", _L("Combine bodies"), {"MeshBoolean"}, true},
        {"assembly", "assembly", _L("Join"), {"Assembly"}, true},
        {"brim", "brim", _L("Brim ears"), {"BrimEars"}, true},
        {"fuzzy", "fuzzy", _L("Fuzzy skin"), {"FuzzySkin"}, true},
        {"overview", "overview", _L("Overview"), {"assembly_view"}, true},
    };
    load_order();

    Bind(wxEVT_PAINT, &ToolRail::on_paint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        layout();
        Refresh();
        evt.Skip();
    });
    for (auto type : {wxEVT_LEFT_DOWN, wxEVT_LEFT_DCLICK, wxEVT_LEFT_UP, wxEVT_RIGHT_UP, wxEVT_MOTION, wxEVT_LEAVE_WINDOW}) Bind(type, &ToolRail::on_mouse, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) {
        m_down     = -1;
        m_dragging = false;
        Refresh();
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) { update_states(); });
    m_timer.Start(200);
}

void ToolRail::load_order()
{
    const std::string text = wxGetApp().app_config->get(ORDER_KEY);
    if (text.empty()) return;
    std::vector<std::string> parts, shown, more;
    boost::split(parts, text, boost::is_any_of("|"));
    boost::split(shown, parts[0], boost::is_any_of(","));
    if (parts.size() > 1) boost::split(more, parts[1], boost::is_any_of(","));

    std::vector<Tool> tools;
    auto take = [this, &tools](const std::string &id, bool below_more) {
        auto it = std::find_if(m_tools.begin(), m_tools.end(), [&id](const Tool &t) { return t.id == id; });
        if (it == m_tools.end()) return;
        it->more = below_more;
        tools.push_back(*it);
        m_tools.erase(it);
    };
    for (const std::string &id : shown) take(id, false);
    for (const std::string &id : more) take(id, true);
    tools.insert(tools.end(), m_tools.begin(), m_tools.end()); // tools that are new in this version
    m_tools = std::move(tools);
}

void ToolRail::save_order()
{
    std::string shown, more;
    for (const Tool &tool : m_tools) {
        std::string &list = tool.more ? more : shown;
        list += (list.empty() ? "" : ",") + tool.id;
    }
    wxGetApp().app_config->set(ORDER_KEY, shown + "|" + more);
}

void ToolRail::update_states()
{
    if (!IsShownOnScreen()) return;
    bool changed = false;
    for (Tool &tool : m_tools) {
        State state;
        for (const std::string &name : tool.names) {
            const State s   = m_state(name);
            state.available = state.available || s.available;
            state.enabled   = state.enabled || s.enabled;
            state.pressed   = state.pressed || s.pressed;
        }
        if (!(state == tool.state)) {
            tool.state = state;
            changed    = true;
        }
    }
    if (changed) {
        layout();
        Refresh();
    }
}

int ToolRail::item_height() const { return FromDIP(52); }

void ToolRail::layout()
{
    const int margin = FromDIP(8), pad = FromDIP(5), height = item_height();
    // the last place belongs to "More", which also takes the tools a low window has no room for
    int room = std::max(0, (GetClientSize().y - 2 * margin - 2 * pad) / height - 1);
    int y    = margin + pad;
    for (Tool &tool : m_tools) {
        tool.rect = wxRect();
        if (tool.more || !tool.state.available || room <= 0) continue;
        tool.rect = wxRect(margin + pad, y, GetClientSize().x - 2 * (margin + pad), height);
        y += height;
        --room;
    }
    m_more_rect = wxRect(margin + pad, y, GetClientSize().x - 2 * (margin + pad), height);
    m_card      = wxRect(margin, margin, GetClientSize().x - 2 * margin, y + height + pad - margin);
}

int ToolRail::hit(const wxPoint &pos) const
{
    for (size_t i = 0; i < m_tools.size(); ++i)
        if (m_tools[i].rect.Contains(pos)) return int(i);
    return m_more_rect.Contains(pos) ? MORE : -1;
}

void ToolRail::on_mouse(wxMouseEvent &evt)
{
    const int index = evt.Leaving() ? -1 : hit(evt.GetPosition());
    if (evt.LeftDown() || evt.LeftDClick()) {
        m_down   = index;
        m_down_y = evt.GetY();
        if (index >= 0 && !HasCapture()) CaptureMouse();
        Refresh();
    } else if (evt.LeftUp()) {
        if (HasCapture()) ReleaseMouse();
        const int  down    = m_down;
        const bool dragged = m_dragging;
        m_down             = -1;
        m_dragging         = false;
        if (dragged && down != MORE && down >= 0) {
            // m_drop: the tool is inserted before this one
            Tool tool = m_tools[down];
            int  to   = m_drop;
            m_tools.erase(m_tools.begin() + down);
            if (to > down) --to;
            m_tools.insert(m_tools.begin() + std::clamp(to, 0, int(m_tools.size())), tool);
            save_order();
            layout();
        } else if (down >= 0 && down == index)
            CallAfter([this, down]() { click(down); });
        Refresh();
    } else if (evt.RightUp()) {
        if (index >= 0) CallAfter([this, index]() { show_context(index); });
    } else {
        if (m_down >= 0 && m_down != MORE && evt.Dragging()) {
            if (!m_dragging && std::abs(evt.GetY() - m_down_y) > FromDIP(6)) {
                m_dragging = true;
                UnsetToolTip();
            }
            if (m_dragging) {
                m_drag_y = evt.GetY();
                m_drop   = 0;
                for (size_t i = 0; i < m_tools.size(); ++i)
                    if (!m_tools[i].rect.IsEmpty() && m_drag_y > m_tools[i].rect.y + m_tools[i].rect.height / 2) m_drop = int(i) + 1;
                Refresh();
                return;
            }
        }
        if (index != m_hover) {
            m_hover           = index;
            const bool active = index == MORE || (index >= 0 && m_tools[index].state.enabled);
            SetCursor(active ? wxCURSOR_HAND : wxCURSOR_ARROW);
            if (index >= 0 && index != MORE)
                SetToolTip(m_tools[index].label + "\n" + _L("Drag to move, right click for options"));
            else
                UnsetToolTip();
            Refresh();
        }
    }
}

void ToolRail::click(int index)
{
    if (index == MORE) {
        show_more();
        return;
    }
    const Tool &tool = m_tools[index];
    if (!tool.state.enabled) return;
    if (tool.names.size() == 1) {
        m_run(tool.names.front());
        update_states();
        return;
    }
    // "Split": into objects or into parts
    wxMenu    menu;
    const int base = wxWindow::NewControlId(2);
    menu.Append(base, _L("Into objects"))->Enable(m_state(tool.names[0]).enabled);
    menu.Append(base + 1, _L("Into parts"))->Enable(m_state(tool.names[1]).enabled);
    const int id = GetPopupMenuSelectionFromUser(menu, tool.rect.GetRight() + FromDIP(6), tool.rect.y);
    if (id == base || id == base + 1) m_run(tool.names[id - base]);
}

void ToolRail::show_more()
{
    wxMenu    menu, *to_rail = new wxMenu();
    const int count = int(m_tools.size()), base = wxWindow::NewControlId(2 * count + 2);
    for (int i = 0; i < count; ++i) {
        const Tool &tool = m_tools[i];
        if (!tool.state.available || !tool.rect.IsEmpty()) continue;
        wxMenuItem *item = new wxMenuItem(&menu, base + i, tool.label);
        item->SetBitmap(icon(tool.icon, StateColor::darkModeColorFor(wxColour("#6B6B6A"))));
        menu.Append(item);
        item->Enable(tool.state.enabled);
        if (tool.more) to_rail->Append(base + count + i, tool.label);
    }
    menu.AppendSeparator();
    if (to_rail->GetMenuItemCount() > 0)
        menu.AppendSubMenu(to_rail, _L("Show in the bar"));
    else
        delete to_rail;
    menu.Append(base + 2 * count, _L("Restore default order"));
    if (on_swap_sides) menu.Append(base + 2 * count + 1, _L("Swap sides"));

    const int id = GetPopupMenuSelectionFromUser(menu, m_more_rect.GetRight() + FromDIP(6), m_more_rect.y) - base;
    if (id == 2 * count + 1) {
        if (on_swap_sides) on_swap_sides();
        return;
    }
    if (id < 0 || id > 2 * count) return;
    if (id == 2 * count) {
        wxGetApp().app_config->set(ORDER_KEY, "add,addplate,arrange,move,rotate,scale,cut,split,paint|flatten,orient,text,support,seam,layers,measure,boolean,assembly,brim,fuzzy,overview");
        load_order();
    } else if (id >= count) {
        Tool tool = m_tools[id - count];
        tool.more = false;
        m_tools.erase(m_tools.begin() + (id - count));
        // behind the last tool of the bar
        auto it = m_tools.end();
        while (it != m_tools.begin() && (it - 1)->more) --it;
        m_tools.insert(it, tool);
        save_order();
    } else {
        click(id);
        return;
    }
    layout();
    Refresh();
}

void ToolRail::show_context(int index)
{
    if (index == MORE) {
        show_more();
        return;
    }
    wxMenu    menu;
    const int id = wxWindow::NewControlId(2);
    menu.Append(id, _L("Move below \"More\""));
    if (on_swap_sides) menu.Append(id + 1, _L("Swap sides"));
    const int choice = GetPopupMenuSelectionFromUser(menu);
    if (choice == id + 1 && on_swap_sides) on_swap_sides();
    if (choice != id) return;
    m_tools[index].more = true;
    save_order();
    layout();
    Refresh();
}

wxBitmap ToolRail::icon(const std::string &name, const wxColour &color)
{
    const std::string key = name + color.GetAsString(wxC2S_HTML_SYNTAX).ToStdString();
    auto              it  = m_icons.find(key);
    if (it == m_icons.end()) {
        wxBitmap bitmap = create_scaled_bitmap("werkzeug_" + name, this, ICON);
#ifdef __APPLE__
        const double scale = bitmap.GetScaleFactor();
#endif
        wxImage image = bitmap.ConvertToImage();
        if (image.IsOk() && image.HasAlpha()) { // line icons: the shape is in the alpha channel
            unsigned char *rgb = image.GetData();
            for (int i = 0; i < image.GetWidth() * image.GetHeight(); ++i) {
                rgb[3 * i]     = color.Red();
                rgb[3 * i + 1] = color.Green();
                rgb[3 * i + 2] = color.Blue();
            }
#ifdef __APPLE__
            bitmap = wxBitmap(image, -1, scale);
#else
            bitmap = wxBitmap(image);
#endif
        }
        it = m_icons.emplace(key, bitmap).first;
    }
    return it->second;
}

void ToolRail::on_paint(wxPaintEvent &)
{
    wxAutoBufferedPaintDC dc(this);
    const bool     dark   = wxGetApp().dark_mode();
    auto           color  = [](const wxColour &c) { return StateColor::darkModeColorFor(c); };
    const wxColour text   = color(ThemeColor::TextPrimary), accent = color(ThemeColor::BrandGreen);
    const wxColour faint  = dark ? wxColour(98, 106, 102) : wxColour(176, 182, 179);
    dc.SetBackground(wxBrush(dark ? wxColour(30, 33, 32) : wxColour(238, 240, 239))); // the colour of the 3D view
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;

    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->SetBrush(wxBrush(color(ThemeColor::White)));
    gc->DrawRoundedRectangle(m_card.x, m_card.y, m_card.width, m_card.height, FromDIP(13));

    auto draw = [&](const wxRect &r, const std::string &picture, wxString label, bool enabled, bool pressed, bool hover) {
        if (pressed || hover) {
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(wxBrush(color(pressed ? ThemeColor::LightGreen : ThemeColor::Grey250)));
            gc->DrawRoundedRectangle(r.x, r.y + 1, r.width, r.height - 2, FromDIP(9));
        }
        const wxColour c    = pressed ? accent : enabled ? text : faint;
        const double   size = FromDIP(ICON);
        gc->DrawBitmap(icon(picture, c), r.x + (r.width - size) / 2, r.y + FromDIP(7), size, size);
        gc->SetFont(Label::Body_11, c);
        double tw = 0, th = 0;
        gc->GetTextExtent(label, &tw, &th);
        const double room = r.width + FromDIP(6); // up to the edge of the card
        if (tw > room) {
            gc->SetFont(Label::Body_10, c);
            gc->GetTextExtent(label, &tw, &th);
        }
        while (tw > room && label.length() > 2) {
            label = label.Left(label.length() - 2) + wxString::FromUTF8("\u2026");
            gc->GetTextExtent(label, &tw, &th);
        }
        gc->DrawText(label, r.x + (r.width - tw) / 2, r.y + FromDIP(33));
    };

    for (size_t i = 0; i < m_tools.size(); ++i) {
        const Tool &tool = m_tools[i];
        if (tool.rect.IsEmpty() || (m_dragging && int(i) == m_down)) continue;
        draw(tool.rect, tool.icon, tool.label, tool.state.enabled, tool.state.pressed, int(i) == m_hover && tool.state.enabled && !m_dragging);
    }
    draw(m_more_rect, "more", _L("More"), true, false, m_hover == MORE && !m_dragging);

    if (m_dragging && m_down >= 0 && m_down < int(m_tools.size())) {
        int y = m_more_rect.y; // where the tool lands
        for (int i = m_drop; i < int(m_tools.size()); ++i)
            if (!m_tools[i].rect.IsEmpty()) {
                y = m_tools[i].rect.y;
                break;
            }
        gc->SetPen(wxPen(accent, FromDIP(2)));
        gc->StrokeLine(m_more_rect.x + FromDIP(4), y, m_more_rect.GetRight() - FromDIP(4), y);
        wxRect r = m_tools[m_down].rect;
        r.y      = m_drag_y - r.height / 2;
        gc->SetBrush(wxBrush(color(ThemeColor::Grey250)));
        gc->DrawRoundedRectangle(r.x, r.y, r.width, r.height, FromDIP(9));
        draw(r, m_tools[m_down].icon, m_tools[m_down].label, true, false, false);
    }
}

}} // namespace Slic3r::GUI
