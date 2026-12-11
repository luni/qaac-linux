#ifndef QAAC_UNIX_COREAUDIO_RUNTIME_H
#define QAAC_UNIX_COREAUDIO_RUNTIME_H

#include <string>

namespace coreaudio_unix {
    std::string find_runtime_directory(const char *dll_directory);
}

#endif
