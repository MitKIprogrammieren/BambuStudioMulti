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
    struct Section
    {
        wxString          title;
        wxString          note; // non-empty: section is inactive, the note says why
        std::vector<Tile> tiles;
        int               top{0};
    };

    void  build_quality();
    void  build_strength(bool simple);
    void  build_support();
    void  build_others();
    void  add_section(const wxString &title, std::vector<Tile> tiles, const wxString &note = wxEmptyString);
    void  layout_tiles();
    int   tile_height() const;
    Tile *hit(const wxPoint &pos);
    void  on_paint(wxPaintEvent &evt);

    Tab *                m_tab{nullptr};
    wxString             m_page_title;
    std::vector<Section> m_sections;
    wxString             m_live_picture; // expert mode: one picture of the current values
    wxString             m_live_text;
    int                  m_hover_section{-1};
    int                  m_hover_tile{-1};
};

}} // namespace Slic3r::GUI

#endif
