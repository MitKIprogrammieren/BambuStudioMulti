#include "PrinterPicturePanel.hpp"

#include <algorithm>
#include <map>
#include <memory>

#include <boost/filesystem.hpp>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/image.h>

#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/Thread.hpp"
#include "libslic3r/Utils.hpp"

#include "DeviceCore/DevManager.h"
#include "DeviceManager.hpp"
#include "slic3r/Utils/NetworkAgent.hpp"
#include "GUI.hpp"
#include "GUI_App.hpp"
#include "I18N.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"

namespace Slic3r { namespace GUI {

namespace {

constexpr int DETAILS     = 1000; // hit() result for the line below the tiles
constexpr int ROW_HEIGHT  = 60;
constexpr int PHOTO_HEIGHT = 32;
constexpr int LINE_HEIGHT = 26;
constexpr const char *DETAILS_KEY = "printer_details_open";

const wxBitmap &load_picture(const std::string &path)
{
    static std::map<std::string, wxBitmap> cache;
    auto it = cache.find(path);
    if (it == cache.end()) {
        wxBitmap bitmap;
        wxImage  image;
        if (!path.empty() && image.LoadFile(from_u8(path), wxBITMAP_TYPE_PNG)) bitmap = wxBitmap(image);
        it = cache.emplace(path, bitmap).first;
    }
    return it->second;
}

// Photo of the model as shipped with the printer profiles, otherwise the small preview.
std::string picture_path(MachineObject *obj)
{
    boost::system::error_code ec;
    const std::string cover = Slic3r::resources_dir() + "/profiles/BBL/" + into_u8(obj->get_printer_type_display_str()) + "_cover.png";
    if (boost::filesystem::exists(cover, ec)) return cover;
    const std::string preview = Slic3r::var("printer_preview_" + obj->get_show_printer_type() + ".png");
    if (boost::filesystem::exists(preview, ec)) return preview;
    return Slic3r::var("printer_placeholder.png");
}

} // namespace

PrinterPicturePanel::PrinterPicturePanel(wxWindow *parent) : wxPanel(parent, wxID_ANY), m_timer(this)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(-1, 0));
    Hide(); // until the printer list is known

    Bind(wxEVT_PAINT, &PrinterPicturePanel::on_paint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        layout_tiles();
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_MOTION, [this](wxMouseEvent &evt) {
        const int hover = hit(evt.GetPosition());
        if (hover != m_hover) {
            m_hover = hover;
            SetCursor(hover >= 0 ? wxCURSOR_HAND : wxCURSOR_ARROW);
            if (hover == DETAILS)
                SetToolTip(_L("Printer profile, build plate, nozzle and AMS"));
            else if (hover >= 0) {
                const wxString plates = m_tiles[hover].plates.empty() ? wxString() : _L("Plate") + " " + m_tiles[hover].plates + "\n";
                SetToolTip(plates + (PartPlate::printer_per_plate_enabled() ? _L("Click to assign this printer to the current plate. Click again to remove it.") :
                                                                              _L("Click to use this printer for the project.")));
            } else
                UnsetToolTip();
            Refresh();
        }
        evt.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &evt) {
        m_hover = -1;
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &evt) {
        const int i = hit(evt.GetPosition());
        if (i == DETAILS) {
            CallAfter([this]() {
                wxGetApp().app_config->set_bool(DETAILS_KEY, !details_open());
                if (on_details_change) on_details_change();
                Refresh();
            });
        } else if (i >= 0) {
            const Tile tile = m_tiles[i];
            CallAfter([this, tile]() { click(tile); });
        }
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
        if (m_ticks++ % 20 == 3) refresh_online_state();
        update_printers();
    });
    m_timer.Start(1000);
}

bool PrinterPicturePanel::details_open() const { return wxGetApp().app_config->get_bool(DETAILS_KEY); }

int PrinterPicturePanel::columns() const { return GetClientSize().x >= FromDIP(380) ? 4 : 3; }

int PrinterPicturePanel::rows() const { return (int(m_tiles.size()) + columns() - 1) / columns(); }

wxString PrinterPicturePanel::summary() const
{
    PresetBundle *bundle = wxGetApp().preset_bundle;
    if (bundle == nullptr) return {};
    // e.g. "Bambu Lab H2C 0.4 nozzle": the name already contains model and nozzle
    return from_u8(bundle->printers.get_selected_preset().label(false));
}

// The online state of the account's printers only comes with the printer list, which the original
// app fetches when a printer menu is opened. The pictures are always visible, so ask regularly.
void PrinterPicturePanel::refresh_online_state()
{
    if (!IsShownOnScreen() || !wxGetApp().is_user_login() || wxGetApp().getAgent() == nullptr) return;
    if (!m_query_running) m_query_running = std::make_shared<bool>(false);
    if (*m_query_running) return;
    *m_query_running = true;
    std::weak_ptr<bool> alive = m_query_running; // expires with this panel
    Slic3r::create_thread([alive]() {
        unsigned int  http_code = 0;
        std::string   body;
        NetworkAgent *agent  = wxGetApp().getAgent();
        const int     result = agent ? agent->get_user_print_info(&http_code, &body) : -1;
        wxGetApp().CallAfter([alive, result, body]() {
            auto running = alive.lock();
            if (!running) return;
            *running           = false;
            DeviceManager *dev = wxGetApp().getDeviceManager();
            if (result == 0 && dev != nullptr && wxGetApp().is_user_login()) dev->parse_user_print_info(body);
        });
    }).detach();
}

std::vector<PrinterPicturePanel::Tile> PrinterPicturePanel::collect() const
{
    std::vector<Tile> tiles;
    Plater *          plater = wxGetApp().plater();
    DeviceManager *   dev    = wxGetApp().getDeviceManager();
    if (plater == nullptr || dev == nullptr || wxGetApp().preset_bundle == nullptr) return tiles;

    const bool         per_plate = PartPlate::printer_per_plate_enabled();
    PartPlateList &    plates    = plater->get_partplate_list();
    PartPlate *        current   = plates.get_curr_plate();
    PresetBundle *     bundle    = wxGetApp().preset_bundle;
    const std::string  model     = bundle->printers.get_selected_preset().get_current_printer_type(bundle);
    int                match     = -1; // switch off: exactly one tile is highlighted

    for (const auto &[dev_id, obj] : dev->get_my_machine_list()) {
        if (obj == nullptr) continue;
        Tile tile;
        tile.dev_id   = dev_id;
        tile.dev_name = obj->get_dev_name();
        tile.picture  = picture_path(obj);
        // printers in the own network announce themselves, which is faster than the account's list
        MachineObject *local = dev->get_local_machine(dev_id);
        tile.online          = obj->is_online() || (local != nullptr && local->is_online());
        if (!tile.online)
            tile.status.clear(); // the grey dot and the pale picture say it
        else if (obj->is_in_printing())
            tile.status = obj->mc_print_percent > 0 ? wxString::Format("%d %%", obj->mc_print_percent) : _L("Printing");

        if (per_plate) {
            wxString numbers;
            for (PartPlate *plate : plates.get_plate_list())
                if (plate != nullptr && plate->get_assigned_dev_id() == dev_id)
                    numbers += (numbers.empty() ? "" : ", ") + wxString::Format("%d", plate->get_index() + 1);
            tile.plates = numbers; // the number alone leaves the picture visible, the tooltip says what it is
            tile.selected = current != nullptr && current->get_assigned_dev_id() == dev_id;
        } else if (obj->get_show_printer_type() == model && (match < 0 || dev_id == m_last_choice))
            match = int(tiles.size());
        tiles.push_back(std::move(tile));
    }
    if (match >= 0) tiles[match].selected = true;
    return tiles;
}

void PrinterPicturePanel::update_printers()
{
    std::vector<Tile> tiles = collect();
    const wxString line = summary();
    if (tiles == m_tiles && line == m_summary) return;
    m_summary = line;
    const size_t old_count = m_tiles.size();
    m_tiles                = std::move(tiles);
    m_hover                = -1;
    if (old_count != m_tiles.size()) {
        SetMinSize(wxSize(-1, m_tiles.empty() ? 0 : rows() * FromDIP(ROW_HEIGHT) + FromDIP(LINE_HEIGHT)));
        Show(!m_tiles.empty());
        if ((old_count == 0) != m_tiles.empty() && on_details_change) on_details_change();
        // content panel, scrolled area, sidebar
        wxWindow *window = GetParent();
        for (int i = 0; i < 3 && window != nullptr; ++i, window = window->GetParent()) {
            window->InvalidateBestSize();
            window->Layout();
        }
    }
    layout_tiles();
    Refresh();
}

void PrinterPicturePanel::layout_tiles()
{
    if (m_tiles.empty()) return;
    const int margin = FromDIP(8), gap = FromDIP(6), row = FromDIP(ROW_HEIGHT), count = columns();
    const int width  = std::max(1, (GetClientSize().x - 2 * margin - (count - 1) * gap) / count);
    for (size_t i = 0; i < m_tiles.size(); ++i)
        m_tiles[i].rect = wxRect(margin + int(i) % count * (width + gap), int(i) / count * row + FromDIP(3), width, row - FromDIP(6));
    m_details_rect = wxRect(margin, rows() * row + FromDIP(1), GetClientSize().x - 2 * margin, FromDIP(LINE_HEIGHT - 2));
    // three or four columns, depending on the width of the sidebar
    const int height = rows() * row + FromDIP(LINE_HEIGHT);
    if (GetMinSize().y != height) {
        SetMinSize(wxSize(-1, height));
        CallAfter([this]() {
            wxWindow *window = GetParent();
            for (int i = 0; i < 2 && window != nullptr; ++i, window = window->GetParent()) {
                window->InvalidateBestSize();
                window->Layout();
            }
        });
    }
}

int PrinterPicturePanel::hit(const wxPoint &pos) const
{
    if (!m_tiles.empty() && m_details_rect.Contains(pos)) return DETAILS;
    for (size_t i = 0; i < m_tiles.size(); ++i)
        if (m_tiles[i].rect.Contains(pos)) return int(i);
    return -1;
}

void PrinterPicturePanel::click(const Tile &tile)
{
    Plater *plater = wxGetApp().plater();
    if (plater == nullptr || plater->is_sending_to_assigned_printers()) return;
    if (PartPlate::printer_per_plate_enabled()) {
        PartPlate *plate = plater->get_partplate_list().get_curr_plate();
        if (plate == nullptr) return;
        if (tile.selected)
            plater->assign_printer_to_plate(plate->get_index(), "", "");
        else
            plater->assign_printer_to_plate(plate->get_index(), tile.dev_id, tile.dev_name);
        plater->set_plater_dirty(true);
    } else {
        m_last_choice = tile.dev_id;
        plater->select_printer_profile_of(tile.dev_id);
    }
    update_printers();
}

void PrinterPicturePanel::on_paint(wxPaintEvent &)
{
    wxAutoBufferedPaintDC dc(this);
    auto color = [](const wxColour &c) { return StateColor::darkModeColorFor(c); };
    dc.SetBackground(wxBrush(color(ThemeColor::White)));
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;

    const wxColour text = color(ThemeColor::TextPrimary), muted = color(wxColour("#6B6B6A")), accent = color(ThemeColor::BrandGreen);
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

    for (size_t i = 0; i < m_tiles.size(); ++i) {
        const Tile & tile = m_tiles[i];
        const double x = tile.rect.x + 1, y = tile.rect.y + 1, w = tile.rect.width - 2, h = tile.rect.height - 2;
        gc->SetPen(tile.selected ? wxPen(accent, FromDIP(2)) : int(i) == m_hover ? wxPen(color(ThemeColor::Grey400), 1) : *wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(color(tile.selected ? ThemeColor::LightGreen : ThemeColor::Grey250)));
        gc->DrawRoundedRectangle(x, y, w, h, FromDIP(10));

        // The photos show dark printers: keep a light backdrop in both themes.
        const double px = x + FromDIP(4), py = y + FromDIP(4), pw = w - FromDIP(8), ph = FromDIP(PHOTO_HEIGHT);
        const wxColour backdrop = wxGetApp().dark_mode() ? wxColour(211, 217, 214) : wxColour(255, 255, 255);
        const wxColour faded    = wxGetApp().dark_mode() ? wxColour(138, 145, 141) : wxColour(238, 240, 239);
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(tile.online ? backdrop : faded));
        gc->DrawRoundedRectangle(px, py, pw, ph, FromDIP(7));
        if (const wxBitmap &bitmap = load_picture(tile.picture); bitmap.IsOk()) {
            const double size = std::min(pw, ph + FromDIP(8)); // the photos have a wide transparent rim
            gc->DrawBitmap(bitmap, px + (pw - size) / 2, py + (ph - size) / 2, size, size);
        }

        double tw = 0, th = 0;
        gc->SetFont(Label::Head_11, tile.selected ? accent : text);
        const double   dot  = FromDIP(6), space = FromDIP(4);
        const wxString name = fit(from_u8(tile.dev_name), w - FromDIP(8) - dot - space);
        gc->GetTextExtent(name, &tw, &th);
        const double sx = x + (w - tw - dot - space) / 2, ty = py + ph + (y + h - py - ph - th) / 2;
        gc->DrawText(name, sx + dot + space, ty);
        gc->SetBrush(wxBrush(tile.online ? accent : color(ThemeColor::Grey500)));
        gc->DrawEllipse(sx, ty + (th - dot) / 2, dot, dot);

        if (!tile.status.empty()) { // printing
            gc->SetFont(Label::Head_10, wxColour(255, 255, 255));
            gc->GetTextExtent(tile.status, &tw, &th);
            const double bh = th + FromDIP(4);
            gc->SetBrush(wxBrush(wxColour(47, 116, 204)));
            gc->DrawRoundedRectangle(px + FromDIP(3), py + ph - bh - FromDIP(3), tw + FromDIP(10), bh, FromDIP(5));
            gc->DrawText(tile.status, px + FromDIP(8), py + ph - bh - FromDIP(1));
        }

        if (!tile.plates.empty()) {
            gc->SetFont(Label::Head_10, wxColour(255, 255, 255));
            const wxString badge = fit(tile.plates, pw - FromDIP(12));
            gc->GetTextExtent(badge, &tw, &th);
            const double bh = th + FromDIP(4), bw = std::max(bh, tw + FromDIP(10));
            gc->SetBrush(wxBrush(tile.selected ? accent : wxColour(89, 96, 92)));
            gc->DrawRoundedRectangle(px + pw - bw - FromDIP(3), py + FromDIP(3), bw, bh, FromDIP(5));
            gc->DrawText(badge, px + pw - FromDIP(3) - (bw + tw) / 2, py + FromDIP(3) + FromDIP(2));
        }
    }

    if (!m_tiles.empty()) {
        const wxRect &r = m_details_rect;
        gc->SetPen(*wxTRANSPARENT_PEN);
        if (m_hover == DETAILS) {
            gc->SetBrush(wxBrush(color(ThemeColor::Grey250)));
            gc->DrawRoundedRectangle(r.x, r.y, r.width, r.height, FromDIP(8));
        }
        double tw = 0, th = 0;
        gc->SetFont(Label::Body_12, muted);
        const wxString title = _L("Profile") + ":";
        gc->GetTextExtent(title, &tw, &th);
        gc->DrawText(title, r.x + FromDIP(6), r.y + (r.height - th) / 2);
        const double left = r.x + FromDIP(12) + tw;
        gc->SetFont(Label::Head_12, text);
        const wxString line = fit(m_summary, r.GetRight() - FromDIP(28) - left);
        gc->GetTextExtent(line, &tw, &th);
        gc->DrawText(line, left, r.y + (r.height - th) / 2);
        const double cx = r.GetRight() - FromDIP(14), cy = r.y + r.height / 2., a = FromDIP(4), up = details_open() ? -1 : 1;
        gc->SetPen(wxPen(muted, FromDIP(2)));
        wxGraphicsPath arrow = gc->CreatePath();
        arrow.MoveToPoint(cx - a, cy - up * a / 2);
        arrow.AddLineToPoint(cx, cy + up * a / 2);
        arrow.AddLineToPoint(cx + a, cy - up * a / 2);
        gc->StrokePath(arrow);
    }
}

}} // namespace Slic3r::GUI
