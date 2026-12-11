#include "CoreAudioRuntime.h"

#include <cstdlib>
#include <string>
#include <sys/stat.h>

namespace {

bool file_exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool usable_directory(const std::string &directory)
{
    return !directory.empty() &&
           file_exists(directory + "/CoreAudioToolbox.dll") &&
           file_exists(directory + "/CoreFoundation.dll");
}

std::string runtime_directory(const std::string &base)
{
    if (base.empty())
        return std::string();
    if (usable_directory(base))
        return base;

#if defined(__x86_64__)
    const char *nested_name = "QTfiles64";
#else
    const char *nested_name = "QTfiles";
#endif
    std::string nested = base + "/" + nested_name;
    if (usable_directory(nested))
        return nested;
    return std::string();
}

}

namespace coreaudio_unix {

std::string find_runtime_directory(const char *dll_directory)
{
    if (dll_directory) {
        std::string directory = runtime_directory(dll_directory);
        if (!directory.empty())
            return directory;
    }

    const char *environment = std::getenv("QAAC_COREAUDIO_DIR");
    if (environment) {
        std::string directory = runtime_directory(environment);
        if (!directory.empty())
            return directory;
    }

    const char *home = std::getenv("HOME");
    if (home) {
        std::string wine_directory = runtime_directory(
            std::string(home) + "/.wine/drive_c/qaac");
        if (!wine_directory.empty())
            return wine_directory;
    }

    std::string directory = runtime_directory("/usr/local/lib/qaac");
    if (!directory.empty())
        return directory;
    directory = runtime_directory("/opt/qaac");
    if (!directory.empty())
        return directory;
    return std::string();
}

}
