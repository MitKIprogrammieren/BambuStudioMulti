#ifndef slic3r_Utils_HelperProgram_hpp_
#define slic3r_Utils_HelperProgram_hpp_

// bambustudiomulti: programs from own repositories that scripts/mac-installieren.sh builds and puts into
// the app (Resources/bin). Their source is not part of this repository.

#include <functional>
#include <string>
#include <vector>

#include <boost/filesystem/path.hpp>

namespace Slic3r {

// Full path, empty if the program was not built in. source_folder: folder below the home directory
// where the program may have been built from source.
std::string find_helper_program(const std::string &name, const std::string &source_folder = {});

// Folder for the files of one run, removed with this object.
class HelperFolder
{
public:
    HelperFolder();
    ~HelperFolder();
    HelperFolder(const HelperFolder &) = delete;
    HelperFolder &operator=(const HelperFolder &) = delete;
    boost::filesystem::path path;
};

// Runs the program and returns what it printed, line by line. poll is called about ten times a second,
// false stops the program. Returns false if stopped, throws if the program cannot be started.
bool run_helper_program(const std::string &program, const std::vector<std::string> &arguments, const HelperFolder &folder,
                        const std::function<bool()> &poll, std::vector<std::string> &lines);

} // namespace Slic3r

#endif
