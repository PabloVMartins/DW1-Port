/* Mensagem de erro na abertura: no console e, no Windows, numa janela
   (pelo atalho do menu Iniciar nao ha console). Arquivo separado porque windows.h
   conflita com os tipos da Sony (RECT etc.). */
#include <stdio.h>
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

/* Shift apertado ao abrir: mostra o menu inicial mesmo se foi desativado */
int dw_launcher_shift(void)
{
#ifdef _WIN32
    return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
#else
    return 0;
#endif
}

/* numero de processadores logicos (para as threads da GPU) */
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
