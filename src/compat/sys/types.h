/* Replaces PsyQ's sys/types.h. Sony's redefines old BSD types (quad, uid_t,
 * time_t, off_t, size_t...) that conflict with the system ones. Only the
 * "u_*" types that the Sony library headers use stay here; the rest comes from the system.
 * u_long MUST be 4 bytes (PS1 structures): holds on Windows (LLP64) and on Linux -m32. */
#ifndef DW_COMPAT_SYS_TYPES_H
#define DW_COMPAT_SYS_TYPES_H

#include_next <sys/types.h>
#include <stddef.h>

#ifndef _UCHAR_T
#define _UCHAR_T
typedef unsigned char u_char;
#endif
#ifndef _USHORT_T
#define _USHORT_T
typedef unsigned short u_short;
#endif
#ifndef _UINT_T
#define _UINT_T
typedef unsigned int u_int;
#endif
#ifndef _ULONG_T
#define _ULONG_T
typedef unsigned long u_long;
#endif

typedef char dw_u_long_is_4_bytes[sizeof(unsigned long) == 4 ? 1 : -1];

#endif
