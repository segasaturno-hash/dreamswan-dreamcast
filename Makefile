# wsdc - Makefile para KallistiOS (requiere entorno KOS activo: source environ.sh)
TARGET = wsdc.elf
OBJS = dc/main.o dc/gpu.o core/ws.o

KOS_CFLAGS += -O3 -ffast-math -fomit-frame-pointer -fno-strict-aliasing -std=gnu11 -Icore
# Ruta de la ROM en el disco/dc-tool (ej. -DROM_PATH=\"/pc/home/user/game.ws\" para dc-tool-ip)
# KOS_CFLAGS += -DROM_PATH=\"/cd/game.ws\"

all: rm-elf $(TARGET)

ifdef KOS_BASE
include $(KOS_BASE)/Makefile.rules
endif

clean: rm-elf
	-rm -f $(OBJS)

rm-elf:
	-rm -f $(TARGET)

$(TARGET): $(OBJS)
	kos-cc -o $(TARGET) $(OBJS) $(KOS_LIBS)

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
