// The host renderer: a 320 x 240 display in memory, a clock the scenes move
#pragma once
#include <stdint.h>

extern uint32_t sim_now_ms;
// Draws the active screen and writes it to <name>.ppm
void sim_shot(const char *name);
// The scenes of each screen; tag = the language ("en"...)
void sim_beetles(const char *tag);
void sim_home(const char *tag);
void sim_songs(const char *tag);
void sim_splash(const char *tag);
void sim_settings(const char *tag);
void sim_course(const char *tag);
void sim_fonts(const char *tag);
void sim_who(const char *tag);
