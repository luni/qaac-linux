#include "CoreAudioUnix.h"

namespace coreaudio_unix {

bool initialize(const char *dll_directory, std::string *error)
{
    (void)dll_directory;
    if (error)
        *error = "CoreAudio DLL bridge is not implemented yet";
    return false;
}

std::string toolbox_version()
{
    return "unavailable";
}

}
