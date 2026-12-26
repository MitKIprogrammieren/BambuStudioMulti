#ifndef slic3r_GUI_PictureSettingsPanel_hpp_
#define slic3r_GUI_PictureSettingsPanel_hpp_

// bambustudiomulti: picture tiles above the process settings.
// The panel never edits the config on its own. A click goes through the Field of the active
// settings page, so undo, dependency checks and object / part overrides behave like typing the
// value into the original field below.

#include <functional>
#include <string>
#include <vector>

#include <wx/panel.h>

class wxGraphicsContext;

namespace Slic3r { namespace GUI {

class Tab;

class PictureSettingsPanel : public wxPanel
{
public:
    PictureSettingsPanel(wxWindow *parent, Tab *tab, const wxString &page_title);

    // Re-reads the config; hides the panel when the page has nothing to show.
    void update_from_config();

private:
    struct Tile
    {
        std::string           picture;
        wxString              title;
        wxString              detail;
        bool                  selected{false};
        std::function<void()> apply;
        wxRect                rect;
    };
    // A number: heading, value between - and +, five frequently used values below.
    struct Chip
    {
        wxString              label;
        bool                  selected{false};
        std::function<void()> apply;
        wxRect                rect;
    };
    struct Number
    {
        wxString          title, value;
        std::vector<Chip> chips; // the last two are - and +
    };

    struct Section
    {
        wxString          title;
        wxString          note; // non-empty: section is inactive, the note says why
        std::vector<Tile> tiles;
        // instead of tiles: one picture that follows the numbers below it
        std::string         picture;
        std::vector<Number> numbers;
        bool                speed_scale{false}; // colour scale from slow to fast below the picture
        int                 top{0};
    };

    void  build_quality();
    void  build_strength(bool simple);
    void  build_support();
    void  build_others();
    void  build_speed();
    void  build_temperature();
    void  add_section(const wxString &title, std::vector<Tile> tiles, const wxString &note = wxEmptyString);
    void  layout_tiles();
    int   tile_height() const;
    int   section_height(const Section &section) const;
    void  paint_numbers(wxGraphicsContext &gc, int index);
    void  add_numbers(const wxString &title, const std::string &picture, std::vector<Number> numbers, const wxString &note = {});
    // whole numbers use int fields, all others take text
    Number number(const std::string &key, const wxString &title, double value, const wxString &unit, bool whole,
                  const std::vector<double> &values, double step, double min, double max);
    // the same for any field of the page, with its own limits; follow: first layer value that moves along while both are equal
    Number field_number(const std::string &key, const wxString &title, const wxString &unit, const std::vector<double> &values, double step,
                        const std::string &follow = {});
    // fills m_hover_*; returns the action below the mouse, empty when there is none
    std::function<void()> hit(const wxPoint &pos);
    void  on_paint(wxPaintEvent &evt);

    Tab *                m_tab{nullptr};
    wxString             m_page_title;
    std::vector<Section> m_sections;
    wxString             m_live_picture; // expert mode: one picture of the current values
    wxString             m_live_text;
    int                  m_hover_section{-1};
    int                  m_hover_tile{-1};
    int                  m_hover_chip{-1};
};

}} // namespace Slic3r::GUI

#endif
