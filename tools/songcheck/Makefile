# Host tool: the firmware's song parser on the PC (see songcheck.c, songcheck.py)
MUSIC := ../../components/music
out/songcheck: songcheck.c $(wildcard $(MUSIC)/*.c) $(wildcard $(MUSIC)/include/*.h)
	@mkdir -p out
	$(CC) -std=gnu17 -O1 -Wall -Wextra -Wno-unused-parameter -I$(MUSIC)/include songcheck.c $(wildcard $(MUSIC)/*.c) -o $@ -lm
