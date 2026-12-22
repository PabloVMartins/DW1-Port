/* Freeze watchdog (Windows). A side thread checks that the main loop keeps presenting frames.
 * If it stops for a few seconds it writes to the log where the main thread is stuck (module
 * offsets of the instruction pointer and of the code addresses found on the stack), so a freeze
 * that cannot be reproduced can be located with the unstripped build. Nothing is changed in the
 * game: the main thread is paused only for the moment of the read. */
#ifdef _WIN32
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

static volatile LONG frames;
static HANDLE main_thread;
static uintptr_t img_base, img_size;

void dw_watchdog_tick(void) { InterlockedIncrement(&frames); }

static DWORD WINAPI watch(LPVOID unused)
{
    LONG last = -1; int still = 0, reported = 0;
    (void)unused;
    for (;;) {
        Sleep(500);
        LONG now = frames;
        if (now == 0) continue;                   /* the game has not started presenting yet (launcher) */
        if (now != last) {
            if (reported) { fprintf(stderr, "[watchdog] the main loop is running again\n"); reported = 0; }
            last = now; still = 0; continue;
        }
        if (++still < 16 || reported) continue;      /* 8 s without a frame */
        reported = 1;
        {
            CONTEXT c; DWORD *sp; int i, n = 0;
            c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
            if (SuspendThread(main_thread) == (DWORD)-1) continue;
            if (GetThreadContext(main_thread, &c)) {
                fprintf(stderr, "[watchdog] no frame for 8 s. eip=+0x%lX esp=0x%lX ebp=0x%lX eax=0x%lX\n",
                        (unsigned long)(c.Eip - img_base), (unsigned long)c.Esp, (unsigned long)c.Ebp, (unsigned long)c.Eax);
                fprintf(stderr, "[watchdog] code addresses on the stack:");
                sp = (DWORD *)(uintptr_t)c.Esp;
                for (i = 0; i < 512 && n < 40; i++) {
                    DWORD v;
                    if (IsBadReadPtr(sp + i, 4)) break;
                    v = sp[i];
                    if (v >= img_base && v < img_base + img_size) { fprintf(stderr, " +0x%lX", (unsigned long)(v - img_base)); n++; }
                }
                fprintf(stderr, "\n");
            }
            ResumeThread(main_thread);
            fflush(stderr);
        }
    }
    return 0;
}

void dw_watchdog_start(void)
{
    HMODULE m = GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dh = (IMAGE_DOS_HEADER *)m;
    IMAGE_NT_HEADERS *nh = (IMAGE_NT_HEADERS *)((char *)m + dh->e_lfanew);
    img_base = (uintptr_t)m; img_size = nh->OptionalHeader.SizeOfImage;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_thread,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) return;
    CreateThread(NULL, 0, watch, NULL, 0, NULL);
}
#else
void dw_watchdog_tick(void) {}
void dw_watchdog_start(void) {}
#endif
