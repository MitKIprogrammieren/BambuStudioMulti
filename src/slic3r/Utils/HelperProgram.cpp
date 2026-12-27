#include "HelperProgram.hpp"

#include <cstdlib>
#include <stdexcept>
#include <system_error>

#include <boost/filesystem.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/process.hpp>
#ifdef _WIN32
#include <boost/process/windows.hpp>
#endif
#include <boost/thread.hpp>

#include "libslic3r/Log.hpp"
#include "libslic3r/Utils.hpp"

namespace fs = boost::filesystem;
namespace bp = boost::process;

namespace Slic3r {

std::string find_helper_program(const std::string &name, const std::string &source_folder)
{
#ifdef _WIN32
    const std::string file = name + ".exe";
    const char *      home = std::getenv("USERPROFILE");
#else
    const std::string file = name;
    const char *      home = std::getenv("HOME");
#endif
    std::vector<fs::path> places{fs::path(resources_dir()) / "bin" / file};
    if (home != nullptr && !source_folder.empty()) places.push_back(fs::path(home) / source_folder / "target" / "release" / file);
    for (const fs::path &place : places) {
        boost::system::error_code ec;
        if (fs::is_regular_file(place, ec)) return place.string();
    }
    return {};
}

HelperFolder::HelperFolder() : path(fs::temp_directory_path() / fs::unique_path("bambustudiomulti-%%%%%%%%")) { fs::create_directories(path); }

HelperFolder::~HelperFolder()
{
    boost::system::error_code ec;
    fs::remove_all(path, ec);
}

bool run_helper_program(const std::string &program, const std::vector<std::string> &arguments, const HelperFolder &folder,
                        const std::function<bool()> &poll, std::vector<std::string> &lines)
{
    const fs::path  log = folder.path / "log.txt";
    std::error_code ec;
    bp::child       child(fs::path(program), arguments, (bp::std_out & bp::std_err) > log, bp::std_in < bp::null,
#ifdef _WIN32
                    bp::windows::create_no_window,
#endif
                    ec);
    if (ec) throw std::runtime_error(ec.message());
    bool stopped = false;
    while (!stopped && child.running(ec) && !ec) {
        boost::this_thread::sleep_for(boost::chrono::milliseconds(80));
        stopped = poll && !poll();
    }
    if (stopped) child.terminate(ec);
    child.wait(ec);
    lines.clear();
    std::string line;
    for (boost::nowide::ifstream in(log.string()); std::getline(in, line);) {
        BOOST_LOG_TRIVIAL(info) << fs::path(program).stem().string() << ": " << line;
        lines.push_back(line);
    }
    return !stopped;
}

} // namespace Slic3r
