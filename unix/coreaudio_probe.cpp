#include "PELoader.h"

#include "CoreAudio/AudioComponent.h"
#include "CoreAudio/AudioConverter.h"
#include "CoreAudio/CoreFoundation.h"

#include <cstdio>
#include <cstdlib>

template <typename T>
static T function_pointer(void *p)
{
    union {
        void *p;
        T fn;
    } u;
    u.p = p;
    return u.fn;
}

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
    if (!p)
        return 1;

    {
        void *cp = qaac_pe_loader_lookup(loader, "CoreFoundation.dll", "CFStringCreateWithCharacters");
        void *lp = qaac_pe_loader_lookup(loader, "CoreFoundation.dll", "CFStringGetLength");
        void *rp = qaac_pe_loader_lookup(loader, "CoreFoundation.dll", "CFRelease");
        CFStringRef (*create)(CFAllocatorRef, const UniChar *, CFIndex) =
            function_pointer<CFStringRef (*)(CFAllocatorRef, const UniChar *, CFIndex)>(cp);
        CFIndex (*length)(CFStringRef) =
            function_pointer<CFIndex (*)(CFStringRef)>(lp);
        void (*release)(CFTypeRef) =
            function_pointer<void (*)(CFTypeRef)>(rp);
        const UniChar text[] = { 't', 'e', 's', 't' };
        CFStringRef string = create(nullptr, text, 4);
        std::fprintf(stderr, "CFString=%p length=%ld\n",
                     (const void *)string, string ? (long)length(string) : -1L);
        if (string)
            release(string);
    }

    {
        void *np = qaac_pe_loader_lookup(loader, "CoreAudioToolbox.dll", "AudioConverterNew");
        void *dp = qaac_pe_loader_lookup(loader, "CoreAudioToolbox.dll", "AudioConverterDispose");
        OSStatus (*create)(const AudioStreamBasicDescription *,
                           const AudioStreamBasicDescription *,
                           AudioConverterRef *) =
            function_pointer<OSStatus (*)(const AudioStreamBasicDescription *,
                                          const AudioStreamBasicDescription *,
                                          AudioConverterRef *)>(np);
        OSStatus (*dispose)(AudioConverterRef) =
            function_pointer<OSStatus (*)(AudioConverterRef)>(dp);
        AudioStreamBasicDescription source = { 0 };
        AudioStreamBasicDescription destination = { 0 };
        AudioConverterRef converter = nullptr;

        source.mSampleRate = 44100.0;
        source.mFormatID = 'lpcm';
        source.mFormatFlags = kAudioFormatFlagIsSignedInteger |
                              kAudioFormatFlagIsPacked;
        source.mBytesPerPacket = 4;
        source.mFramesPerPacket = 1;
        source.mBytesPerFrame = 4;
        source.mChannelsPerFrame = 2;
        source.mBitsPerChannel = 16;

        destination.mSampleRate = 44100.0;
        destination.mFormatID = 'aac ';
        destination.mChannelsPerFrame = 2;

        OSStatus status = create(&source, &destination, &converter);
        std::fprintf(stderr, "AudioConverterNew status=%d converter=%p\n",
                     (int)status, (void *)converter);
        if (status == 0 && converter) {
            OSStatus dispose_status = dispose(converter);
            std::fprintf(stderr, "AudioConverterDispose status=%d\n",
                         (int)dispose_status);
        }
        return status == 0 ? 0 : 1;
    }
}
