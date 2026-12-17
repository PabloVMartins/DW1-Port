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
