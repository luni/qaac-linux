#ifndef __MACTYPES__
#define __MACTYPES__

#include <stdint.h>

typedef unsigned char      UInt8;
typedef signed char        SInt8;
typedef unsigned short     UInt16;
typedef signed short       SInt16;
typedef unsigned int       UInt32;
typedef signed int         SInt32;
#if defined(_MSC_VER)
#define COREAUDIO_ABI_ALIGN8
#else
#define COREAUDIO_ABI_ALIGN8 __attribute__((aligned(8)))
#endif

#if defined(__x86_64__) && defined(__linux__)
#define COREAUDIO_WINDOWS_CALL __attribute__((ms_abi))
#else
#define COREAUDIO_WINDOWS_CALL
#endif

typedef int64_t            SInt64 COREAUDIO_ABI_ALIGN8;
typedef uint64_t           UInt64 COREAUDIO_ABI_ALIGN8;
typedef float              Float32;
typedef double             Float64 COREAUDIO_ABI_ALIGN8;

typedef unsigned int       FourCharCode;
typedef SInt32             OSStatus;
typedef FourCharCode       OSType;
typedef unsigned char      Boolean;
typedef SInt32             ComponentResult;
struct ComponentInstanceRecord {
  SInt32              data[1];
};
typedef struct ComponentInstanceRecord  ComponentInstanceRecord;
typedef ComponentInstanceRecord *       ComponentInstance;

typedef UInt16             UniChar;

enum {
  kVariableLengthArray          = 1
};
#endif
