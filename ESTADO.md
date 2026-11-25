# wsdc — WonderSwan para Dreamcast (estado)

Lee esto primero al retomar. Trabajar UN paso cada vez, guardar, y esperar "sigue".
NO volver a empezar: comprobar este fichero y `make pc-test` antes de tocar nada.

## 2026-11-25: COMPILADO EN KOS 2.2.2 Y JUGABLE EN FLYCAST (lo de abajo, "sin probar", queda superado)
Compilar: `source ~/dc/kos/environ.sh; make` (o `make ROMDISK=rom.ws` para un .elf con la ROM dentro).
Disco: `./make-disc.sh carpeta_roms salida [TITULO]` -> GDI (GDEMU/Flycast) con las ROMs en la raiz de /cd.
Pruebas: `make pc-test`, `make pc-gpu ROM=rom.ws`, regresion `tests/regress.c` (hash de video/audio/registros con una
ROM real y botones fijos; con Makaimura: software 5688f41a, escena 1868f007; audio 6d4170bc desde el cambio de voz).
EXTRA="-DWSDC_AUTOTEST" pulsa botones solo (para Flycast); EXTRA="-DWS_DCPROF" saca tiempos por la consola serie.

Frontend nuevo (dc/):
- `ui.c`: explorador de ROMs (/cd, /rd, /pc, /sd; .ws/.wsc; carpetas; nombres largos por Rock Ridge) y menu de pausa
  (L+R+START): Pantalla Ajustada/Original x1/x2/Completa, Mostrar FPS, Intercambiar A/B, Giro vertical, Reiniciar,
  Cargar otra ROM, Salir. Ajustes solo en RAM (no se guardan en la VMU).
- `osd.c`: texto con la fuente de la BIOS (ISO-8859-1, con acentos) en una textura; lista TR. FPS: "75.7 FPS 59 img CPU 43%".
- `audio.c`: 24 kHz (la WS mezcla a 24 kHz), bloques de 1024 tramas, cebado y control de ritmo +-0,5 % (DRC). El petardeo
  era el anillo vacio en cada peticion de KOS (bloques de 4096 con ceros dentro) + CPU sin margen. Ahora 0 huecos en Flycast
  salvo en la zona mas pesada cuando la CPU llega al 100 %.
- `input.c`: horizontal cruceta=X, stick=Y, L+cruceta=Y, A/Y=A, B/X=B; vertical cruceta=Y girada con la pantalla,
  stick/botones frontales=X, L=B, R=A (sentido de giro SIN verificar con un juego vertical real).
- `gpu.c`: Direct Rendering (store queues), vistas (proj.h: proj_make/proj_apply), lista TR, gpu_wait_render aparte.
- `cdrom_hd.c`: TOC de alta densidad para GDI (del port de BennuGD2). Carga de ROM con fs_read en bloques de 256 KB a bufer
  alineado: 2 MB en ~1 s desde el GDI (con fread eran ~20 s). ROM sin copia doble (`ws_load_rom_owned`).

Optimizaciones del nucleo (todas con regresion identica bit a bit salvo el canal de voz):
- Bucle de espera EXACTO (`idle_check`): en saltos hacia atras, si el estado se repite sin efectos (escrituras, IN/OUT, IRQ)
  se descuentan las vueltas enteras que caben en la linea. Makaimura: 12053 -> 5621 instr/frame.
- `always_inline` en el camino caliente de la CPU, prefijos por tabla, paridad por tabla (en SH4 era una llamada), campos
  calientes al principio del struct, -fbuiltin (KOS compila con -fno-builtin).
- Bandas de escena que solo cambian el scroll comparten la copia de mapas/OAM (`bsnap.ref`); limite de bandas 64 en main
  (Makaimura en juego: ~47 bandas por parallax; con 32 caia ~60 lineas/frame al render por software).
- Canal de voz: muestra de 8 bits completa (antes solo el nibble alto). Puerto 0x94 (volumen de voz) sigue sin emular.

MEDIDAS Flycast (Makaimura): intro/titulo 75 FPS, 60 img, CPU ~43 %. Juego con parallax: CPU emulada ~9 ms/frame,
escena ~1,6 ms, sonido ~0,8 ms -> CPU 90-100 %, 75 FPS emulados pero 35-55 img.
OJO CALIBRACION: 10 M vueltas de "dt; bf" tardan 50 ms en Flycast y 100-200 ms en una SH4 real: FLYCAST ES 2-4x OPTIMISTA.
En consola real lo esperable es que el juego no llegue a velocidad completa en las zonas pesadas. Siguiente paso grande:
nucleo de CPU mucho mas rapido (flags perezosos + registros en locales, o recompilador V30->SH4).
Pendiente tambien: guardar EEPROM/SRAM en la VMU, ajustes en la VMU, limite de 32 sprites/linea, Hyper Voice, puerto 0x94,
CDI para CD-R, probar en consola real.

## Hecho (verificado con `make pc-test`: todo en verde)
- `core/ws.c`, `core/ws.h`: núcleo C portable (CPU V30MZ, bus/bancos, IRQ, timers, vídeo mono+color, audio 4 canales).
- `tests/`: 23.636 vectores de CPU (gen_vectors.py), tests de núcleo, audio y vídeo color. ~77x tiempo real en PC (`make pc-bench`).
- **Render por escena para PVR (de una sesión anterior, ya en el núcleo)**: `ws_scene_t` describe cada frame en bandas de líneas
  con quads de tiles agrupados por paleta + sprites; atlas 4bpp twiddled 256x256 (32x32 tiles), paletas ARGB4444, atlas B para
  tiles reescritos a mitad de frame; respaldo por software si la escena desborda (`sw_from`).
  API: `ws_set_scene_mode`, `ws_run_visible`/`ws_run_vblank`, `ws_scene`, `ws_tile_encode_pvr4`.
- `dc/gpu.c`, `dc/gpu.h` (191 líneas): backend PVR que consume la escena (BG en lista OP, FG+sprites en PT, sube solo tiles sucios).
- `tests/test_scene.c`: test de oro (rasterizador de referencia sobre el atlas twiddled vs. modo software). Necesita una ROM: `test_scene rom.ws [frames]`.
- `pc/pcplay.c`: ejecuta una ROM con entradas simuladas y vuelca PPM. `pc/pcrun.c`: igual, más simple.

## Cableado (2026-11-23 tarde) / sin probar
- `dc/main.c` YA usa el render por PVR (`gpu_init`, modo escena, `ws_run_visible` -> `gpu_upload` -> `gpu_draw` -> `ws_run_vblank`)
  y el `Makefile` compila `dc/gpu.o`. Audio por AICA cableado en `dc/main.c` (snd_stream, 44100 Hz estéreo PCM16; el callback de KOS
  pide/devuelve BYTES; sondeo desde el bucle principal, sin hilos). NO compilado ni oído en Dreamcast; deriva de reloj no tratada.
- Riesgo conocido: `core/ws.c` usa `aligned_alloc` (si newlib no lo tiene, cambiar a `memalign`).
- `test_scene` no está en el `Makefile` (necesita ROM; ver resultado en Pendiente 0).
- Nada de `dc/` está compilado: el contenedor no tiene toolchain sh-elf (el proxy bloquea gnu.org y sourceware.org).
  Las llamadas a KOS de `dc/main.c` se contrastaron con las cabeceras de KOS (31-oct-2026); `gpu.c` no.
- ROM real (Buffers Evolution): solo probado el arranque con `test_scene` (Pendiente 0). El usuario NO quiere que se
  pruebe/optimice en bucle: un paso cada vez, solo cuando diga "sigue".

## Pendiente (en este orden, un paso cada vez)
0. HECHO 2026-11-23: `test_scene` con Buffers Evolution, 600 frames sin entrada: 0 px de diferencia escena vs software,
   4 frames con respaldo por paleta, ~1 banda y ~816 quads/frame. Solo cubre el arranque (sin pulsar botones).
   La ROM no va en el zip; el usuario la tiene. Ejecutar: `gcc -O2 -o /tmp/test_scene tests/test_scene.c core/ws.c && /tmp/test_scene rom.ws 600`
1. Probar `pcplay` con la ROM pulsando START/A para ver gameplay (opcional, cuando el usuario lo pida).
2. Cablear `gpu.c` en `dc/main.c` y `gpu.o` en el `Makefile`.
3. Compilar en la máquina del usuario (ver abajo) y arreglar errores.
4. EEPROM, DMA, ventanas LCD, rotación vertical; audio por AICA.
5. Taps del ruido y sweep del audio: de memoria, sin contrastar. Ciclos por instrucción: estimados.

## Compilar para Dreamcast (en la máquina del usuario)
    git clone https://github.com/KallistiOS/KallistiOS.git
    docker build -t dcchain:stable --build-arg profile=stable -f KallistiOS/utils/kos-chain/docker/Dockerfile KallistiOS
    docker run -it -v $PWD/wsdc:/wsdc dcchain:stable /bin/bash   # dentro: cd /wsdc && make

## Log 2026-11-23/24 (EEPROM, DMA, ventanas) — todo con test en `make pc-test`
- EEPROM interna y de cartucho (93Cxx), SRAM por tipo, API `ws_save_data`/`ws_ieeprom`. `tests/test_eeprom.c`.
- GDMA (0x40-0x48) y SDMA (0x4A-0x52; Hyper Voice y Hold NO emulados). `tests/test_dma.c`.
- Ventanas LCD (FG y sprites, bit 12 por sprite) en software Y en escena PVR (campos fgwin/fgw/sprwin/sprw en `ws_band_t`,
  puertos 0x08-0x0F rompen bandas). Recorte en `dc/clip.h` (puro, probado por fuerza bruta en `tests/test_clip.c`) y usado en `dc/gpu.c`
  (sin compilar). `tests/test_window.c` compara escena vs software, incluso con la ventana cambiando en cada linea (hblank).
- `tests/scene_ref.h`: rasterizador de referencia compartido por `test_scene` y `test_window`.
- La ROM Buffers Evolution: mono, horizontal, EEPROM 16 Kbit (tipo 0x20). `test_scene` 600 frames: 0 px de diferencia.
- Huecos conocidos: limite de 32 sprites por linea sin emular; la geometria que emite `dc/gpu.c` no se prueba en PC (idea: stubs de KOS).
- Rotacion vertical HECHA (2026-11-24): `dc/proj.h` (`ws_project`, probado en `tests/test_proj.c`), todo `dc/gpu.c` proyecta por `vtx()`; `dc/main.c` gira CW si `ws_is_vertical`, cruceta en grupo Y (L invierte), flanco de X alterna CW/CCW (sentido real sin verificar). Sin compilar en DC.
- PENDIENTE: compilar en la maquina del usuario; limite 32 sprites/linea; Hyper Voice/Hold.
- 2026-11-24 perfil: `aligned_alloc` -> `memalign` (+ `<malloc.h>`) en core/ws.c. Buffers Evolution en modo escena: 3000 frames en 0,29 s (~130x tiempo real en PC); gprof: run_line 89 %, sig_changed y band_finalize 5 % cada uno; la CPU (cpu_step) casi no pesa en esa ROM. Optimizar el nucleo no es prioritario; el cuello en DC sera el envio de vertices a la PVR (688 quads/frame de media).
- 2026-11-24 medicion de fusion de quads (Buffers Evolution, 2700 frames tras el arranque): BG 503 quads/frame; fusibles por adyacencia en el atlas 166 (33 %); 162 repiten el mismo tile (no fusionables con atlas sin wrap); sprites 22/frame. DECISION: NO implementar fusion (ganancia ~160 quads de ~500, y 500 quads x 60 fps = 30k quads/s es trivial para la PVR). Si hay lentitud en DC, mirar relleno (overdraw de BG+FG+sprites a 640x480), no vertices.
- 2026-11-24 `dc/gpu.c` PROBADO EN PC con un KOS simulado (`tests/kos_stub/`, `tests/test_gpu.c`, `make pc-gpu ROM=rom.ws`): compila y rasteriza los vertices que emite (UV, flips, bancos de paleta, ventanas, franja de respaldo, rotaciones 0/1/2) y los compara con el modo software: 0 px de diferencia, 600 frames de Buffers Evolution x 3 rotaciones + caso sintetico con atlas B. Encontro un BUG REAL: el atlas B no estaba cableado en gpu.c (UV fuera de textura con tiles >= 1024). Corregido: segunda textura, subida de `dirtyB`, cabecera por atlas/paleta con cambio solo cuando varia. 5 mutantes de gpu.c detectados (flip V, banco PT, atlas del quad, subida B, id de codificacion B, UV de franja). El stub solo es tan fiel como mi lectura de las cabeceras de KOS: el compilador real puede seguir protestando.
- 2026-11-25 COMPILADO con KOS v2.2.2 real (gcc 13.2, WSL del usuario). Unico error: KOS no define `PVR_PT_ALPHA_REF` -> definido en gpu.c como 0x011c. Sin avisos.
  `make ROMDISK=juego.ws` mete la ROM en un romdisk (/rd/game.ws) para probar con el .elf solo. ARRANCA en Flycast 2.7 con Makaimura (mono,
  horizontal): titulo e intro bien. `test_scene`/`pc-gpu` con Makaimura: 0 px de diferencia. Sin probar: mandos, sonido (no se oye en la captura), velocidad real, consola real, disco (/cd/game.ws).
