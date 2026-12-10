#ifndef COREAUDIO_CALLING_CONVENTION_H
#define COREAUDIO_CALLING_CONVENTION_H

#if defined(__x86_64__) && defined(__linux__)
#define COREAUDIO_WINDOWS_CALL __attribute__((ms_abi))
#else
#define COREAUDIO_WINDOWS_CALL
#endif

#endif
