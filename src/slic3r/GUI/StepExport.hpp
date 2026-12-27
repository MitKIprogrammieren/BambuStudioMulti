#ifndef slic3r_GUI_StepExport_hpp_
#define slic3r_GUI_StepExport_hpp_

// bambustudiomulti: saves a mesh as STEP with real CAD surfaces.
// The conversion is done by the command line tool of Mesh2STEP. scripts/mac-installieren.sh builds it
// from its own repository and puts it into the app (Resources/bin/mesh2step); its source is not part of this repository.

#include <string>

#include <wx/string.h>

#include "libslic3r/TriangleMesh.hpp"

class wxWindow;

namespace Slic3r { namespace GUI {

// Path of the converter, empty if it was not built in.
std::string find_mesh2step();

enum class StepExportResult { Done, Canceled, Failed };

// Shows a progress dialog and blocks until the file is written. info: what was recognized, or the reason for the failure.
StepExportResult export_mesh_as_step(wxWindow *parent, TriangleMesh mesh, const std::string &path, wxString &info);

}} // namespace Slic3r::GUI

#endif
