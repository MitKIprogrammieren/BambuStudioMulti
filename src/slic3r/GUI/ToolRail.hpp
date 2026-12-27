#ifndef slic3r_GUI_ToolRail_hpp_
#define slic3r_GUI_ToolRail_hpp_

// bambustudiomulti: the tools of the 3D view as a column with icons and names, left of the canvas.
// Drag a tool to move it, right click puts it below "More". The order is kept in the app config.
// The tools themselves are still those of the (hidden) toolbar of the canvas.

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <wx/bitmap.h>
#include <wx/panel.h>
#include <wx/timer.h>

namespace Slic3r { namespace GUI {

class ToolRail : public wxPanel
{
public:
    struct State
    {
        bool available{false}; // the toolbar has this tool and shows it
        bool enabled{false};
        bool pressed{false};
        bool operator==(const State &o) const { return available == o.available && enabled == o.enabled && pressed == o.pressed; }
    };
    using StateGetter = std::function<State(const std::string &name)>;
    using Action      = std::function<void(const std::string &name)>;

    ToolRail(wxWindow *parent, StateGetter state, Action run);

    void update_states();
    std::function<void()> on_swap_sides; // settings and tools move to the other side

private:
    struct Tool
    {
        std::string              id;    // for the app config
        std::string              icon;  // werkzeug_<icon>.svg
        wxString                 label;
        std::vector<std::string> names; // toolbar items; two names open a menu
        bool                     more{false}; // below "More" unless the user moved it
        State                    state;
        wxRect                   rect;  // empty: below "More"
    };

    void        load_order();
    void        save_order();
    void        layout();
    int         item_height() const;
    int         hit(const wxPoint &pos) const; // index in m_tools, MORE or -1
    void        click(int index);
    void        show_more();
    void        show_context(int index);
    wxBitmap    icon(const std::string &name, const wxColour &color);
    void        on_paint(wxPaintEvent &);
    void        on_mouse(wxMouseEvent &evt);

    StateGetter       m_state;
    Action            m_run;
    std::vector<Tool> m_tools; // in the user's order
    wxRect            m_more_rect, m_card;
    int               m_hover{-1}, m_down{-1};
    int               m_down_y{0}, m_drag_y{0}, m_drop{-1};
    bool              m_dragging{false};
    wxTimer           m_timer;
    std::map<std::string, wxBitmap> m_icons;
};

}} // namespace Slic3r::GUI

#endif
