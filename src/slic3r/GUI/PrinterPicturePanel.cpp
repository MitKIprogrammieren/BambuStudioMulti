#include "PrinterPicturePanel.hpp"

#include <algorithm>
#include <map>
#include <memory>

#include <boost/filesystem.hpp>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/image.h>

#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/Utils.hpp"

#include "DeviceCore/DevManager.h"
#include "DeviceManager.hpp"
#include "GUI.hpp"
#include "GUI_App.hpp"
#include "I18N.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"

namespace Slic3r { namespace GUI {

namespace {

constexpr int COLUMNS = 3;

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
            if (hover >= 0)
                SetToolTip(PartPlate::printer_per_plate_enabled() ? _L("Click to assign this printer to the current plate. Click again to remove it.") :
                                                                    _L("Click to use this printer for the project."));
            else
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
        if (const int i = hit(evt.GetPosition()); i >= 0) {
            const Tile tile = m_tiles[i];
            CallAfter([this, tile]() { click(tile); });
        }
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) { update_printers(); });
    m_timer.Start(1000);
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
        tile.online   = obj->is_online();
        if (!tile.online)
            tile.status = _L("Offline");
        else if (obj->is_in_printing())
            tile.status = obj->mc_print_percent > 0 ? wxString::Format("%s %d %%", _L("Printing"), obj->mc_print_percent) : _L("Printing");
        else
            tile.status = _L("Online");

        if (per_plate) {
            wxString numbers;
            for (PartPlate *plate : plates.get_plate_list())
                if (plate != nullptr && plate->get_assigned_dev_id() == dev_id)
                    numbers += (numbers.empty() ? "" : ", ") + wxString::Format("%d", plate->get_index() + 1);
            if (!numbers.empty()) tile.plates = _L("Plate") + " " + numbers;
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
    if (tiles == m_tiles) return;
    const size_t old_count = m_tiles.size();
    m_tiles                = std::move(tiles);
    m_hover                = -1;
    if (old_count != m_tiles.size()) {
        const int rows = (int(m_tiles.size()) + COLUMNS - 1) / COLUMNS;
        SetMinSize(wxSize(-1, rows * FromDIP(126)));
        Show(rows > 0);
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
    const int margin = FromDIP(8), gap = FromDIP(8), row = FromDIP(126);
    const int columns = std::min<int>(COLUMNS, std::max<int>(1, int(m_tiles.size())));
    const int width   = std::max(1, (GetClientSize().x - 2 * margin - (columns - 1) * gap) / columns);
    for (size_t i = 0; i < m_tiles.size(); ++i)
        m_tiles[i].rect = wxRect(margin + int(i) % columns * (width + gap), int(i) / columns * row + FromDIP(4), width, row - FromDIP(8));
}

int PrinterPicturePanel::hit(const wxPoint &pos) const
{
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
        const double px = x + FromDIP(5), py = y + FromDIP(5), pw = w - FromDIP(10), ph = FromDIP(68);
        const wxColour backdrop = wxGetApp().dark_mode() ? wxColour(211, 217, 214) : wxColour(255, 255, 255);
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(backdrop));
        gc->DrawRoundedRectangle(px, py, pw, ph, FromDIP(7));
        if (const wxBitmap &bitmap = load_picture(tile.picture); bitmap.IsOk()) {
            const double size = std::min(pw, ph + FromDIP(12)); // the photos have a wide transparent rim
            gc->DrawBitmap(bitmap, px + (pw - size) / 2, py + (ph - size) / 2, size, size);
        }
        if (!tile.online) {
            gc->SetBrush(wxBrush(wxColour(backdrop.Red(), backdrop.Green(), backdrop.Blue(), 150)));
            gc->DrawRoundedRectangle(px, py, pw, ph, FromDIP(7));
        }

        double tw = 0, th = 0;
        gc->SetFont(Label::Head_12, tile.selected ? accent : text);
        const wxString name = fit(from_u8(tile.dev_name), w - FromDIP(10));
        gc->GetTextExtent(name, &tw, &th);
        double ty = py + ph + FromDIP(5);
        gc->DrawText(name, x + (w - tw) / 2, ty);
        ty += th + FromDIP(1);

        gc->SetFont(Label::Body_12, muted);
        const double   dot    = FromDIP(7);
        const wxString status = fit(tile.status, w - FromDIP(10) - dot - FromDIP(5));
        gc->GetTextExtent(status, &tw, &th);
        const double sx = x + (w - tw - dot - FromDIP(5)) / 2;
        gc->DrawText(status, sx + dot + FromDIP(5), ty);
        gc->SetBrush(wxBrush(tile.online ? accent : color(ThemeColor::Grey500)));
        gc->DrawEllipse(sx, ty + (th - dot) / 2, dot, dot);

        if (!tile.plates.empty()) {
            gc->SetFont(Label::Head_10, wxColour(255, 255, 255));
            const wxString badge = fit(tile.plates, pw - FromDIP(12));
            gc->GetTextExtent(badge, &tw, &th);
            const double bw = tw + FromDIP(10), bh = th + FromDIP(4);
            gc->SetBrush(wxBrush(tile.selected ? accent : wxColour(89, 96, 92)));
            gc->DrawRoundedRectangle(px + pw - bw - FromDIP(3), py + FromDIP(3), bw, bh, FromDIP(5));
            gc->DrawText(badge, px + pw - bw - FromDIP(3) + FromDIP(5), py + FromDIP(3) + FromDIP(2));
        }
    }
}

}} // namespace Slic3r::GUI
