/* Startup error message: on the console and, on Windows, in a window
   (there is no console when started from the Start menu shortcut). Separate file because windows.h
   conflicts with the Sony types (RECT etc.). */
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif
void dw_fatal(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
#ifdef _WIN32
    MessageBoxA(NULL, msg, "Digimon World", MB_OK | MB_ICONERROR);
#endif
}

/* Shift held at startup: shows the launcher even if it was turned off */
int dw_launcher_shift(void)
{
#ifdef _WIN32
    return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
#else
    return 0;
#endif
}

/* number of logical processors (for the GPU threads) */
#ifndef _WIN32
#include <unistd.h>
#endif
int dw_cpu_count(void)
{
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (int)si.dwNumberOfProcessors;
#else
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (int)n : 1;
#endif
}

/* monotonic clock in nanoseconds */
#include <stdint.h>
#ifndef _WIN32
#include <time.h>
#endif
uint64_t dw_now_ns(void)
{
#ifdef _WIN32
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

/* Horizon Lab menu (cheats, SELECT on pause): hidden, DW_LAB=1 shows it */
int dw_lab_enabled(void)
{
    static int v = -1;
    if (v < 0) { const char *e = getenv("DW_LAB"); v = e && *e && *e != '0'; }
    return v;
}
