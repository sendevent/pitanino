# Screens rendered on the host into PNGs (no board needed): LVGL with the firmware's
# Kconfig settings, the GUI's drawing code, stubs for the rest. `make` writes out/*.png.
# Needs a firmware build first (build/config/sdkconfig.h for LVGL's settings) and
# python3 with Pillow.

ROOT    := ../..
LVGL    := $(ROOT)/managed_components/lvgl__lvgl
COMP    := $(ROOT)/components
GUI     := $(ROOT)/main/gui

CC      ?= gcc
INC     := -Istub -Iout -I$(LVGL) -I$(LVGL)/src -I$(ROOT)/main -I$(GUI) \
           $(foreach c,music i18n uiutil beetles touch_cal netutil course,-I$(COMP)/$(c)/include)
DEFS    := -DLV_CONF_KCONFIG_EXTERNAL_INCLUDE='"sim_kconfig.h"'
CFLAGS  := -std=gnu17 -O1 -g $(DEFS) $(INC) -w

LV_SRC  := $(shell find $(LVGL)/src -name '*.c')
LV_OBJ  := $(patsubst $(LVGL)/%.c,out/lvgl/%.o,$(LV_SRC))
APP_SRC := $(GUI)/theme.c $(GUI)/widgets.c $(GUI)/staff.c $(GUI)/glyphs.c $(wildcard $(GUI)/fonts/*.c) \
           $(GUI)/dialogs.c $(foreach c,music i18n uiutil beetles netutil course,$(wildcard $(COMP)/$(c)/*.c)) stub/stubs.c sim_main.c sim_beetles.c sim_home.c sim_songs.c sim_splash.c sim_settings.c sim_course.c sim_fonts.c sim_who.c
APP_OBJ := $(patsubst %.c,out/app/%.o,$(notdir $(APP_SRC)))

.PHONY: all clean
all: out/sim
	cd out && ./sim && python3 ../ppm2png.py *.ppm

out/sim_kconfig.h: $(ROOT)/build/config/sdkconfig.h
	@mkdir -p out
	grep '^#define CONFIG_LV_' $< > $@

out/lvgl/%.o: $(LVGL)/%.c out/sim_kconfig.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

out/liblvgl.a: $(LV_OBJ)
	ar rcs $@ $^

vpath %.c $(sort $(dir $(APP_SRC)))
out/app/%.o: %.c out/sim_kconfig.h $(wildcard $(GUI)/*.h) $(wildcard $(COMP)/*/include/*.h) $(GUI)/scr_beetles.c $(GUI)/scr_home.c $(GUI)/scr_songs.c $(GUI)/scr_splash.c $(GUI)/scr_settings.c $(GUI)/scr_course.c $(GUI)/scr_who.c sim.h
	@mkdir -p out/app
	$(CC) $(CFLAGS) -c $< -o $@

out/sim: $(APP_OBJ) out/liblvgl.a
	$(CC) $^ -o $@ -lm

clean:
	rm -rf out
