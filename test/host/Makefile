# Host unit tests for the platform-independent code (components/music, touch_cal, i18n, netutil, pianobank, usbmidi, uiutil, beetles, course).
# Built with AddressSanitizer + UndefinedBehaviorSanitizer; `make` builds and runs.

IDF_PATH ?= $(HOME)/esp/esp-idf
UNITY    := $(IDF_PATH)/components/unity/unity/src
MUSIC    := ../../components/music
TCAL     := ../../components/touch_cal
I18N     := ../../components/i18n
NETU     := ../../components/netutil
PBANK    := ../../components/pianobank
UMIDI    := ../../components/usbmidi
UIU      := ../../components/uiutil
BTL      := ../../components/beetles
CRS      := ../../components/course

CC      ?= gcc
CFLAGS  := -std=gnu17 -g -O1 -Wall -Wextra -Werror -Wno-unused-parameter \
           -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer \
           -I$(MUSIC)/include -I$(TCAL)/include -I$(I18N)/include -I$(NETU)/include -I$(PBANK)/include -I$(UMIDI)/include -I$(UIU)/include -I$(BTL)/include -I$(CRS)/include -I$(UNITY) -DUNITY_INCLUDE_DOUBLE
LDFLAGS := -fsanitize=address,undefined,float-cast-overflow -lm

SRC     := $(wildcard $(MUSIC)/*.c) $(wildcard $(TCAL)/*.c) $(wildcard $(I18N)/*.c) $(wildcard $(NETU)/*.c) $(wildcard $(PBANK)/*.c) $(wildcard $(UMIDI)/*.c) $(wildcard $(UIU)/*.c) $(wildcard $(BTL)/*.c) $(wildcard $(CRS)/*.c) $(wildcard test_*.c) runner.c $(UNITY)/unity.c
OUT     := out/tests

.PHONY: all run clean
all: run

$(OUT): $(SRC) $(wildcard $(MUSIC)/include/*.h) $(wildcard $(TCAL)/include/*.h) $(wildcard $(I18N)/include/*.h) $(wildcard $(NETU)/include/*.h) $(wildcard $(PBANK)/include/*.h) $(wildcard $(UMIDI)/include/*.h) $(wildcard $(UIU)/include/*.h) $(wildcard $(BTL)/include/*.h) $(wildcard $(CRS)/include/*.h) $(wildcard *.h)
	@mkdir -p out
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS)

run: $(OUT)
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ./$(OUT)

clean:
	rm -rf out
