#ifndef DW_PRESENT_H
#define DW_PRESENT_H
/* Apresentacao da area de exibicao da GPU em software numa janela SDL3. */
#ifdef __cplusplus
extern "C" {
#endif
/* Abre a janela. Retorna 0 em caso de sucesso. */
int dw_present_init(const char *titulo, int escala);
/* Copia a area de exibicao atual da GPU para a janela. Retorna 0 quando o usuario fechou. */
int dw_present_frame(void);
/* Espera ate o proximo quadro de 60 Hz. */
void dw_present_pace(void);
void dw_present_quit(void);
void dw_present_snapshot(void);
#ifdef __cplusplus
}
#endif
#endif
