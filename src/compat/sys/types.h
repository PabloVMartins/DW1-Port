/* Substitui o sys/types.h do PsyQ. O da Sony redefine tipos BSD antigos (quad, uid_t,
 * time_t, off_t, size_t...) que conflitam com os do sistema. Aqui ficam so os tipos
 * "u_*" que os cabecalhos das bibliotecas da Sony usam; o resto vem do sistema.
 * u_long TEM de ter 4 bytes (estruturas do PS1): vale no Windows (LLP64) e em Linux -m32. */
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
