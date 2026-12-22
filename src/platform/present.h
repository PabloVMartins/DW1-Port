#ifndef DW_PRESENT_H
#define DW_PRESENT_H
/* Presents the software GPU display area in an SDL3 window. */
#ifdef __cplusplus
extern "C" {
#endif
/* Opens the window. Returns 0 on success. */
int dw_present_init(const char *title, int scale);
/* Copies the GPU's current display area to the window. Returns 0 when the user closed it. */
int dw_present_frame(void);
/* Waits until the next 60 Hz frame. */
void dw_present_pace(void);
void dw_present_quit(void);
void dw_present_snapshot(void);
#ifdef __cplusplus
}
#endif
#endif
