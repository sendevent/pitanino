# Host unit tests for the platform-independent code (components/music).
# Built with AddressSanitizer + UndefinedBehaviorSanitizer; `make` builds and runs.

IDF_PATH ?= $(HOME)/esp/esp-idf
UNITY    := $(IDF_PATH)/components/unity/unity/src
MUSIC    := ../../components/music

CC      ?= gcc
CFLAGS  := -std=gnu17 -g -O1 -Wall -Wextra -Werror -Wno-unused-parameter \
           -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer \
           -I$(MUSIC)/include -I$(UNITY) -DUNITY_INCLUDE_DOUBLE
LDFLAGS := -fsanitize=address,undefined,float-cast-overflow -lm

SRC     := $(wildcard $(MUSIC)/*.c) $(wildcard test_*.c) runner.c $(UNITY)/unity.c
OUT     := out/tests

.PHONY: all run clean
all: run

$(OUT): $(SRC) $(wildcard $(MUSIC)/include/*.h) $(wildcard *.h)
	@mkdir -p out
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS)

run: $(OUT)
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ./$(OUT)

clean:
	rm -rf out
