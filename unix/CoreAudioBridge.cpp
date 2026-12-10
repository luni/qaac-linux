#include "CoreAudioUnix.h"
#include "PELoader.h"

#include "CoreAudio/AudioCodec.h"
#include "CoreAudio/AudioComponent.h"
#include "CoreAudio/AudioConverter.h"
#include "CoreAudio/AudioFile.h"
#include "CoreAudio/AudioFormat.h"
#include "CoreAudio/CoreFoundation.h"
#include "CoreAudio/ExtAudioFile.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>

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

typedef ComponentResult (COREAUDIO_WINDOWS_CALL *AudioCodecGetPropertyFn)(
    AudioCodec, AudioCodecPropertyID, UInt32 *, void *);
typedef ComponentResult (COREAUDIO_WINDOWS_CALL *AudioCodecGetPropertyInfoFn)(
    AudioCodec, AudioCodecPropertyID, UInt32 *, Boolean *);
typedef AudioComponent (COREAUDIO_WINDOWS_CALL *AudioComponentFindNextFn)(
    AudioComponent, AudioComponentDescription *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioComponentGetVersionFn)(
    AudioComponent, UInt32 *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioComponentInstanceDisposeFn)(
    AudioComponentInstance);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioComponentInstanceNewFn)(
    AudioComponent, AudioComponentInstance *);
typedef AudioComponent (COREAUDIO_WINDOWS_CALL *AudioComponentRegisterFn)(
    const AudioComponentDescription *, CFStringRef, UInt32,
    CFPlugInFactoryFunction);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterDisposeFn)(
    AudioConverterRef);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterFillComplexBufferFn)(
    AudioConverterRef, AudioConverterComplexInputDataProc, void *, UInt32 *,
    AudioBufferList *, AudioStreamPacketDescription *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterGetPropertyFn)(
    AudioConverterRef, AudioConverterPropertyID, UInt32 *, void *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterGetPropertyInfoFn)(
    AudioConverterRef, AudioConverterPropertyID, UInt32 *, Boolean *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterNewFn)(
    const AudioStreamBasicDescription *, const AudioStreamBasicDescription *,
    AudioConverterRef *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterResetFn)(
    AudioConverterRef);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioConverterSetPropertyFn)(
    AudioConverterRef, AudioConverterPropertyID, UInt32, const void *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileCloseFn)(AudioFileID);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileGetPropertyFn)(
    AudioFileID, AudioFilePropertyID, UInt32 *, void *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileGetPropertyInfoFn)(
    AudioFileID, AudioFilePropertyID, UInt32 *, UInt32 *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileGetUserDataFn)(
    AudioFileID, UInt32, UInt32, UInt32 *, void *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileGetUserDataSizeFn)(
    AudioFileID, UInt32, UInt32, UInt32 *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFileOpenWithCallbacksFn)(
    void *, AudioFile_ReadProc, AudioFile_WriteProc, AudioFile_GetSizeProc,
    AudioFile_SetSizeProc, AudioFileTypeID, AudioFileID *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *AudioFormatGetPropertyFn)(
    AudioFormatPropertyID, UInt32, const void *, UInt32 *, void *);
typedef void (COREAUDIO_WINDOWS_CALL *CFDictionaryApplyFunctionFn)(
    CFDictionaryRef, CFDictionaryApplierFunction, void *);
typedef CFTypeID (COREAUDIO_WINDOWS_CALL *CFGetTypeIDFn)(CFTypeRef);
typedef void (COREAUDIO_WINDOWS_CALL *CFReleaseFn)(CFTypeRef);
typedef CFStringRef (COREAUDIO_WINDOWS_CALL *CFStringCreateWithCharactersFn)(
    CFAllocatorRef, const UniChar *, CFIndex);
typedef void (COREAUDIO_WINDOWS_CALL *CFStringGetCharactersFn)(
    CFStringRef, CFRange, UniChar *);
typedef CFIndex (COREAUDIO_WINDOWS_CALL *CFStringGetLengthFn)(CFStringRef);
typedef CFTypeID (COREAUDIO_WINDOWS_CALL *CFStringGetTypeIDFn)(void);
typedef CFStringRef (COREAUDIO_WINDOWS_CALL *CFStringMakeConstantStringFn)(
    const char *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileDisposeFn)(
    ExtAudioFileRef);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileReadFn)(
    ExtAudioFileRef, UInt32 *, AudioBufferList *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileSeekFn)(
    ExtAudioFileRef, SInt64);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileSetPropertyFn)(
    ExtAudioFileRef, ExtAudioFilePropertyID, UInt32, const void *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileTellFn)(
    ExtAudioFileRef, SInt64 *);
typedef OSStatus (COREAUDIO_WINDOWS_CALL *ExtAudioFileWrapAudioFileIDFn)(
    AudioFileID, Boolean, ExtAudioFileRef *);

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

#if defined(__x86_64__)
const char * const default_modules[] = {
    "ucrtbase.dll",
    "vcruntime140.dll",
    "vcruntime140_1.dll",
    "msvcp140.dll",
    "icudt62.dll",
    "libicuuc.dll",
    "libicuin.dll",
    "objc.dll",
    "ASL.dll",
    "libdispatch.dll",
    "CoreFoundation.dll",
    "CoreAudioToolbox.dll",
};
#else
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
#endif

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

std::string runtime_directory(const std::string &base)
{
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

std::string find_dll_directory(const char *dll_directory)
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

bool read_pe_machine(const std::string &path, uint16_t *machine)
{
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    unsigned char dos[0x40];
    if (std::fread(dos, 1, sizeof dos, file) != sizeof dos ||
        dos[0] != 'M' || dos[1] != 'Z') {
        std::fclose(file);
        return false;
    }
    uint32_t pe_offset = static_cast<uint32_t>(dos[0x3c]) |
                         (static_cast<uint32_t>(dos[0x3d]) << 8) |
                         (static_cast<uint32_t>(dos[0x3e]) << 16) |
                         (static_cast<uint32_t>(dos[0x3f]) << 24);
    unsigned char header[6];
    bool ok = std::fseek(file, static_cast<long>(pe_offset), SEEK_SET) == 0 &&
              std::fread(header, 1, sizeof header, file) == sizeof header &&
              header[0] == 'P' && header[1] == 'E' &&
              header[2] == 0 && header[3] == 0;
    if (ok)
        *machine = static_cast<uint16_t>(header[4] |
                                         (static_cast<uint16_t>(header[5]) << 8));
    std::fclose(file);
    return ok;
}

bool validate_runtime_machine(const std::string &directory, std::string *error)
{
    static const uint16_t machine_i386 = 0x014c;
    static const uint16_t machine_amd64 = 0x8664;
#if defined(__x86_64__)
    static const uint16_t expected = machine_amd64;
    const char *host_architecture = "64-bit";
#else
    static const uint16_t expected = machine_i386;
    const char *host_architecture = "32-bit";
#endif
    uint16_t machine = 0;
    std::string path = directory + "/CoreAudioToolbox.dll";
    if (!read_pe_machine(path, &machine))
        return true;
    if (machine == expected)
        return true;

    const char *runtime_architecture = machine == machine_amd64 ? "64-bit" :
                                       machine == machine_i386 ? "32-bit" : "unknown";
    std::string message = "architecture mismatch: ";
    message += path;
    message += " is a ";
    message += runtime_architecture;
    message += " Windows DLL, but this qaac executable is ";
    message += host_architecture;
    if (error)
        *error = message;
    return false;
}

bool checked_range(size_t size, size_t offset, size_t amount)
{
    return offset <= size && amount <= size - offset;
}

uint16_t load_u16(const std::vector<unsigned char> &data, size_t offset)
{
    uint16_t low = data[offset];
    uint16_t high = data[offset + 1];
    return static_cast<uint16_t>(low | (high << 8));
}

uint32_t load_u32(const std::vector<unsigned char> &data, size_t offset)
{
    return static_cast<uint32_t>(data[offset]) |
           (static_cast<uint32_t>(data[offset + 1]) << 8) |
           (static_cast<uint32_t>(data[offset + 2]) << 16) |
           (static_cast<uint32_t>(data[offset + 3]) << 24);
}

bool read_file_bytes(const std::string &path, std::vector<unsigned char> *data)
{
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    if (std::fseek(file, 0, SEEK_END) != 0) {
        std::fclose(file);
        return false;
    }
    long length = std::ftell(file);
    if (length <= 0 || std::fseek(file, 0, SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }
    data->resize(static_cast<size_t>(length));
    size_t amount = std::fread(data->data(), 1, data->size(), file);
    std::fclose(file);
    if (amount != data->size()) {
        data->clear();
        return false;
    }
    return true;
}

struct PeSection {
    uint32_t virtual_size;
    uint32_t virtual_address;
    uint32_t raw_size;
    uint32_t raw_offset;
};

bool parse_pe_resource_information(const std::vector<unsigned char> &data,
                                   std::vector<PeSection> *sections,
                                   uint32_t *resource_rva)
{
    if (!checked_range(data.size(), 0, 0x40) || data[0] != 'M' || data[1] != 'Z')
        return false;
    size_t pe_offset = load_u32(data, 0x3c);
    if (!checked_range(data.size(), pe_offset, 24) ||
        data[pe_offset] != 'P' || data[pe_offset + 1] != 'E' ||
        data[pe_offset + 2] != 0 || data[pe_offset + 3] != 0)
        return false;

    size_t coff_offset = pe_offset + 4;
    uint16_t section_count = load_u16(data, coff_offset + 2);
    uint16_t optional_size = load_u16(data, coff_offset + 16);
    size_t optional_offset = coff_offset + 20;
    if (!section_count || section_count > 96 ||
        !checked_range(data.size(), optional_offset, optional_size) ||
        optional_size < 2)
        return false;

    uint16_t magic = load_u16(data, optional_offset);
    size_t data_directory_offset;
    if (magic == 0x10b)
        data_directory_offset = 96;
    else if (magic == 0x20b)
        data_directory_offset = 112;
    else
        return false;
    if (optional_size < data_directory_offset + 24)
        return false;
    size_t directory_offset = optional_offset + data_directory_offset;
    if (!checked_range(data.size(), directory_offset, 24))
        return false;
    *resource_rva = load_u32(data, directory_offset + 16);

    size_t section_table = optional_offset + optional_size;
    sections->clear();
    for (uint16_t i = 0; i < section_count; ++i) {
        size_t offset = section_table + static_cast<size_t>(i) * 40;
        if (!checked_range(data.size(), offset, 40))
            return false;
        PeSection section = {
            load_u32(data, offset + 8),
            load_u32(data, offset + 12),
            load_u32(data, offset + 16),
            load_u32(data, offset + 20)
        };
        sections->push_back(section);
    }
    return true;
}

bool rva_to_file_offset(const std::vector<PeSection> &sections,
                        size_t file_size, uint32_t rva, size_t *offset)
{
    for (size_t i = 0; i < sections.size(); ++i) {
        const PeSection &section = sections[i];
        uint32_t span = section.virtual_size > section.raw_size ?
                        section.virtual_size : section.raw_size;
        uint64_t end = static_cast<uint64_t>(section.virtual_address) + span;
        if (rva < section.virtual_address || rva >= end)
            continue;
        uint32_t delta = rva - section.virtual_address;
        if (delta >= section.raw_size)
            return false;
        uint64_t file_offset = static_cast<uint64_t>(section.raw_offset) + delta;
        if (file_offset >= file_size)
            return false;
        *offset = static_cast<size_t>(file_offset);
        return true;
    }
    return false;
}

bool read_resource_entries(const std::vector<unsigned char> &data,
                           size_t resource_file_offset,
                           uint32_t directory_offset,
                           std::vector<std::pair<uint32_t, uint32_t> > *entries)
{
    uint64_t combined_offset = static_cast<uint64_t>(resource_file_offset) +
                               directory_offset;
    if (combined_offset >= data.size())
        return false;
    size_t offset = static_cast<size_t>(combined_offset);
    if (!checked_range(data.size(), offset, 16))
        return false;
    uint16_t named_count = load_u16(data, offset + 12);
    uint16_t id_count = load_u16(data, offset + 14);
    size_t count = static_cast<size_t>(named_count) + id_count;
    if (count > 4096 || !checked_range(data.size(), offset + 16, count * 8))
        return false;

    entries->clear();
    for (size_t i = 0; i < count; ++i) {
        size_t entry_offset = offset + 16 + i * 8;
        entries->push_back(std::make_pair(load_u32(data, entry_offset),
                                          load_u32(data, entry_offset + 4)));
    }
    return true;
}

bool find_resource_id(const std::vector<unsigned char> &data,
                      size_t resource_file_offset,
                      uint32_t directory_offset, uint32_t id,
                      uint32_t *target)
{
    std::vector<std::pair<uint32_t, uint32_t> > entries;
    if (!read_resource_entries(data, resource_file_offset, directory_offset,
                               &entries))
        return false;
    for (size_t i = 0; i < entries.size(); ++i) {
        uint32_t name = entries[i].first;
        if (!(name & 0x80000000U) && (name & 0x7fffffffU) == id) {
            *target = entries[i].second;
            return true;
        }
    }
    return false;
}

bool find_resource_language(const std::vector<unsigned char> &data,
                            size_t resource_file_offset,
                            uint32_t directory_offset,
                            uint32_t *target)
{
    static const uint32_t english_us = 0x0409;
    std::vector<std::pair<uint32_t, uint32_t> > entries;
    if (!read_resource_entries(data, resource_file_offset, directory_offset,
                               &entries) || entries.empty())
        return false;

    uint32_t first = entries[0].second;
    uint32_t neutral = 0;
    bool have_neutral = false;
    for (size_t i = 0; i < entries.size(); ++i) {
        uint32_t name = entries[i].first;
        if (name & 0x80000000U)
            continue;
        uint32_t language = name & 0x7fffffffU;
        if (language == english_us) {
            *target = entries[i].second;
            return true;
        }
        if (!language) {
            neutral = entries[i].second;
            have_neutral = true;
        }
    }
    *target = have_neutral ? neutral : first;
    return true;
}

std::string scan_file_version(const std::string &path)
{
    static const uint32_t resource_type_version = 16;
    static const uint32_t version_info_id = 1;
    std::vector<unsigned char> data;
    std::vector<PeSection> sections;
    uint32_t resource_rva = 0;
    if (!read_file_bytes(path, &data) ||
        !parse_pe_resource_information(data, &sections, &resource_rva) ||
        !resource_rva)
        return std::string();

    size_t resource_file_offset = 0;
    if (!rva_to_file_offset(sections, data.size(), resource_rva,
                            &resource_file_offset))
        return std::string();

    uint32_t type_target = 0;
    uint32_t name_target = 0;
    uint32_t language_target = 0;
    if (!find_resource_id(data, resource_file_offset, 0,
                          resource_type_version, &type_target) ||
        !(type_target & 0x80000000U) ||
        !find_resource_id(data, resource_file_offset,
                          type_target & 0x7fffffffU,
                          version_info_id, &name_target) ||
        !(name_target & 0x80000000U) ||
        !find_resource_language(data, resource_file_offset,
                                name_target & 0x7fffffffU,
                                &language_target) ||
        (language_target & 0x80000000U))
        return std::string();

    uint32_t data_entry_offset = language_target & 0x7fffffffU;
    uint64_t combined_entry_offset =
        static_cast<uint64_t>(resource_file_offset) + data_entry_offset;
    if (combined_entry_offset >= data.size())
        return std::string();
    size_t data_entry = static_cast<size_t>(combined_entry_offset);
    if (!checked_range(data.size(), data_entry, 16))
        return std::string();
    uint32_t version_rva = load_u32(data, data_entry);
    uint32_t version_size = load_u32(data, data_entry + 4);
    size_t version_offset = 0;
    if (!rva_to_file_offset(sections, data.size(), version_rva,
                            &version_offset) ||
        !checked_range(data.size(), version_offset, version_size) ||
        version_size < 52)
        return std::string();

    size_t scan_end = version_offset + version_size;
    for (size_t offset = version_offset;
         offset <= scan_end - 52; ++offset) {
        if (load_u32(data, offset) != 0xfeef04bdU)
            continue;
        uint32_t version_ms = load_u32(data, offset + 8);
        uint32_t version_ls = load_u32(data, offset + 12);
        char result[64];
        std::snprintf(result, sizeof result, "%u.%u.%u.%u",
                      version_ms >> 16, version_ms & 0xffff,
                      version_ls >> 16, version_ls & 0xffff);
        return result;
    }
    return std::string();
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
            "directory containing Apple's CoreAudio DLLs";
        set_error(error, initialization_error);
        return false;
    }

    if (!validate_runtime_machine(directory, &initialization_error)) {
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
