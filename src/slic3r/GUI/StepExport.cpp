#include "StepExport.hpp"

#include <vector>

#include <boost/algorithm/string.hpp>
#include <boost/filesystem.hpp>

#include <wx/stopwatch.h>

#include "libslic3r/Format/STL.hpp"
#include "libslic3r/Log.hpp"
#include "libslic3r/Win10ModelRepair.hpp"
#include "slic3r/Utils/FixModelByWin10.hpp"
#include "slic3r/Utils/HelperProgram.hpp"

#include "GUI.hpp"
#include "I18N.hpp"
#include "Widgets/ProgressDialog.hpp"

namespace fs = boost::filesystem;

namespace Slic3r { namespace GUI {

// Mesh2STEP may also have been built from source on this computer.
std::string find_mesh2step() { return find_helper_program("mesh2step", "Mesh2STEP-Quellcode"); }

StepExportResult export_mesh_as_step(wxWindow *parent, TriangleMesh mesh, const std::string &path, wxString &info)
{
    const std::string tool = find_mesh2step();
    if (tool.empty()) {
        info = _L("The STEP converter is missing. Please update the app with the update script, it builds the converter from Mesh2STEP.");
        return StepExportResult::Failed;
    }

    ProgressDialog dialog(_L("Save as STEP"), _L("Recognizing surfaces"), 100, parent, wxPD_AUTO_HIDE | wxPD_APP_MODAL | wxPD_CAN_ABORT);
    dialog.EnableYield(true); // for the cancel button
    try {
        HelperFolder folder; // a canceled or failed export leaves the old file alone
        const std::string stem = fs::path(path).stem().string(); // becomes the name of the part in the CAD program
        const fs::path    input = folder.path / (stem + ".stl"), output = folder.path / (stem + ".step");

        bool repaired = false;
        if (its_num_open_edges(mesh.its) > 0) { // a solid needs a closed mesh
            indexed_triangle_set closed;
            bool                 canceled = false;
            auto                 cancel   = [&]() { return canceled = canceled || !dialog.Pulse(_L("Repairing the model")); };
            if (is_win10_model_repair_available() && fix_mesh_by_win10_sdk(mesh.its, closed, {}, cancel)) {
                mesh     = TriangleMesh(std::move(closed));
                repaired = true;
            }
            take_repair_summary(); // not for this export
            if (canceled) return StepExportResult::Canceled;
        }
        if (!store_stl(input.string().c_str(), &mesh, true)) throw std::runtime_error("cannot write " + input.string());

        wxStopWatch              watch;
        std::vector<std::string> lines;
        auto poll = [&]() { return dialog.Pulse(_L("Recognizing surfaces") + wxString::Format(" (%ld s)", watch.Time() / 1000)); };
        if (!run_helper_program(tool, {"-o", output.string(), input.string()}, folder, poll, lines)) return StepExportResult::Canceled;

        // Output: "input -> output", then indented lines: summary, tolerance, notes ("Hinweis:") and check errors ("PRÜFFEHLER:")
        std::string              failure;
        std::vector<std::string> details;
        size_t                   defects = 0;
        for (const std::string &line : lines) {
            if (const size_t pos = line.find("FEHLER: "); pos != std::string::npos && !boost::starts_with(line, "  "))
                failure = line.substr(pos + 8);
            else if (boost::contains(line, "FEHLER:"))
                ++defects;
            else if (boost::starts_with(line, "  ") && details.empty())
                details.push_back(boost::trim_copy(line));
        }
        boost::system::error_code fec;
        if (!fs::exists(output, fec) || fs::file_size(output, fec) == 0) {
            info = failure.empty() ? _L("The conversion failed.") : from_u8(failure);
            return StepExportResult::Failed;
        }
        fs::copy_file(output, fs::path(path), fs::copy_options::overwrite_existing);

        if (!details.empty()) info = from_u8(details.front());
        if (repaired) info += "\n" + _L("The model had holes and was repaired for the STEP file.");
        if (defects > 0) info += "\n" + _L("Some surfaces are not perfect. Please check the file in your CAD program.");
        return StepExportResult::Done;
    } catch (const std::exception &e) {
        BOOST_LOG_TRIVIAL(error) << "STEP export: " << e.what();
        info = from_u8(e.what());
        return StepExportResult::Failed;
    }
}

}} // namespace Slic3r::GUI
