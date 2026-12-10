#include "CoreAudioUnix.h"
#include "PELoader.h"

#include "CoreAudio/AudioCodec.h"
#include "CoreAudio/AudioComponent.h"
#include "CoreAudio/AudioConverter.h"
#include "CoreAudio/AudioFile.h"
#include "CoreAudio/AudioFormat.h"
#include "CoreAudio/CoreFoundation.h"
#include "CoreAudio/ExtAudioFile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/stat.h>

namespace {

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

typedef decltype(&AudioCodecGetProperty) AudioCodecGetPropertyFn;
typedef decltype(&AudioCodecGetPropertyInfo) AudioCodecGetPropertyInfoFn;
typedef decltype(&AudioComponentFindNext) AudioComponentFindNextFn;
typedef decltype(&AudioComponentGetVersion) AudioComponentGetVersionFn;
typedef decltype(&AudioComponentInstanceDispose) AudioComponentInstanceDisposeFn;
typedef decltype(&AudioComponentInstanceNew) AudioComponentInstanceNewFn;
typedef decltype(&AudioComponentRegister) AudioComponentRegisterFn;
typedef decltype(&AudioConverterDispose) AudioConverterDisposeFn;
typedef decltype(&AudioConverterFillComplexBuffer) AudioConverterFillComplexBufferFn;
typedef decltype(&AudioConverterGetProperty) AudioConverterGetPropertyFn;
typedef decltype(&AudioConverterGetPropertyInfo) AudioConverterGetPropertyInfoFn;
typedef decltype(&AudioConverterNew) AudioConverterNewFn;
typedef decltype(&AudioConverterReset) AudioConverterResetFn;
typedef decltype(&AudioConverterSetProperty) AudioConverterSetPropertyFn;
typedef decltype(&AudioFileClose) AudioFileCloseFn;
typedef decltype(&AudioFileGetProperty) AudioFileGetPropertyFn;
typedef decltype(&AudioFileGetPropertyInfo) AudioFileGetPropertyInfoFn;
typedef decltype(&AudioFileGetUserData) AudioFileGetUserDataFn;
typedef decltype(&AudioFileGetUserDataSize) AudioFileGetUserDataSizeFn;
typedef decltype(&AudioFileOpenWithCallbacks) AudioFileOpenWithCallbacksFn;
typedef decltype(&AudioFormatGetProperty) AudioFormatGetPropertyFn;
typedef decltype(&CFDictionaryApplyFunction) CFDictionaryApplyFunctionFn;
typedef decltype(&CFGetTypeID) CFGetTypeIDFn;
typedef decltype(&CFRelease) CFReleaseFn;
typedef decltype(&CFStringCreateWithCharacters) CFStringCreateWithCharactersFn;
typedef decltype(&CFStringGetCharacters) CFStringGetCharactersFn;
typedef decltype(&CFStringGetLength) CFStringGetLengthFn;
typedef decltype(&CFStringGetTypeID) CFStringGetTypeIDFn;
typedef decltype(&__CFStringMakeConstantString) CFStringMakeConstantStringFn;
typedef decltype(&ExtAudioFileDispose) ExtAudioFileDisposeFn;
typedef decltype(&ExtAudioFileRead) ExtAudioFileReadFn;
typedef decltype(&ExtAudioFileSeek) ExtAudioFileSeekFn;
typedef decltype(&ExtAudioFileSetProperty) ExtAudioFileSetPropertyFn;
typedef decltype(&ExtAudioFileTell) ExtAudioFileTellFn;
typedef decltype(&ExtAudioFileWrapAudioFileID) ExtAudioFileWrapAudioFileIDFn;

#define COREAUDIO_SYMBOLS(X) \
    X(AudioCodecGetProperty) \
    X(AudioCodecGetPropertyInfo) \
    X(AudioComponentFindNext) \
    X(AudioComponentGetVersion) \
    X(AudioComponentInstanceDispose) \
    X(AudioComponentInstanceNew) \
    X(AudioComponentRegister) \
    X(AudioConverterDispose) \
    X(AudioConverterFillComplexBuffer) \
    X(AudioConverterGetProperty) \
    X(AudioConverterGetPropertyInfo) \
    X(AudioConverterNew) \
    X(AudioConverterReset) \
    X(AudioConverterSetProperty) \
    X(AudioFileClose) \
    X(AudioFileGetProperty) \
    X(AudioFileGetPropertyInfo) \
    X(AudioFileGetUserData) \
    X(AudioFileGetUserDataSize) \
    X(AudioFileOpenWithCallbacks) \
    X(AudioFormatGetProperty) \
    X(ExtAudioFileDispose) \
    X(ExtAudioFileRead) \
    X(ExtAudioFileSeek) \
    X(ExtAudioFileSetProperty) \
    X(ExtAudioFileTell) \
    X(ExtAudioFileWrapAudioFileID)

#define COREFOUNDATION_SYMBOLS(X) \
    X(CFDictionaryApplyFunction) \
    X(CFGetTypeID) \
    X(CFRelease) \
    X(CFStringCreateWithCharacters) \
    X(CFStringGetCharacters) \
    X(CFStringGetLength) \
    X(CFStringGetTypeID) \
    X(__CFStringMakeConstantString)

#define DECLARE_STORAGE(name) static void *sym_##name;
COREAUDIO_SYMBOLS(DECLARE_STORAGE)
COREFOUNDATION_SYMBOLS(DECLARE_STORAGE)
#undef DECLARE_STORAGE

struct SymbolBinding {
    const char *dll;
    const char *name;
    void **slot;
};

#define COREAUDIO_BINDING(name) { "CoreAudioToolbox.dll", #name, &sym_##name },
#define COREFOUNDATION_BINDING(name) { "CoreFoundation.dll", #name, &sym_##name },
static const SymbolBinding bindings[] = {
    COREAUDIO_SYMBOLS(COREAUDIO_BINDING)
    COREFOUNDATION_SYMBOLS(COREFOUNDATION_BINDING)
};
#undef COREAUDIO_BINDING
#undef COREFOUNDATION_BINDING

const char * const default_modules[] = {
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

std::mutex state_mutex;
qaac_pe_loader *loader;
bool initialized;
bool initialization_attempted;
std::string initialization_error;
std::string version_string;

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

std::string find_dll_directory(const char *dll_directory)
{
    if (dll_directory && usable_directory(dll_directory))
        return dll_directory;

    const char *environment = std::getenv("QAAC_COREAUDIO_DIR");
    if (environment && usable_directory(environment))
        return environment;

    const char *home = std::getenv("HOME");
    if (home) {
        std::string wine_directory = std::string(home) + "/.wine/drive_c/qaac";
        if (usable_directory(wine_directory))
            return wine_directory;
    }

    if (usable_directory("/usr/local/lib/qaac"))
        return "/usr/local/lib/qaac";
    if (usable_directory("/opt/qaac"))
        return "/opt/qaac";
    return std::string();
}

std::string scan_file_version(const std::string &path)
{
    static const char pattern[] = {
        'F', 0, 'i', 0, 'l', 0, 'e', 0,
        'V', 0, 'e', 0, 'r', 0, 's', 0,
        'i', 0, 'o', 0, 'n', 0
    };
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file)
        return std::string();
    if (std::fseek(file, 0, SEEK_END) != 0) {
        std::fclose(file);
        return std::string();
    }
    long length = std::ftell(file);
    if (length <= 0 || std::fseek(file, 0, SEEK_SET) != 0) {
        std::fclose(file);
        return std::string();
    }
    unsigned char *data = static_cast<unsigned char *>(std::malloc(length));
    if (!data) {
        std::fclose(file);
        return std::string();
    }
    size_t amount = std::fread(data, 1, length, file);
    std::fclose(file);
    if (!amount) {
        std::free(data);
        return std::string();
    }

    std::string result;
    for (size_t i = 0; i + sizeof(pattern) < amount; ++i) {
        if (std::memcmp(data + i, pattern, sizeof(pattern)) != 0)
            continue;
        size_t pos = i + sizeof(pattern);
        size_t end = pos + 160 < amount ? pos + 160 : amount;
        while (pos + 1 < end) {
            if (data[pos] >= '0' && data[pos] <= '9' && data[pos + 1] == 0) {
                while (pos + 1 < end && data[pos + 1] == 0 &&
                       ((data[pos] >= '0' && data[pos] <= '9') || data[pos] == '.')) {
                    result.push_back((char)data[pos]);
                    pos += 2;
                }
                break;
            }
            pos += 2;
        }
        break;
    }
    std::free(data);
    return result;
}

void set_error(std::string *error, const std::string &value)
{
    if (error)
        *error = value;
}

bool resolve_symbols(std::string *error)
{
    size_t count = sizeof(bindings) / sizeof(bindings[0]);
    for (size_t i = 0; i < count; ++i) {
        *bindings[i].slot = qaac_pe_loader_lookup(loader, bindings[i].dll,
                                                  bindings[i].name);
        if (!*bindings[i].slot) {
            std::string message = "failed to resolve ";
            message += bindings[i].dll;
            message += "!";
            message += bindings[i].name;
            set_error(error, message);
            return false;
        }
    }
    return true;
}

void register_high_efficiency_aac()
{
    void *factory = qaac_pe_loader_lookup(
        loader, "CoreAudioToolbox.dll", "ACMP4AACHighEfficiencyEncoderFactory");
    if (!factory)
        return;

    static const UniChar name[] = {
        'M', 'P', 'E', 'G', '4', ' ',
        'H', 'i', 'g', 'h', ' ',
        'E', 'f', 'f', 'i', 'c', 'i', 'e', 'n', 'c', 'y', ' ',
        'A', 'A', 'C', ' ',
        'E', 'n', 'c', 'o', 'd', 'e', 'r', 0
    };
    CFStringCreateWithCharactersFn create =
        function_pointer<CFStringCreateWithCharactersFn>(sym_CFStringCreateWithCharacters);
    AudioComponentRegisterFn register_component =
        function_pointer<AudioComponentRegisterFn>(sym_AudioComponentRegister);
    CFStringRef string = create(nullptr, name,
                                sizeof(name) / sizeof(name[0]) - 1);
    if (!string)
        return;

    AudioComponentDescription description = { 'aenc', 'aach', 0, 0, 0 };
    register_component(&description, string, 0, factory);
}

bool initialize_locked(const char *dll_directory, std::string *error)
{
    if (initialized)
        return true;
    if (initialization_attempted) {
        set_error(error, initialization_error);
        return false;
    }
    initialization_attempted = true;

    std::string directory = find_dll_directory(dll_directory);
    if (directory.empty()) {
        initialization_error =
            "CoreAudioToolbox.dll not found; set QAAC_COREAUDIO_DIR to the "
            "directory containing Apple's 32-bit CoreAudio DLLs";
        set_error(error, initialization_error);
        return false;
    }

    loader = qaac_pe_loader_create();
    if (!loader) {
        initialization_error = "out of memory";
        set_error(error, initialization_error);
        return false;
    }

    char loader_error[512] = { 0 };
    if (!qaac_pe_loader_load(loader, directory.c_str(), default_modules,
                             sizeof(default_modules) / sizeof(default_modules[0]),
                             loader_error, sizeof(loader_error))) {
        initialization_error = loader_error;
        set_error(error, initialization_error);
        return false;
    }
    if (!qaac_pe_loader_call_entrypoints(loader, loader_error,
                                         sizeof(loader_error))) {
        initialization_error = loader_error;
        set_error(error, initialization_error);
        return false;
    }
    if (!resolve_symbols(error)) {
        initialization_error = error ? *error : "failed to resolve CoreAudio exports";
        return false;
    }

    register_high_efficiency_aac();
    version_string = scan_file_version(directory + "/CoreAudioToolbox.dll");
    if (version_string.empty())
        version_string = "unknown";
    initialized = true;
    return true;
}

void require_initialized()
{
    if (!initialized) {
        std::fprintf(stderr, "CoreAudio bridge used before initialization\n");
        std::abort();
    }
}

} // namespace

namespace coreaudio_unix {

bool initialize(const char *dll_directory, std::string *error)
{
    std::lock_guard<std::mutex> lock(state_mutex);
    return initialize_locked(dll_directory, error);
}

std::string toolbox_version()
{
    std::lock_guard<std::mutex> lock(state_mutex);
    return version_string.empty() ? "unavailable" : version_string;
}

}

extern "C" ComponentResult AudioCodecGetProperty(
   AudioCodec inCodec,
   AudioCodecPropertyID inPropertyID,
   UInt32 *ioPropertyDataSize,
   void *outPropertyData)
{
    require_initialized();
    return function_pointer<AudioCodecGetPropertyFn>(sym_AudioCodecGetProperty)(
        inCodec, inPropertyID, ioPropertyDataSize, outPropertyData);
}

extern "C" ComponentResult AudioCodecGetPropertyInfo(
   AudioCodec inCodec,
   AudioCodecPropertyID inPropertyID,
   UInt32 *outSize,
   Boolean *outWritable)
{
    require_initialized();
    return function_pointer<AudioCodecGetPropertyInfoFn>(sym_AudioCodecGetPropertyInfo)(
        inCodec, inPropertyID, outSize, outWritable);
}

extern "C" AudioComponent AudioComponentFindNext(
   AudioComponent inAComponent,
   AudioComponentDescription *inDesc)
{
    require_initialized();
    return function_pointer<AudioComponentFindNextFn>(sym_AudioComponentFindNext)(
        inAComponent, inDesc);
}

extern "C" OSStatus AudioComponentGetVersion(
   AudioComponent inComponent,
   UInt32 *outVersion)
{
    require_initialized();
    return function_pointer<AudioComponentGetVersionFn>(sym_AudioComponentGetVersion)(
        inComponent, outVersion);
}

extern "C" OSStatus AudioComponentInstanceDispose(
   AudioComponentInstance inInstance)
{
    require_initialized();
    return function_pointer<AudioComponentInstanceDisposeFn>(sym_AudioComponentInstanceDispose)(
        inInstance);
}

extern "C" OSStatus AudioComponentInstanceNew(
   AudioComponent inComponent,
   AudioComponentInstance *outInstance)
{
    require_initialized();
    return function_pointer<AudioComponentInstanceNewFn>(sym_AudioComponentInstanceNew)(
        inComponent, outInstance);
}

extern "C" AudioComponent AudioComponentRegister(
   const AudioComponentDescription *inDesc,
   CFStringRef inName,
   UInt32 inVersion,
   CFPlugInFactoryFunction inFactory)
{
    require_initialized();
    return function_pointer<AudioComponentRegisterFn>(sym_AudioComponentRegister)(
        inDesc, inName, inVersion, inFactory);
}

extern "C" OSStatus AudioConverterDispose(
   AudioConverterRef inAudioConverter)
{
    require_initialized();
    return function_pointer<AudioConverterDisposeFn>(sym_AudioConverterDispose)(
        inAudioConverter);
}

extern "C" OSStatus AudioConverterFillComplexBuffer(
   AudioConverterRef inAudioConverter,
   AudioConverterComplexInputDataProc inInputDataProc,
   void *inInputDataProcUserData,
   UInt32 *ioOutputDataPacketSize,
   AudioBufferList *outOutputData,
   AudioStreamPacketDescription *outPacketDescription)
{
    require_initialized();
    return function_pointer<AudioConverterFillComplexBufferFn>(sym_AudioConverterFillComplexBuffer)(
        inAudioConverter, inInputDataProc, inInputDataProcUserData,
        ioOutputDataPacketSize, outOutputData, outPacketDescription);
}

extern "C" OSStatus AudioConverterGetProperty(
   AudioConverterRef inAudioConverter,
   AudioConverterPropertyID inPropertyID,
   UInt32 *ioPropertyDataSize,
   void *outPropertyData)
{
    require_initialized();
    return function_pointer<AudioConverterGetPropertyFn>(sym_AudioConverterGetProperty)(
        inAudioConverter, inPropertyID, ioPropertyDataSize, outPropertyData);
}

extern "C" OSStatus AudioConverterGetPropertyInfo(
   AudioConverterRef inAudioConverter,
   AudioConverterPropertyID inPropertyID,
   UInt32 *outSize,
   Boolean *outWritable)
{
    require_initialized();
    return function_pointer<AudioConverterGetPropertyInfoFn>(sym_AudioConverterGetPropertyInfo)(
        inAudioConverter, inPropertyID, outSize, outWritable);
}

extern "C" OSStatus AudioConverterNew(
   const AudioStreamBasicDescription *inSourceFormat,
   const AudioStreamBasicDescription *inDestinationFormat,
   AudioConverterRef *outAudioConverter)
{
    require_initialized();
    return function_pointer<AudioConverterNewFn>(sym_AudioConverterNew)(
        inSourceFormat, inDestinationFormat, outAudioConverter);
}

extern "C" OSStatus AudioConverterReset(
   AudioConverterRef inAudioConverter)
{
    require_initialized();
    return function_pointer<AudioConverterResetFn>(sym_AudioConverterReset)(
        inAudioConverter);
}

extern "C" OSStatus AudioConverterSetProperty(
   AudioConverterRef inAudioConverter,
   AudioConverterPropertyID inPropertyID,
   UInt32 inPropertyDataSize,
   const void *inPropertyData)
{
    require_initialized();
    return function_pointer<AudioConverterSetPropertyFn>(sym_AudioConverterSetProperty)(
        inAudioConverter, inPropertyID, inPropertyDataSize, inPropertyData);
}

extern "C" OSStatus AudioFileClose(
   AudioFileID inAudioFile)
{
    require_initialized();
    return function_pointer<AudioFileCloseFn>(sym_AudioFileClose)(inAudioFile);
}

extern "C" OSStatus AudioFileGetProperty(
   AudioFileID inAudioFile,
   AudioFilePropertyID inPropertyID,
   UInt32 *ioDataSize,
   void *outPropertyData)
{
    require_initialized();
    return function_pointer<AudioFileGetPropertyFn>(sym_AudioFileGetProperty)(
        inAudioFile, inPropertyID, ioDataSize, outPropertyData);
}

extern "C" OSStatus AudioFileGetPropertyInfo(
   AudioFileID inAudioFile,
   AudioFilePropertyID inPropertyID,
   UInt32 *outDataSize,
   UInt32 *isWritable)
{
    require_initialized();
    return function_pointer<AudioFileGetPropertyInfoFn>(sym_AudioFileGetPropertyInfo)(
        inAudioFile, inPropertyID, outDataSize, isWritable);
}

extern "C" OSStatus AudioFileGetUserData(
   AudioFileID inAudioFile,
   UInt32 inUserDataID,
   UInt32 inIndex,
   UInt32 *ioUserDataSize,
   void *outUserData)
{
    require_initialized();
    return function_pointer<AudioFileGetUserDataFn>(sym_AudioFileGetUserData)(
        inAudioFile, inUserDataID, inIndex, ioUserDataSize, outUserData);
}

extern "C" OSStatus AudioFileGetUserDataSize(
   AudioFileID inAudioFile,
   UInt32 inUserDataID,
   UInt32 inIndex,
   UInt32 *outUserDataSize)
{
    require_initialized();
    return function_pointer<AudioFileGetUserDataSizeFn>(sym_AudioFileGetUserDataSize)(
        inAudioFile, inUserDataID, inIndex, outUserDataSize);
}

extern "C" OSStatus AudioFileOpenWithCallbacks(
   void *inClientData,
   AudioFile_ReadProc inReadFunc,
   AudioFile_WriteProc inWriteFunc,
   AudioFile_GetSizeProc inGetSizeFunc,
   AudioFile_SetSizeProc inSetSizeFunc,
   AudioFileTypeID inFileTypeHint,
   AudioFileID *outAudioFile)
{
    require_initialized();
    return function_pointer<AudioFileOpenWithCallbacksFn>(sym_AudioFileOpenWithCallbacks)(
        inClientData, inReadFunc, inWriteFunc, inGetSizeFunc, inSetSizeFunc,
        inFileTypeHint, outAudioFile);
}

extern "C" OSStatus AudioFormatGetProperty(
   AudioFormatPropertyID inPropertyID,
   UInt32 inSpecifierSize,
   const void *inSpecifier,
   UInt32 *ioPropertyDataSize,
   void *outPropertyData)
{
    require_initialized();
    return function_pointer<AudioFormatGetPropertyFn>(sym_AudioFormatGetProperty)(
        inPropertyID, inSpecifierSize, inSpecifier, ioPropertyDataSize,
        outPropertyData);
}

extern "C" void CFDictionaryApplyFunction(
   CFDictionaryRef theDict,
   CFDictionaryApplierFunction applier,
   void *context)
{
    require_initialized();
    function_pointer<CFDictionaryApplyFunctionFn>(sym_CFDictionaryApplyFunction)(
        theDict, applier, context);
}

extern "C" CFTypeID CFGetTypeID(CFTypeRef cf)
{
    require_initialized();
    return function_pointer<CFGetTypeIDFn>(sym_CFGetTypeID)(cf);
}

extern "C" void CFRelease(CFTypeRef cf)
{
    require_initialized();
    function_pointer<CFReleaseFn>(sym_CFRelease)(cf);
}

extern "C" CFStringRef CFStringCreateWithCharacters(
   CFAllocatorRef alloc,
   const UniChar *chars,
   CFIndex numChars)
{
    require_initialized();
    return function_pointer<CFStringCreateWithCharactersFn>(sym_CFStringCreateWithCharacters)(
        alloc, chars, numChars);
}

extern "C" void CFStringGetCharacters(
   CFStringRef theString,
   CFRange range,
   UniChar *buffer)
{
    require_initialized();
    function_pointer<CFStringGetCharactersFn>(sym_CFStringGetCharacters)(
        theString, range, buffer);
}

extern "C" CFIndex CFStringGetLength(CFStringRef theString)
{
    require_initialized();
    return function_pointer<CFStringGetLengthFn>(sym_CFStringGetLength)(theString);
}

extern "C" CFTypeID CFStringGetTypeID(void)
{
    require_initialized();
    return function_pointer<CFStringGetTypeIDFn>(sym_CFStringGetTypeID)();
}

extern "C" CFStringRef __CFStringMakeConstantString(const char *cStr)
{
    require_initialized();
    return function_pointer<CFStringMakeConstantStringFn>(sym___CFStringMakeConstantString)(cStr);
}

extern "C" OSStatus ExtAudioFileDispose(
   ExtAudioFileRef inExtAudioFile)
{
    require_initialized();
    return function_pointer<ExtAudioFileDisposeFn>(sym_ExtAudioFileDispose)(
        inExtAudioFile);
}

extern "C" OSStatus ExtAudioFileRead(
   ExtAudioFileRef inExtAudioFile,
   UInt32 *ioNumberFrames,
   AudioBufferList *ioData)
{
    require_initialized();
    return function_pointer<ExtAudioFileReadFn>(sym_ExtAudioFileRead)(
        inExtAudioFile, ioNumberFrames, ioData);
}

extern "C" OSStatus ExtAudioFileSeek(
   ExtAudioFileRef inExtAudioFile,
   SInt64 inFrameOffset)
{
    require_initialized();
    return function_pointer<ExtAudioFileSeekFn>(sym_ExtAudioFileSeek)(
        inExtAudioFile, inFrameOffset);
}

extern "C" OSStatus ExtAudioFileSetProperty(
   ExtAudioFileRef inExtAudioFile,
   ExtAudioFilePropertyID inPropertyID,
   UInt32 inPropertyDataSize,
   const void *inPropertyData)
{
    require_initialized();
    return function_pointer<ExtAudioFileSetPropertyFn>(sym_ExtAudioFileSetProperty)(
        inExtAudioFile, inPropertyID, inPropertyDataSize, inPropertyData);
}

extern "C" OSStatus ExtAudioFileTell(
   ExtAudioFileRef inExtAudioFile,
   SInt64 *outFrameOffset)
{
    require_initialized();
    return function_pointer<ExtAudioFileTellFn>(sym_ExtAudioFileTell)(
        inExtAudioFile, outFrameOffset);
}

extern "C" OSStatus ExtAudioFileWrapAudioFileID(
   AudioFileID inFileID,
   Boolean inForWriting,
   ExtAudioFileRef *outExtAudioFile)
{
    require_initialized();
    return function_pointer<ExtAudioFileWrapAudioFileIDFn>(sym_ExtAudioFileWrapAudioFileID)(
        inFileID, inForWriting, outExtAudioFile);
}
