#ifndef QAAC_UNIX_COREAUDIO_UNIX_H
#define QAAC_UNIX_COREAUDIO_UNIX_H

#include <string>

namespace coreaudio_unix {
    bool initialize(const char *dll_directory, std::string *error);
    std::string toolbox_version();
}

#endif
