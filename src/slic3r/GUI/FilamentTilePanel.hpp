#ifndef slic3r_GUI_FilamentTilePanel_hpp_
#define slic3r_GUI_FilamentTilePanel_hpp_

// bambustudiomulti: the project's filaments as colour tiles with their AMS slot.
// Colour field: change the colour. Text below: choose the filament. Right click: edit, delete, merge.
// The panel only draws and reports clicks; the sidebar supplies the data and does the work with the
// original controls, which stay available below ("List").

#include <functional>
#include <string>
#include <vector>

#include <wx/panel.h>
#include <wx/timer.h>

namespace Slic3r { namespace GUI {

class FilamentTilePanel : public wxPanel
{
public:
    struct Tile
    {
        std::vector<wxColour> colors; // more than one for multi-colour filaments
        wxString              name;   // short, e.g. "PLA Basic"
        wxString              tip;    // full name
        wxString              slot;   // e.g. "A1"; empty: not in the AMS
        int                   remain{-1}; // percent, -1: unknown
        bool                  used{false};    // on the current plate
        bool                  problem{false}; // does not fit the nozzle

        bool operator==(const Tile &o) const
        {
            return colors == o.colors && name == o.name && tip == o.tip && slot == o.slot && remain == o.remain && used == o.used && problem == o.problem;
        }
    };

    struct Callbacks
    {
        std::function<std::vector<Tile>()>        collect;
        std::function<bool()>                     ams_known; // a matching printer is connected
        std::function<void(int, const wxRect &)>  choose;    // rect: the tile, in panel coordinates
        std::function<void(int)>                  color;
        std::function<void(int, const wxPoint &)> menu;      // point: in panel coordinates
        std::function<void()>                     add;
        std::function<void()>                     sync;
        std::function<void()>                     mix;       // create a mixed filament
        std::function<bool()>                     can_mix;
        std::function<void()>                     toggle_list;
        std::function<bool()>                     list_open;
        std::function<void()>                     height_changed;
    };

    FilamentTilePanel(wxWindow *parent, Callbacks callbacks);

    void update_tiles(); // cheap when nothing changed

private:
    int  columns() const;
    int  rows() const;
    int  row_height() const;
    void layout_tiles();
    int  hit(const wxPoint &pos) const;
    void on_motion(wxMouseEvent &evt);
    void on_paint(wxPaintEvent &evt);

    Callbacks           m_do;
    std::vector<Tile>   m_tiles;
    std::vector<wxRect> m_rects; // one more than tiles: "add"
    wxRect              m_sync_rect, m_mix_rect, m_list_rect;
    bool                m_can_mix{false};
    bool                m_ams_known{false};
    int                 m_hover{-1};
    wxTimer             m_timer;
};

}} // namespace Slic3r::GUI

#endif
