#include "PictureSettingsPanel.hpp"

#include <algorithm>
#include <array>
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

// Values per nozzle are registered as "key#0". The const overload is named explicitly: a plain 0 would
// also match the overload that takes a Page** (an error for clang, accepted by gcc).
Field *field_of(const Tab *tab, const std::string &key) { return tab->get_field(key, 0); }

// Reads the shown value, so values per nozzle are those of the selected nozzle.
bool read_number(Tab *tab, const std::string &key, double &value)
{
    Field *field = field_of(tab, key);
    if (field == nullptr) return false;
    const boost::any &any = field->get_value();
    if (const int *i = boost::any_cast<int>(&any))
        value = *i;
    else if (const double *d = boost::any_cast<double>(&any))
        value = *d;
    else
        return false;
    return std::isfinite(value);
}

// 1 (slow) to 4 (fast), the colours of the speed pictures
int speed_level(double speed) { return speed < 100. ? 1 : speed < 220. ? 2 : speed < 320. ? 3 : 4; }

bool same(double a, double b) { return std::abs(a - b) < 1e-4; }

// Deferred: applying a value may rebuild the page and with it the panel that was clicked.
void set_options(Tab *tab, std::vector<std::pair<std::string, boost::any>> values)
{
    wxTheApp->CallAfter([tab, values = std::move(values)]() {
        for (const auto &[key, value] : values) {
            Field *field = field_of(tab, key);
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
        const int old_section = m_hover_section, old_tile = m_hover_tile, old_chip = m_hover_chip;
        const bool on_tile = bool(hit(evt.GetPosition()));
        if (old_section != m_hover_section || old_tile != m_hover_tile || old_chip != m_hover_chip) {
            SetCursor(on_tile ? wxCURSOR_HAND : wxCURSOR_ARROW);
            Refresh();
        }
        evt.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &evt) {
        m_hover_section = m_hover_tile = m_hover_chip = -1;
        Refresh();
        evt.Skip();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &evt) {
        if (auto apply = hit(evt.GetPosition()); apply) apply();
    });

    update_from_config();
}

int PictureSettingsPanel::tile_height() const { return FromDIP(122); }

int PictureSettingsPanel::section_height(const Section &section) const
{
    const int head = section.title.empty() ? 0 : FromDIP(30);
    return section.numbers.empty() ? head + tile_height() : head + FromDIP((section.speed_scale ? 188 : 168) + 72 * int(section.numbers.size()));
}

void PictureSettingsPanel::add_section(const wxString &title, std::vector<Tile> tiles, const wxString &note)
{
    Section section;
    section.title = title;
    section.note  = note;
    section.tiles = std::move(tiles);
    m_sections.push_back(std::move(section));
}

void PictureSettingsPanel::add_numbers(const wxString &title, const std::string &picture, std::vector<Number> numbers, const wxString &note)
{
    Section section;
    section.title   = title;
    section.note    = note;
    section.picture = picture;
    section.numbers = std::move(numbers);
    m_sections.push_back(std::move(section));
}

PictureSettingsPanel::Number PictureSettingsPanel::field_number(const std::string &key, const wxString &title, const wxString &unit,
                                                                const std::vector<double> &values, double step, const std::string &follow)
{
    double value = 0., first = 0.;
    read_number(m_tab, key, value);
    const ConfigOptionDef &def    = field_of(m_tab, key)->m_opt;
    const bool             whole  = def.type == coInt || def.type == coInts;
    const bool             linked = !follow.empty() && read_number(m_tab, follow, first) && same(first, value);
    Number result = number(key, title, value, unit, whole, values, step, std::max(0., double(def.min)), def.max);
    if (linked) {
        const Number other = number(follow, title, value, unit, whole, values, step, std::max(0., double(def.min)), def.max);
        for (size_t i = 0; i < result.chips.size(); ++i)
            if (auto a = result.chips[i].apply, b = other.chips[i].apply; a && b) result.chips[i].apply = [a, b]() { b(); a(); };
    }
    return result;
}

PictureSettingsPanel::Number PictureSettingsPanel::number(const std::string &key, const wxString &title, double value, const wxString &unit,
                                                          bool whole, const std::vector<double> &values, double step, double min, double max)
{
    Tab *tab   = m_tab;
    auto apply = [tab, key, whole](double v) -> std::function<void()> {
        const boost::any any = whole ? boost::any(int(std::lround(v))) : boost::any(double_to_string(v));
        return [tab, key, any]() { set_options(tab, {{key, any}}); };
    };
    Number result;
    result.title = title;
    result.value = double_to_string(value) + (unit.empty() ? wxString() : " " + unit);
    for (double v : values) result.chips.push_back({double_to_string(v), same(value, v), apply(v)});
    // without an action (greyed out) at the limits
    result.chips.push_back({wxString::FromUTF8("\u2212"), false, value > min + 1e-6 ? apply(std::max(min, value - step)) : nullptr});
    result.chips.push_back({"+", false, value < max - 1e-6 ? apply(std::min(max, value + step)) : nullptr});
    return result;
}

void PictureSettingsPanel::build_quality()
{
    const DynamicPrintConfig &config = *m_tab->get_config();

    if (m_tab->get_field("layer_height") != nullptr) {
        // 20 / 30 / 40 / 50 / 70 % of the nozzle: 0.08 / 0.12 / 0.16 / 0.20 / 0.28 mm for the 0.4 mm nozzle
        double nozzle = 0.4;
        if (const auto *diameters = wxGetApp().preset_bundle->printers.get_edited_preset().config.option<ConfigOptionFloats>("nozzle_diameter");
            diameters != nullptr && !diameters->values.empty())
            nozzle = diameters->values.front();
        const double        current = config.opt_float("layer_height");
        std::vector<double> heights;
        int                 closest = 0;
        for (double factor : {0.2, 0.3, 0.4, 0.5, 0.7}) {
            heights.push_back(std::round(nozzle * factor * 100.) / 100.);
            if (std::abs(heights.back() - current) < std::abs(heights[closest] - current)) closest = int(heights.size()) - 1;
        }
        add_numbers("", "hoehe_" + std::to_string(closest + 1),
                    {number("layer_height", _L("Layer height"), current, "mm", false, heights, 0.02, 0.02, nozzle)});
    }

    double line_width = 0.;
    if (read_number(m_tab, "line_width", line_width) && m_tab->get_field("outer_wall_line_width") != nullptr) {
        double nozzle = 0.4;
        if (const auto *diameters = wxGetApp().preset_bundle->printers.get_edited_preset().config.option<ConfigOptionFloats>("nozzle_diameter");
            diameters != nullptr && !diameters->values.empty())
            nozzle = diameters->values.front();
        auto scaled = [nozzle](std::initializer_list<double> factors) {
            std::vector<double> widths;
            for (double factor : factors) widths.push_back(std::round(nozzle * factor * 100.) / 100.);
            return widths;
        };
        const std::vector<double> widths = scaled({1.05, 1.125, 1.25, 1.5, 2.}); // 0.42 / 0.45 / 0.50 / 0.60 / 0.80 mm for 0.4 mm
        int                       closest = 0;
        for (size_t i = 0; i < widths.size(); ++i)
            if (std::abs(widths[i] - line_width) < std::abs(widths[closest] - line_width)) closest = int(i);
        add_numbers(_L("Line width"), "linie_" + std::to_string(closest + 1),
                    {field_number("line_width", _L("Default"), "mm", widths, 0.02),
                     field_number("outer_wall_line_width", _L("Outer wall"), "mm", scaled({0.95, 1.05, 1.125, 1.25, 1.5}), 0.02)});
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
    const std::string combined = "kombi_" + family + "_" + std::to_string(std::clamp(loops, 1, 6)) + "_" +
                                 std::to_string(nearest(density, {10, 15, 20, 25, 40, 60}));

    if (!simple) {
        m_live_picture = from_u8(combined);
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

    add_numbers("", combined,
                {number("wall_loops", _L("Walls"), loops, "", true, {2, 3, 4, 5, 6}, 1, 1, 1000),
                 number("sparse_infill_density", _L("Infill"), density, "%", false, {10, 15, 20, 25, 40}, 5, 0, 100)}, note);

    if (m_tab->get_field("top_shell_layers") != nullptr && m_tab->get_field("bottom_shell_layers") != nullptr) {
        const int top = config.opt_int("top_shell_layers"), bottom = config.opt_int("bottom_shell_layers");
        add_numbers("", "decken_" + std::to_string(nearest(top, {0, 1, 2, 3, 4, 5, 6, 8})) + "_" + std::to_string(nearest(bottom, {0, 1, 2, 3, 4, 5, 6, 8})),
                    {number("top_shell_layers", _L("Top layers"), top, "", true, {3, 4, 5, 6, 8}, 1, 0, 1000),
                     number("bottom_shell_layers", _L("Bottom layers"), bottom, "", true, {2, 3, 4, 5, 6}, 1, 0, 1000)}, note);
    }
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

    if (m_tab->get_field("support_threshold_angle") != nullptr && config.opt_bool("enable_support")) {
        const int angle = config.opt_int("support_threshold_angle");
        add_numbers("", "winkel_" + std::to_string(nearest(angle, {20, 30, 40, 50, 60})),
                    {number("support_threshold_angle", _L("Threshold angle"), angle, wxString::FromUTF8("\u00b0"), true, {20, 30, 40, 50, 60}, 5, 1, 90)});
    }

    if (m_tab->get_field("raft_layers") != nullptr) {
        const int layers = config.opt_int("raft_layers");
        add_numbers("", layers <= 0 ? "haftung_ohne" : "floss_" + std::to_string(std::min(layers, 5)),
                    {number("raft_layers", _L("Raft layers"), layers, "", true, {0, 1, 2, 3, 5}, 1, 0, 100)});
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

        if (m_tab->get_field("brim_width") != nullptr && current != btNoBrim && current != btAutoBrim) {
            const double width = config.opt_float("brim_width");
            add_numbers("", width <= 0. ? "haftung_ohne" : "rand_" + std::to_string(nearest(width, {1, 2, 3, 5, 8, 10})),
                        {number("brim_width", _L("Brim width"), width, "mm", false, {2, 3, 5, 8, 10}, 1, 0, 100)});
        }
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

void PictureSettingsPanel::build_speed()
{
    double outer = 0., inner = 0., infill = 0.;
    if (!read_number(m_tab, "outer_wall_speed", outer) || !read_number(m_tab, "inner_wall_speed", inner) ||
        !read_number(m_tab, "sparse_infill_speed", infill))
        return;
    add_numbers("", "tempo_" + std::to_string(speed_level(outer)) + "_" + std::to_string(speed_level(inner)) + "_" + std::to_string(speed_level(infill)),
                {field_number("outer_wall_speed", _L("Outer wall"), "mm/s", {60, 120, 200, 300, 400}, 10),
                 field_number("inner_wall_speed", _L("Inner wall"), "mm/s", {100, 150, 200, 300, 400}, 10),
                 field_number("sparse_infill_speed", _L("Infill"), "mm/s", {100, 150, 200, 270, 400}, 10)});
    m_sections.back().speed_scale = true;
}

void PictureSettingsPanel::build_temperature()
{
    double nozzle = 0., bed = 0.;
    if (!read_number(m_tab, "nozzle_temperature", nozzle)) return;
    const wxString      unit = wxString::FromUTF8("\u00b0C");
    std::vector<Number> numbers{field_number("nozzle_temperature", _L("Nozzle"), unit, {200, 210, 220, 240, 260}, 5, "nozzle_temperature_initial_layer")};

    // the bed temperature belongs to the plate that is selected at the top left
    std::string key;
    if (const auto *type = wxGetApp().preset_bundle->project_config.option<ConfigOptionEnum<BedType>>("curr_bed_type"); type != nullptr)
        key = get_bed_temp_key(type->value);
    if (!key.empty() && read_number(m_tab, key, bed))
        numbers.push_back(field_number(key, _L("Bed"), unit, {45, 55, 65, 80, 100}, 5, get_bed_temp_1st_layer_key(BedType(
            wxGetApp().preset_bundle->project_config.option<ConfigOptionEnum<BedType>>("curr_bed_type")->value))));

    auto level = [](double value, std::initializer_list<int> steps) {
        const int step = nearest(value, steps);
        return std::to_string(1 + int(std::find(steps.begin(), steps.end(), step) - steps.begin()));
    };
    add_numbers(_L("Temperature"), "heiz_" + level(nozzle, {200, 210, 220, 240, 260}) + "_" + level(bed, {45, 55, 65, 80, 100}), std::move(numbers));
}

void PictureSettingsPanel::update_from_config()
{
    m_sections.clear();
    m_live_picture.clear();
    m_live_text.clear();

    const bool simple = wxGetApp().get_mode() == comSimple;
    if (m_page_title == "Strength")
        build_strength(simple);
    else if (m_page_title == "Filament")
        build_temperature();
    else if (simple) {
        if (m_page_title == "Speed") build_speed();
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
    else if (!m_sections.empty()) {
        height = FromDIP(6);
        for (const Section &section : m_sections) height += section_height(section);
    }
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

        const int x = margin + FromDIP(10), inner = std::max(5, std::min(width, FromDIP(460)) - 2 * FromDIP(10)), chip_gap = FromDIP(5), step = FromDIP(28);
        int       row = y + (section.title.empty() ? 0 : head) + FromDIP(section.speed_scale ? 182 : 162);
        for (Number &number : section.numbers) {
            const int values = int(number.chips.size()) - 2, chip = (inner - (values - 1) * chip_gap) / std::max(1, values);
            for (int i = 0; i < values; ++i) number.chips[i].rect = wxRect(x + i * (chip + chip_gap), row + FromDIP(34), chip, step);
            // - and + at the right end of the heading, the value stands in between
            number.chips[values].rect     = wxRect(x + inner - 2 * step - FromDIP(80), row, step, step);
            number.chips[values + 1].rect = wxRect(x + inner - step, row, step, step);
            row += FromDIP(72);
        }
        y += section_height(section);
    }
}

std::function<void()> PictureSettingsPanel::hit(const wxPoint &pos)
{
    m_hover_section = m_hover_tile = m_hover_chip = -1;
    for (size_t s = 0; s < m_sections.size(); ++s) {
        const Section &section = m_sections[s];
        if (!section.note.empty()) continue;
        for (size_t t = 0; t < section.tiles.size(); ++t)
            if (const Tile &tile = section.tiles[t]; tile.rect.Contains(pos) && !tile.selected && tile.apply) {
                m_hover_section = int(s);
                m_hover_tile    = int(t);
                return tile.apply;
            }
        int index = 0;
        for (const Number &number : section.numbers)
            for (const Chip &chip : number.chips) {
                if (chip.rect.Contains(pos) && !chip.selected && chip.apply) {
                    m_hover_section = int(s);
                    m_hover_chip    = index;
                    return chip.apply;
                }
                ++index;
            }
    }
    return {};
}

void PictureSettingsPanel::paint_numbers(wxGraphicsContext &gc, int index)
{
    auto color = [](const wxColour &c) { return StateColor::darkModeColorFor(c); };
    const Section &section = m_sections[index];
    const wxColour text = color(ThemeColor::TextPrimary), accent = color(ThemeColor::BrandGreen), background = color(ThemeColor::White);
    const int      head = section.title.empty() ? 0 : FromDIP(30);
    const double   x = FromDIP(12), w = std::min<double>(GetClientSize().x - 2 * x, FromDIP(460)), top = section.top + head + FromDIP(4), h = section_height(section) - head - FromDIP(8);
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.SetBrush(wxBrush(color(ThemeColor::Grey250)));
    gc.DrawRoundedRectangle(x, top, w, h, FromDIP(10));

    const double pw = std::min<double>(w - FromDIP(16), FromDIP(216));
    if (const wxBitmap &bitmap = load_picture(section.picture); bitmap.IsOk())
        gc.DrawBitmap(bitmap, x + (w - pw) / 2, top + FromDIP(2), pw, pw * PICTURE_RATIO);

    double tw = 0, th = 0;
    if (section.speed_scale) {
        const bool     dark = wxGetApp().dark_mode();
        const wxString slow = _L("Slow"), fast = _L("Fast");
        const double   box = FromDIP(16), gap = FromDIP(4), scale = 4 * box + 3 * gap;
        double         sx = x + (w - scale) / 2, sy = top + FromDIP(162);
        gc.SetFont(Label::Body_12, color(wxColour("#6B6B6A")));
        gc.GetTextExtent(slow, &tw, &th);
        gc.DrawText(slow, sx - tw - FromDIP(7), sy + (FromDIP(8) - th) / 2);
        gc.DrawText(fast, sx + scale + FromDIP(7), sy + (FromDIP(8) - th) / 2);
        for (const char *c : dark ? std::array<const char *, 4>{"#4F8FE0", "#35B8A0", "#D9B63A", "#E57A35"} :
                                    std::array<const char *, 4>{"#2F74CC", "#1A9C86", "#D6A51C", "#DD6320"}) {
            gc.SetPen(*wxTRANSPARENT_PEN);
            gc.SetBrush(wxBrush(wxColour(c)));
            gc.DrawRoundedRectangle(sx, sy, box, FromDIP(8), FromDIP(3));
            sx += box + gap;
        }
    }
    int chip_index = 0;
    for (const Number &number : section.numbers) {
        const wxRect &minus = number.chips[number.chips.size() - 2].rect, &plus = number.chips.back().rect;
        gc.SetFont(Label::Head_14, text);
        const double room  = minus.x - x - FromDIP(16);
        wxString     title = number.title;
        gc.GetTextExtent(title, &tw, &th);
        while (tw > room && title.length() > 2) {
            title = title.Left(title.length() - 2) + wxString::FromUTF8("\u2026");
            gc.GetTextExtent(title, &tw, &th);
        }
        gc.DrawText(title, x + FromDIP(10), minus.y + (minus.height - th) / 2);
        gc.GetTextExtent(number.value, &tw, &th);
        gc.DrawText(number.value, (minus.GetRight() + plus.GetLeft() - tw) / 2., minus.y + (minus.height - th) / 2);
        for (const Chip &chip : number.chips) {
            const bool hover = index == m_hover_section && chip_index++ == m_hover_chip;
            gc.SetPen(chip.selected ? wxPen(accent, FromDIP(2)) : hover ? wxPen(color(ThemeColor::Grey400), 1) : *wxTRANSPARENT_PEN);
            gc.SetBrush(wxBrush(chip.selected ? color(ThemeColor::LightGreen) : background));
            gc.DrawRoundedRectangle(chip.rect.x + 1, chip.rect.y + 1, chip.rect.width - 2, chip.rect.height - 2, FromDIP(7));
            gc.SetFont(Label::Head_13, chip.selected ? accent : chip.apply ? text : color(ThemeColor::Grey400));
            gc.GetTextExtent(chip.label, &tw, &th);
            gc.DrawText(chip.label, chip.rect.x + (chip.rect.width - tw) / 2, chip.rect.y + (chip.rect.height - th) / 2);
        }
    }
    if (!section.note.empty()) {
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(wxColour(background.Red(), background.Green(), background.Blue(), 170)));
        gc.DrawRectangle(0, top, GetClientSize().x, h);
    }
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
        if (!section.numbers.empty()) paint_numbers(*gc, int(s));
        if (section.title.empty()) continue;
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
        if (!section.note.empty() && !section.tiles.empty()) { // inactive: veil the tiles
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->SetBrush(wxBrush(wxColour(background.Red(), background.Green(), background.Blue(), 170)));
            gc->DrawRectangle(0, section.top + FromDIP(30), GetClientSize().x, tile_height());
        }
    }
}

}} // namespace Slic3r::GUI
