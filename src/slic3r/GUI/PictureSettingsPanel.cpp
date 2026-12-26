#include "PictureSettingsPanel.hpp"

#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>

#include <boost/any.hpp>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/image.h>

#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/Utils.hpp"

#include "Field.hpp"
#include "GUI.hpp"
#include "GUI_App.hpp"
#include "I18N.hpp"
#include "Tab.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"

namespace Slic3r { namespace GUI {

namespace {

// Pictures are 264 x 184 px, i.e. 2x for the 132 x 92 tile area.
constexpr double PICTURE_RATIO = 184.0 / 264.0;

const wxBitmap &load_picture(const std::string &name)
{
    static std::map<std::string, wxBitmap> cache;
    const std::string file = "bilder/" + name + (wxGetApp().dark_mode() ? "_dark.png" : ".png");
    auto it = cache.find(file);
    if (it == cache.end()) {
        wxBitmap    bitmap;
        wxImage     image;
        const wxString path = from_u8(Slic3r::var(file));
        if (wxFileExists(path) && image.LoadFile(path, wxBITMAP_TYPE_PNG))
            bitmap = wxBitmap(image);
        it = cache.emplace(file, bitmap).first;
    }
    return it->second;
}

// Every infill pattern is shown by the closest of the drawn families.
std::string pattern_picture(InfillPattern pattern)
{
    switch (pattern) {
    case ipGyroid: return "gyro";
    case ipHoneycomb:
    case ip3DHoneycomb: return "honey";
    case ipCubic:
    case ipAdaptiveCubic:
    case ipSupportCubic:
    case ipTriangles:
    case ipStars: return "tri";
    case ipLightning: return "blitz";
    case ipConcentric:
    case ipConcentricInternal:
    case ipFloatingConcentric:
    case ipArchimedeanChords:
    case ipOctagramSpiral: return "conc";
    case ipRectilinear:
    case ipAlignedRectilinear:
    case ipLine:
    case ipMonotonic:
    case ipMonotonicLine:
    case ipZigZag:
    case ipCrossZag:
    case ipLockedZag: return "line";
    default: return "grid";
    }
}

int nearest(double value, std::initializer_list<int> steps)
{
    int best = *steps.begin();
    for (int step : steps)
        if (std::abs(step - value) < std::abs(best - value)) best = step;
    return best;
}

bool same(double a, double b) { return std::abs(a - b) < 1e-4; }

// Deferred: applying a value may rebuild the page and with it the panel that was clicked.
void set_options(Tab *tab, std::vector<std::pair<std::string, boost::any>> values)
{
    wxTheApp->CallAfter([tab, values = std::move(values)]() {
        for (const auto &[key, value] : values) {
            Field *field = tab->get_field(key);
            if (field == nullptr) return;
            field->set_value(value, false);
            field->field_changed();
        }
    });
}

} // namespace

PictureSettingsPanel::PictureSettingsPanel(wxWindow *parent, Tab *tab, const wxString &page_title)
    : wxPanel(parent, wxID_ANY), m_tab(tab), m_page_title(page_title)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);

    Bind(wxEVT_PAINT, &PictureSettingsPanel::on_paint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        layout_tiles();
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_MOTION, [this](wxMouseEvent &evt) {
        const int old_section = m_hover_section, old_tile = m_hover_tile;
        const bool on_tile = hit(evt.GetPosition()) != nullptr;
        if (old_section != m_hover_section || old_tile != m_hover_tile) {
            SetCursor(on_tile ? wxCURSOR_HAND : wxCURSOR_ARROW);
            Refresh();
        }
        evt.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &evt) {
        m_hover_section = m_hover_tile = -1;
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &evt) {
        if (Tile *tile = hit(evt.GetPosition()); tile != nullptr && !tile->selected && tile->apply) {
            auto apply = tile->apply;
            apply();
        }
    });

    update_from_config();
}

int PictureSettingsPanel::tile_height() const { return FromDIP(122); }

void PictureSettingsPanel::add_section(const wxString &title, std::vector<Tile> tiles, const wxString &note)
{
    m_sections.push_back({title, note, std::move(tiles)});
}

void PictureSettingsPanel::build_quality()
{
    const DynamicPrintConfig &config = *m_tab->get_config();

    if (m_tab->get_field("layer_height") != nullptr) {
        // 30 / 50 / 70 % of the nozzle: 0.12 / 0.20 / 0.28 mm for the 0.4 mm nozzle
        double nozzle = 0.4;
        if (const auto *diameters = wxGetApp().preset_bundle->printers.get_edited_preset().config.option<ConfigOptionFloats>("nozzle_diameter");
            diameters != nullptr && !diameters->values.empty())
            nozzle = diameters->values.front();
        const double current = config.opt_float("layer_height");
        std::vector<Tile> tiles;
        for (const auto &[factor, picture, title] : {std::make_tuple(0.3, "schicht_fein", _L("Fine")),
                                                     std::make_tuple(0.5, "schicht_normal", _L("Normal")),
                                                     std::make_tuple(0.7, "schicht_schnell", _L("Fast"))}) {
            const double   height = std::round(nozzle * factor * 100.) / 100.;
            const wxString text   = double_to_string(height, 2);
            Tab *          tab    = m_tab;
            tiles.push_back({picture, title, text + " mm", same(current, height),
                             [tab, text]() { set_options(tab, {{"layer_height", boost::any(text)}}); }});
        }
        add_section(_L("Layer height"), std::move(tiles));
    }

    if (m_tab->get_field("seam_position") != nullptr) {
        const auto current = config.opt_enum<SeamPosition>("seam_position");
        std::vector<Tile> tiles;
        for (const auto &[value, picture, title] : {std::make_tuple(spAligned, "naht_ausgerichtet", _L("Aligned")),
                                                    std::make_tuple(spRear, "naht_hinten", _L("Back")),
                                                    std::make_tuple(spRandom, "naht_zufall", _L("Random"))}) {
            Tab *     tab = m_tab;
            const int v   = int(value);
            tiles.push_back({picture, title, "", current == value, [tab, v]() { set_options(tab, {{"seam_position", boost::any(v)}}); }});
        }
        add_section(_L("Seam"), std::move(tiles));
    }

    if (m_tab->get_field("ironing_type") != nullptr) {
        const auto current = config.opt_enum<IroningType>("ironing_type");
        Tab *      tab     = m_tab;
        add_section(_L("Top surface"),
                    {{"oben_normal", _L("Normal"), "", current == IroningType::NoIroning,
                      [tab]() { set_options(tab, {{"ironing_type", boost::any(int(IroningType::NoIroning))}}); }},
                     {"oben_glatt", _L("Ironed"), _L("takes longer"), current != IroningType::NoIroning,
                      [tab]() { set_options(tab, {{"ironing_type", boost::any(int(IroningType::TopSurfaces))}}); }}});
    }
}

void PictureSettingsPanel::build_strength(bool simple)
{
    const DynamicPrintConfig &config = *m_tab->get_config();
    // the "Frequent" page of the object settings has no pattern field
    if (m_tab->get_field("wall_loops") == nullptr || m_tab->get_field("sparse_infill_density") == nullptr) return;

    const auto        pattern = config.opt_enum<InfillPattern>("sparse_infill_pattern");
    const int         loops   = config.opt_int("wall_loops");
    const double      density = config.option<ConfigOptionPercent>("sparse_infill_density")->value;
    const std::string family  = pattern_picture(pattern);
    Tab *             tab     = m_tab;

    wxString pattern_name;
    if (const ConfigOptionDef *def = print_config_def.get("sparse_infill_pattern"); def != nullptr && def->enum_keys_map != nullptr) {
        for (size_t i = 0; i < def->enum_values.size() && i < def->enum_labels.size(); ++i) {
            auto it = def->enum_keys_map->find(def->enum_values[i]);
            if (it != def->enum_keys_map->end() && it->second == int(pattern)) pattern_name = _L(def->enum_labels[i]);
        }
    }
    auto density_picture = [&family](int walls, double percent) {
        return "dichte_" + family + "_" + std::to_string(nearest(walls, {2, 3, 5})) + "_" + std::to_string(nearest(percent, {10, 15, 25, 40}));
    };

    if (!simple) {
        m_live_picture = from_u8(density_picture(loops, density));
        m_live_text    = pattern_name + ", " + double_to_string(density, 1) + " %\n" + wxString::Format("%s: %d", _L("Wall loops"), loops);
        return;
    }

    const auto *spiral = config.option<ConfigOptionBool>("spiral_mode");
    const wxString note = spiral != nullptr && spiral->value ? _L("Not used in spiral vase mode") : wxString();

    std::vector<Tile> tiles;
    bool              listed = false;
    for (const auto &[value, title] : {std::make_pair(ipGrid, _L("Grid")), std::make_pair(ipGyroid, _L("Gyroid")),
                                       std::make_pair(ipHoneycomb, _L("Honeycomb")), std::make_pair(ipTriangles, _L("Triangles"))}) {
        const int v = int(value);
        listed |= pattern == value;
        tiles.push_back({"muster_" + pattern_picture(value), title, "", pattern == value,
                         [tab, v]() { set_options(tab, {{"sparse_infill_pattern", boost::any(v)}}); }});
    }
    if (!listed) // any other pattern chosen in the list below takes the last tile
        tiles.back() = {"muster_" + family, pattern_name, "", true, nullptr};
    if (m_tab->get_field("sparse_infill_pattern") != nullptr)
        add_section(_L("Sparse infill pattern"), std::move(tiles), note);

    tiles.clear();
    for (const auto &[count, title] : {std::make_pair(2, _L("Light")), std::make_pair(3, _L("Medium")), std::make_pair(5, _L("Robust"))}) {
        const int n = count;
        tiles.push_back({"wand_" + family + "_" + std::to_string(n), title, wxString::Format(_L("%d lines"), n), loops == n,
                         [tab, n]() { set_options(tab, {{"wall_loops", boost::any(n)}}); }});
    }
    add_section(_L("Walls"), std::move(tiles), note);

    tiles.clear();
    for (const auto &[percent, title] : {std::make_pair(10, _L("Light")), std::make_pair(15, _L("Medium")), std::make_pair(40, _L("Robust"))}) {
        const wxString text = wxString::Format("%d", percent);
        tiles.push_back({density_picture(loops, percent), title, text + " %", same(density, percent),
                         [tab, text]() { set_options(tab, {{"sparse_infill_density", boost::any(text)}}); }});
    }
    add_section(_L("Infill"), std::move(tiles), note);
}

void PictureSettingsPanel::build_support()
{
    const DynamicPrintConfig &config = *m_tab->get_config();
    Tab *                     tab    = m_tab;

    if (m_tab->get_field("enable_support") != nullptr) {
        const bool enabled = config.opt_bool("enable_support");
        const auto type    = config.opt_enum<SupportType>("support_type");
        const bool tree    = type == stTreeAuto || type == stTree;
        auto       choose  = [tab](SupportType t) {
            return [tab, t]() { set_options(tab, {{"enable_support", boost::any(true)}, {"support_type", boost::any(int(t))}}); };
        };
        const Tile off{"stuetzen_aus", _L("Without"), "", !enabled, [tab]() { set_options(tab, {{"enable_support", boost::any(false)}}); }};
        if (m_tab->get_field("support_type") != nullptr)
            add_section(_L("Support"), {off,
                                        {"stuetzen_normal", _L("Normal"), "", enabled && !tree, choose(stNormalAuto)},
                                        {"stuetzen_baum", _L("Tree"), "", enabled && tree, choose(stTreeAuto)}});
        else // only on / off is available here, the type stays as it is
            add_section(_L("Support"), {off,
                                        {tree ? "stuetzen_baum" : "stuetzen_normal", _L("On"), "", enabled,
                                         [tab]() { set_options(tab, {{"enable_support", boost::any(true)}}); }}});
    }

    if (m_tab->get_field("raft_layers") != nullptr) {
        const int layers = config.opt_int("raft_layers");
        add_section(_L("Raft"),
                    {{"haftung_ohne", _L("Without"), "", layers == 0, [tab]() { set_options(tab, {{"raft_layers", boost::any(0)}}); }},
                     {"haftung_floss", _L("Raft"), wxString::Format(_L("%d layers"), layers > 0 ? layers : 3), layers > 0,
                      [tab]() { set_options(tab, {{"raft_layers", boost::any(3)}}); }}});
    }
}

void PictureSettingsPanel::build_others()
{
    const DynamicPrintConfig &config = *m_tab->get_config();
    Tab *                     tab    = m_tab;

    if (m_tab->get_field("brim_type") != nullptr) {
        const auto        current = config.opt_enum<BrimType>("brim_type");
        std::vector<Tile> tiles;
        for (const auto &[value, picture, title] : {std::make_tuple(btNoBrim, "haftung_ohne", _L("Without")),
                                                    std::make_tuple(btAutoBrim, "haftung_auto", _L("Auto")),
                                                    std::make_tuple(btOuterOnly, "haftung_rand", _L("Brim"))}) {
            const int v = int(value);
            tiles.push_back({picture, title, "", current == value, [tab, v]() { set_options(tab, {{"brim_type", boost::any(v)}}); }});
        }
        add_section(_L("Bed adhesion"), std::move(tiles));
    }

    std::vector<Tile> tiles;
    if (m_tab->get_field("fuzzy_skin") != nullptr) {
        const auto current = config.opt_enum<FuzzySkinType>("fuzzy_skin");
        const bool on      = current != FuzzySkinType::None && current != FuzzySkinType::Disabled_fuzzy;
        const int  target  = int(on ? FuzzySkinType::None : FuzzySkinType::External);
        tiles.push_back({"extra_rau", _L("Fuzzy skin"), on ? _L("On") : _L("Off"), on,
                         [tab, target]() { set_options(tab, {{"fuzzy_skin", boost::any(target)}}); }});
    }
    if (m_tab->get_field("spiral_mode") != nullptr) {
        const bool on = config.opt_bool("spiral_mode");
        tiles.push_back({"extra_vase", _L("Spiral vase"), on ? _L("On") : _L("Off"), on,
                         [tab, on]() { set_options(tab, {{"spiral_mode", boost::any(!on)}}); }});
    }
    if (m_tab->get_field("print_sequence") != nullptr) {
        const bool on     = config.opt_enum<PrintSequence>("print_sequence") == PrintSequence::ByObject;
        const int  target = int(on ? PrintSequence::ByLayer : PrintSequence::ByObject);
        tiles.push_back({"extra_einzeln", _L("By object"), on ? _L("On") : _L("Off"), on,
                         [tab, target]() { set_options(tab, {{"print_sequence", boost::any(target)}}); }});
    }
    if (!tiles.empty()) add_section(_L("Extras"), std::move(tiles));
}

void PictureSettingsPanel::update_from_config()
{
    m_sections.clear();
    m_live_picture.clear();
    m_live_text.clear();

    const bool simple = wxGetApp().get_mode() == comSimple;
    if (m_page_title == "Strength")
        build_strength(simple);
    else if (simple) {
        if (m_page_title == "Quality")
            build_quality();
        else if (m_page_title == "Support")
            build_support();
        else if (m_page_title == "Others")
            build_others();
        else if (m_page_title == "Frequent") { // object and part selection
            build_strength(true);
            build_support();
        }
    }

    int height = 0;
    if (!m_live_picture.empty())
        height = FromDIP(104);
    else if (!m_sections.empty())
        height = int(m_sections.size()) * (FromDIP(30) + tile_height()) + FromDIP(6);
    const bool show = height > 0;
    if (show != IsShown() || height != GetMinSize().y) {
        SetMinSize(wxSize(-1, height));
        Show(show);
        if (GetParent() != nullptr) {
            GetParent()->Layout();
            GetParent()->FitInside();
        }
    }
    layout_tiles();
    Refresh();
}

void PictureSettingsPanel::layout_tiles()
{
    const int margin = FromDIP(12), gap = FromDIP(8), head = FromDIP(30);
    const int width = GetClientSize().x - 2 * margin;
    int       y     = 0;
    for (Section &section : m_sections) {
        section.top       = y;
        const int columns = std::max<int>(3, int(section.tiles.size()));
        const int w       = std::max(1, (width - (columns - 1) * gap) / columns);
        for (size_t i = 0; i < section.tiles.size(); ++i)
            section.tiles[i].rect = wxRect(margin + int(i) * (w + gap), y + head, w, tile_height() - FromDIP(6));
        y += head + tile_height();
    }
}

PictureSettingsPanel::Tile *PictureSettingsPanel::hit(const wxPoint &pos)
{
    m_hover_section = m_hover_tile = -1;
    for (size_t s = 0; s < m_sections.size(); ++s) {
        if (!m_sections[s].note.empty()) continue;
        for (size_t t = 0; t < m_sections[s].tiles.size(); ++t)
            if (m_sections[s].tiles[t].rect.Contains(pos)) {
                m_hover_section = int(s);
                m_hover_tile    = int(t);
                return &m_sections[s].tiles[t];
            }
    }
    return nullptr;
}

void PictureSettingsPanel::on_paint(wxPaintEvent &)
{
    wxAutoBufferedPaintDC dc(this);
    auto color = [](const wxColour &c) { return StateColor::darkModeColorFor(c); };
    const wxColour background = color(ThemeColor::White);
    dc.SetBackground(wxBrush(background));
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;

    const wxColour text = color(ThemeColor::TextPrimary), muted = color(wxColour("#6B6B6A")), accent = color(ThemeColor::BrandGreen);

    auto draw_text = [&gc](wxString s, const wxFont &font, const wxColour &c, double x, double y, double w, bool center) {
        gc->SetFont(font, c);
        double tw = 0, th = 0;
        gc->GetTextExtent(s, &tw, &th);
        if (tw > w) {
            while (s.length() > 1 && tw > w) {
                s.RemoveLast();
                gc->GetTextExtent(s + wxString::FromUTF8("\u2026"), &tw, &th);
            }
            s += wxString::FromUTF8("\u2026");
        }
        gc->DrawText(s, center ? x + (w - tw) / 2 : x, y);
        return th;
    };

    if (!m_live_picture.empty()) {
        const double m = FromDIP(12), w = GetClientSize().x - 2 * m, h = FromDIP(96);
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(wxBrush(color(ThemeColor::Grey250)));
        gc->DrawRoundedRectangle(m, FromDIP(4), w, h, FromDIP(10));
        const double pw = FromDIP(122);
        if (const wxBitmap &bitmap = load_picture(into_u8(m_live_picture)); bitmap.IsOk())
            gc->DrawBitmap(bitmap, m + FromDIP(4), FromDIP(4) + (h - pw * PICTURE_RATIO) / 2, pw, pw * PICTURE_RATIO);
        const double x = m + pw + FromDIP(16), tw = w - pw - FromDIP(24);
        double       y = FromDIP(24);
        y += draw_text(_L("Current settings"), Label::Head_14, text, x, y, tw, false) + FromDIP(4);
        y += draw_text(m_live_text.BeforeFirst('\n'), Label::Body_13, muted, x, y, tw, false) + FromDIP(2);
        draw_text(m_live_text.AfterFirst('\n'), Label::Body_13, muted, x, y, tw, false);
        return;
    }

    for (size_t s = 0; s < m_sections.size(); ++s) {
        const Section &section = m_sections[s];
        const double   margin  = FromDIP(12);
        draw_text(section.note.empty() ? section.title : section.title + wxString::FromUTF8(" \u00b7 ") + section.note, Label::Head_14, text,
                  margin, section.top + FromDIP(8), GetClientSize().x - 2 * margin, false);
        for (size_t t = 0; t < section.tiles.size(); ++t) {
            const Tile &tile  = section.tiles[t];
            const bool  hover = int(s) == m_hover_section && int(t) == m_hover_tile;
            const bool  on    = tile.selected && section.note.empty();
            const double x = tile.rect.x + 1, y = tile.rect.y + 1, w = tile.rect.width - 2, h = tile.rect.height - 2;
            gc->SetPen(on ? wxPen(accent, FromDIP(2)) : hover ? wxPen(color(ThemeColor::Grey400), 1) : *wxTRANSPARENT_PEN);
            gc->SetBrush(wxBrush(color(on ? ThemeColor::LightGreen : ThemeColor::Grey250)));
            gc->DrawRoundedRectangle(x, y, w, h, FromDIP(9));
            const double pw = std::min<double>(w - FromDIP(4), FromDIP(104)), ph = pw * PICTURE_RATIO;
            if (const wxBitmap &bitmap = load_picture(tile.picture); bitmap.IsOk())
                gc->DrawBitmap(bitmap, x + (w - pw) / 2, y + FromDIP(3) + (FromDIP(74) - ph) / 2, pw, ph);
            double ty = y + FromDIP(tile.detail.empty() ? 84 : 77);
            ty += draw_text(tile.title, Label::Head_12, on ? accent : text, x + FromDIP(3), ty, w - FromDIP(6), true);
            if (!tile.detail.empty()) draw_text(tile.detail, Label::Body_12, muted, x + FromDIP(3), ty, w - FromDIP(6), true);
        }
        if (!section.note.empty()) { // inactive: veil the tiles
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(wxBrush(wxColour(background.Red(), background.Green(), background.Blue(), 170)));
            gc->DrawRectangle(0, section.top + FromDIP(30), GetClientSize().x, tile_height());
        }
    }
}

}} // namespace Slic3r::GUI
