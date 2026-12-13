# Werkzeug Toolbelt: host tests (no board, no Pico SDK).
#   make -C test

CC ?= cc
CFLAGS = -std=c99 -O1 -g -Wall -Wextra -Werror -Wno-format-truncation -I../src -I../fatfs
FATFS_CFLAGS = -std=c99 -O1 -g -w -I../src -I../fatfs

CORE = ../src/tb_crc.c ../src/tb_image.c ../src/tb_copy.c ../src/tb_disk.c ../src/tb_state.c \
       ../src/tb_config.c ../src/tb_menu.c ../src/tb_boot.c ../src/tb_sys.c ../src/diskio.c

all: test

tb_test: tb_test.c simflash.h $(CORE) $(wildcard ../src/*.h) fatfs.o
	$(CC) $(CFLAGS) -o $@ tb_test.c $(CORE) fatfs.o

fatfs.o: ../fatfs/ff.c ../fatfs/ffunicode.c ../fatfs/ffconf.h
	$(CC) $(FATFS_CFLAGS) -c -o ff.o ../fatfs/ff.c
	$(CC) $(FATFS_CFLAGS) -c -o ffunicode.o ../fatfs/ffunicode.c
	ld -r -o $@ ff.o ffunicode.o

test: tb_test
	./tb_test

clean:
	rm -f tb_test mkimage *.o

.PHONY: all test clean

mkimage: mkimage.c simflash.h $(CORE) fatfs.o
	$(CC) $(CFLAGS) -o $@ mkimage.c $(CORE) fatfs.o
