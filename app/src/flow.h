/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#ifndef SC_FLOW_H
#define SC_FLOW_H
#include "common.h"
#include <stdbool.h>
#include <SDL2/SDL.h>
struct sc_screen;
#ifdef __WINDOWS__
void sc_flow_open(struct sc_screen *);
void sc_flow_tick(void);
void sc_flow_messages(void);
void sc_flow_record_mouse(struct sc_screen *,const SDL_MouseButtonEvent *);
bool sc_flow_capture_event(struct sc_screen *,const SDL_Event *);
void sc_flow_capture_draw(struct sc_screen *);
int sc_flow_panel_width(struct sc_screen *);
void sc_flow_panel_layout(struct sc_screen *);
void sc_flow_close(void);
bool sc_flow_active(void);
bool sc_flow_busy(void);
void sc_flow_stop(void);
bool sc_flow_test(void);
bool sc_flow_test_ocr(void);
#else
static inline void sc_flow_open(struct sc_screen *s) {(void)s;}
static inline void sc_flow_tick(void) {}
static inline void sc_flow_messages(void) {}
static inline void sc_flow_record_mouse(struct sc_screen *s,const SDL_MouseButtonEvent *m) {(void)s;(void)m;}
static inline bool sc_flow_capture_event(struct sc_screen *s,const SDL_Event *e) {(void)s;(void)e;return false;}
static inline void sc_flow_capture_draw(struct sc_screen *s) {(void)s;}
static inline int sc_flow_panel_width(struct sc_screen *s) {(void)s;return 0;}
static inline void sc_flow_panel_layout(struct sc_screen *s) {(void)s;}
static inline void sc_flow_close(void) {}
static inline bool sc_flow_active(void) {return false;}
static inline bool sc_flow_busy(void) {return false;}
static inline void sc_flow_stop(void) {}
#endif
#endif
