/* touch.h - on-screen controls for phones and tablets (touch.cpp). They press player 1's pad like a
 * controller would: the game never knows which one it was. */
#pragma once

#include <stdint.h>

/* named only, not #include <SDL.h>: SDL.h renames main() on Windows and Android, and runner.cpp, which has
 * it, includes this file */
struct SDL_Renderer;
union SDL_Event;

void     touch_init(void);                 /* once the window is open: shown only where there is a touchscreen */
void     touch_event(const SDL_Event &e);  /* every SDL event: fingers down, moved and up; a controller hides them */
uint16_t touch_mask(void);                 /* the GPAD_* bits the fingers hold now */
bool     touch_rewind_held(void);          /* a finger is on REWIND */
bool     touch_take_save(void);            /* SAVE was tapped since the last call */
bool     touch_take_load(void);            /* LOAD was tapped since the last call */
void     touch_set_tools(bool on);         /* SAVE, LOAD and REWIND exist (off in an online game) */
void     touch_draw(SDL_Renderer *r, int w, int h);   /* over the finished picture, w x h the window's pixels */
int      touch_selftest(void);             /* BR_TOUCH_SELFTEST=1: no window, no ROM; 0 = pass */
