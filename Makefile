# wsdc - Makefile para KallistiOS (requiere entorno KOS activo: source environ.sh)
TARGET = wsdc.elf
OBJS = dc/main.o dc/gpu.o dc/osd.o dc/splash.o dc/splash_img.o dc/audio.o dc/input.o dc/ui.o dc/save.o dc/state.o dc/vmufile.o dc/cdrom_hd.o dc/bench.o core/ws.o
ZLIB_INC = $(KOS_BASE)/../kos-ports/zlib/inst/include

# -fbuiltin: KOS compila con -fno-builtin y entonces cada memcpy/memcmp pequeno es una llamada
# EXTRA: -DWSDC_AUTOTEST (botones automaticos para probar en Flycast), -DWS_DCPROF (tiempos por la consola serie)
KOS_CFLAGS += -O3 -fbuiltin -ffast-math -fomit-frame-pointer -fno-strict-aliasing -std=gnu11 -Wno-format-truncation -Icore -I$(ZLIB_INC) $(EXTRA)
# las ROMs se eligen en el explorador (/cd, /rd, /pc); para un disco: ./make-disc.sh carpeta_roms salida

# Pruebas sin disco: make ROMDISK=ruta/juego.ws mete la ROM en un romdisk (/rd/game.ws) dentro del .elf
.DEFAULT_GOAL := all
ifdef ROMDISK
OBJS += romdisk.o
KOS_CFLAGS += -DWSDC_ROMDISK
romdisk.o: $(ROMDISK)
	rm -rf romdisk_dir && mkdir -p romdisk_dir && cp "$(ROMDISK)" romdisk_dir/game.ws
	$(KOS_GENROMFS) -f romdisk.img -d romdisk_dir > /dev/null
	$(KOS_BASE)/utils/bin2o/bin2o romdisk.img romdisk romdisk.o
	rm -rf romdisk_dir romdisk.img
endif

all: rm-elf $(TARGET)

ifdef KOS_BASE
include $(KOS_BASE)/Makefile.rules
endif

clean: rm-elf
	-rm -f $(OBJS) romdisk.o

rm-elf:
	-rm -f $(TARGET)

$(TARGET): $(OBJS)
	kos-cc -o $(TARGET) $(OBJS) $(KOS_LIBS) -L$(KOS_BASE)/../kos-ports/lib -lz -Wl,--wrap=cdrom_read_toc

run: $(TARGET)
	$(KOS_LOADER) $(TARGET)

# --- Pruebas en PC (sin KOS) ---
CORE_SRC = core/ws.c
CFLAGS_PC = -O2 -Wall -Wextra

pc-test:
	python3 tests/gen_vectors.py tests/vectors.txt
	gcc $(CFLAGS_PC) -o /tmp/wsdc_test tests/test_core.c $(CORE_SRC) && /tmp/wsdc_test
	gcc $(CFLAGS_PC) -o /tmp/wsdc_cpu tests/test_cpu.c $(CORE_SRC) && /tmp/wsdc_cpu tests/vectors.txt
	gcc $(CFLAGS_PC) -o /tmp/wsdc_audio tests/test_audio.c $(CORE_SRC) && /tmp/wsdc_audio
	gcc $(CFLAGS_PC) -o /tmp/wsdc_video tests/test_video.c $(CORE_SRC) && /tmp/wsdc_video
	gcc $(CFLAGS_PC) -o /tmp/wsdc_eeprom tests/test_eeprom.c $(CORE_SRC) && /tmp/wsdc_eeprom
	gcc $(CFLAGS_PC) -o /tmp/wsdc_dma tests/test_dma.c $(CORE_SRC) && /tmp/wsdc_dma
	gcc $(CFLAGS_PC) -o /tmp/wsdc_window tests/test_window.c $(CORE_SRC) && /tmp/wsdc_window
	gcc $(CFLAGS_PC) -o /tmp/wsdc_clip tests/test_clip.c && /tmp/wsdc_clip
	gcc $(CFLAGS_PC) -o /tmp/wsdc_proj tests/test_proj.c -lm && /tmp/wsdc_proj

pc-run:
	gcc -O2 -Wall -o /tmp/wsdc_pcrun pc/pcrun.c $(CORE_SRC)

pc-bench:
	gcc -O2 -DWS_PROFILE -o /tmp/wsdc_bench tests/bench.c $(CORE_SRC) && /tmp/wsdc_bench

# gpu.c contra un KOS simulado. Sin ROM: solo el caso sintetico (atlas B). Con ROM: make pc-gpu ROM=rom.ws
pc-gpu:
	gcc -O2 -Itests/kos_stub -o /tmp/wsdc_gpu tests/test_gpu.c tests/kos_stub/kos_stub.c dc/gpu.c core/ws.c -lm
	for r in 0 1 2; do /tmp/wsdc_gpu --syn 8 $$r || exit 1; done
	if [ -n "$(ROM)" ]; then for r in 0 1 2; do /tmp/wsdc_gpu "$(ROM)" 600 $$r || exit 1; done; fi
