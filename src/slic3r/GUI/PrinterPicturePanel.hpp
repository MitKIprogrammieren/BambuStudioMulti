#ifndef slic3r_GUI_PrinterPicturePanel_hpp_
#define slic3r_GUI_PrinterPicturePanel_hpp_

// bambustudiomulti: the user's own printers as pictures on top of the printer section.
// Per-plate switch on:  a click assigns the printer to the current plate, a second click removes it.
// Per-plate switch off: a click selects the printer profile for the whole project.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/panel.h>
#include <wx/timer.h>

namespace Slic3r { namespace GUI {

class PrinterPicturePanel : public wxPanel
{
public:
    explicit PrinterPicturePanel(wxWindow *parent);

    // Cheap when nothing changed; also called by a timer because printers go on- and offline.
    void update_printers();

    bool has_printers() const { return !m_tiles.empty(); }
    // The line below the pictures: profile, nozzle and bed; a click unfolds the original controls.
    bool details_open() const;
    std::function<void()> on_details_change;

private:
    struct Tile
    {
        std::string dev_id;
        std::string dev_name;
        std::string picture; // full path
        wxString    status;
        wxString    plates; // badge, e.g. "Plate 1"
        bool        online{false};
        bool        selected{false};
        wxRect      rect;

        bool operator==(const Tile &o) const
        {
            return dev_id == o.dev_id && dev_name == o.dev_name && picture == o.picture && status == o.status && plates == o.plates &&
                   online == o.online && selected == o.selected;
        }
    };

    std::vector<Tile> collect() const;
    int               columns() const;
    int               rows() const;
    wxString          summary() const;
    void              refresh_online_state();
    void              layout_tiles();
    int               hit(const wxPoint &pos) const;
    void              click(const Tile &tile);
    void              on_paint(wxPaintEvent &evt);

    std::vector<Tile> m_tiles;
    std::string       m_last_choice; // per-plate switch off: which of several equal models was clicked
    int               m_hover{-1}; // tile, or DETAILS for the line below
    wxString          m_summary;
    wxRect            m_details_rect;
    int               m_ticks{0};
    std::shared_ptr<bool> m_query_running;
    wxTimer           m_timer;
};

}} // namespace Slic3r::GUI

#endif
