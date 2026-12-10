#include "PELoader.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : getenv("QAAC_COREAUDIO_DIR");
    if (!directory) {
        std::fprintf(stderr, "usage: %s DLL_DIRECTORY\n", argv[0]);
        return 2;
    }

    const char *module_names[] = {
        "msvcr100.dll",
        "msvcp100.dll",
        "icudt55.dll",
        "libicuuc.dll",
        "libicuin.dll",
        "objc.dll",
        "ASL.dll",
        "libdispatch.dll",
        "CoreFoundation.dll",
        "CoreAudioToolbox.dll",
    };
    qaac_pe_loader *loader = qaac_pe_loader_create();
    char error[512] = { 0 };
    if (!loader) {
        std::fprintf(stderr, "out of memory\n");
        return 1;
    }
    if (!qaac_pe_loader_load(loader, directory, module_names,
                             sizeof(module_names) / sizeof(module_names[0]),
                             error, sizeof error)) {
        std::fprintf(stderr, "load failed: %s\n", error);
        return 1;
    }
    std::fprintf(stderr, "PE images linked; calling DLL entry points\n");
    if (!qaac_pe_loader_call_entrypoints(loader, error, sizeof error)) {
        std::fprintf(stderr, "entry point failed: %s\n", error);
        return 1;
    }

    void *p = qaac_pe_loader_lookup(loader, "CoreAudioToolbox.dll", "AudioComponentFindNext");
    std::fprintf(stderr, "AudioComponentFindNext=%p\n", p);
    return p ? 0 : 1;
}
