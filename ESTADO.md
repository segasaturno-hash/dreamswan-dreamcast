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
CALIBRACION (corregida): Flycast cobra ~1 ciclo por instruccion de SH4 (carga+add+dt+bf = 4 ciclos; 4 add+dt+bf = 5);
solo el bucle minimo "dt; bf" le sale a 1 ciclo cuando en la SH4 real son 2-3. Es decir, en Flycast tiempo ~ numero de
instrucciones. En una SH4 real el codigo normal ira parecido o algo mas lento (dual issue a favor; esperas de carga y,
sobre todo, la cache de instrucciones de 8 KB en contra: el interprete inlineado mide decenas de KB).

## 2026-12-01 (16): repo renombrado a DreamSwan
- El repositorio de GitHub se llama ahora segasaturno-hash/dreamswan-dreamcast (antes wonderswan-dreamcast y brevemente dreamswan; GitHub redirige lo antiguo).
  Release v0.9.0 (pre-release) con DreamSwan-v0.9-kit.zip. Remoto local: git@github-wsdc:segasaturno-hash/dreamswan-dreamcast.git.

## 2026-12-01 (15): kit sin filtros, README definitivo, credito completo
- El kit ya NO filtra nada (el usuario no quiere invitar a romsets): todo lo que se arrastra entra en el disco. Quitados el filtro
  de duplicados/volcados/traducciones, la tabla de SHA1 y CREAR-DISCO-TODO.bat. Sigue partiendo en varios discos si no cabe:
  CD-R 670 MB de datos, GDI 950 MB (el GoodWSx entero, 861 MB, no cabe en un CD-R; los ~590 MB del catalogo si).
- Credito: Alfonso M. Gonzalez "Ryo Suzuki" (SEGASaturno), con ayuda de Claude (la IA de Anthropic) como asistente, como en Goody.
- Docs sin hablar de "romsets", volcados malos ni filtros: "aporta tus propios backups legales"; "unos 200 juegos = todo el catalogo".

## 2026-12-01 (14): DreamSwan, nombres reales y kit para publicar
- Nombre DreamSwan: splash de 3 s (assets/dreamswan.webp -> dc/splash_img.c con tools/gen-splash.py), creditos (pausa y Y en el
  explorador), '&' propia (la de la BIOS parecia un centavo).
- Nombres de ROM reales en el disco: Rock Ridge (NM + SP) en el generador de crear-disco.ps1; KOS lo lee (hasta ~180 bytes UTF-8).
  Explorador con UTF-8, scroll de nombres largos y rutas de 400 bytes.
- Kit para publicar (sin 7-Zip ni ROMs): CREAR-DISCO.bat acepta ficheros, carpetas y comprimidos (zip/7z/rar con el tar.exe de
  Windows; 7-Zip/WinRAR solo si ya estan instalados). Carpeta/comprimido = una buena copia de cada juego + mejor traduccion
  (CREAR-DISCO-TODO.bat = todo). Varios discos si no cabe: CD-R 670 MB de datos (la sesion 2 empieza en el sector 11702), GDI 950 MB.
  Probado con el GoodWSx 7z: 375 ROMs -> 213 (= la lista a mano), 1 CDI de 673 MB; modo TODO -> 2 CDI + 1 GDI.
- LICENSE (licencia propia gratuita NO comercial: no se puede vender; no es MIT), kit/licencias (KOS, zlib, img4dc, AVISOS), README.md y kit/README-EN.txt. La imagen de
  arranque no entra en la licencia MIT.
- La imagen del splash es libre (dicho por el usuario). README.md / README.es.md completos. Pendiente: subir a GitHub solo cuando lo pida el usuario.

## 2026-12-01 (13): lotes 14 y 15 (23 juegos, ultimos) y dos arreglos
- Lote 14: Tetsujin 28 Gou .. With You Mitsumete Itai (15). Lote 15: Wizardry .. XI Little (8). Todos bien; PVR = software.
- Voz PCM de Bandai (Tonpusou, Digital Partner, Glocal Hexcite): el controlador arranca la voz escribiendo solo el periodo
  del temporizador de HBlank (A4/A5 = 1) sin tocar A2 (el juego lo dejo a 0). Sin la IRQ 7 la muestra no acababa y el juego
  esperaba su bandera ([0400]) para siempre: los menus de Tonpusou no respondian. Escribir A5 arma el temporizador con
  repeticion (empirico). Con las 185 ROMs de entonces solo cambiaban esos tres juegos, bien los tres.
- DMA de sonido: 4A-4C y 4E-50 se leen en vivo (sd_live); XI Little espera con IN AX,4E hasta 0. ST_VERSION = 3.
- Con esto queda barrida toda la lista de unicos. Beta 4 (CDI, 201 juegos + 12 traducciones) en E:\...\wsdc\beta4-todos-los-juegos;
  la beta 5 lleva estos dos arreglos.
- Pendiente: oir Judgement Silversword y Mahjong Touryuumon; medir en Flycast/consola Clock Tower, Crazy Climber, Crash Gear
  Turbo, Mingle Magnet, SD Gundam Eiyuuden; Beat Mania a 88-100 % (haria falta recompilador).

## 2026-11-27 (12): lote 13 (15 juegos) y cuatro arreglos
- Space Invaders, Star Hearts, Super Robot Taisen Compact (Color, mono, 2 partes 1-3, 3), Taikyoku Igo, Tanjou Debut, Tare
  Pan no Gunpei, Tekken Card Challenge, Terrors 1/2, Tetris: todos bien tras los arreglos; PVR = software.
- Perfil del dueno en la EEPROM interna (0x60-0x7F, como Mednafen): nombre WSDC, 2000-01-01, hombre, grupo A. SRT Compact
  lee la palabra 0x3A (sexo/grupo); con 0xFF el codigo (9F5B: CMP AX,5; JNC sin POP DX) descuadraba la pila -> RETF a
  la RAM. Tekken Card Challenge lo ensena bien. Tambien lo leen Kiss Yori, MSVS, Senkaiden 1/2, Flash, Kurupara.
- EEPROM interna Color: > 0x80 a cero (Mednafen). SRT Compact Color manda 0x1BA (formato de 6 bits) -> palabra 0x1BA.
- io[0xA2] = 0x0C al arrancar (temporizador VBlank activo con repeticion, contador 0): Taikyoku Igo solo toca los bits 0-1.
- IRQ 1 (tecla) al pulsar un boton nuevo. Tetris en vertical confirma con X3 (no era fallo).
- test_eeprom: la proteccion compara con el valor inicial, no con 0xFF. 170 ROMs repasadas (BADOP, congelados, PVR).
- Siguiente: lote 14 desde Tetsujin 28 Gou. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote13.

## 2026-11-27 (11): lote 12 (15 juegos)
- G Gen Gather Beat 2, Mono-Eye Gundams, Gashapon Senki, Senkaiden 1/2, Sennou Millenium, Shaman King, Shanghai Pocket,
  Shin Nihon Pro Wrestling, Shogi Touryuumon, Side Pocket, Slither Link, Soccer Yarou!, Soroban Gu, Sotsugyou: todos
  bien, PVR = software. Sin arreglos. 155 ROMs probadas. Siguiente: lote 13 desde Space Invaders.

## 2026-11-27 (10): lote 11 (15 juegos)
- Sangokushi II, Kerorikan, Ring Infinity, Robot Works, Rockman & Forte, Rockman EXE N1 / WS, Romancing Saga, RUN=DIM,
  Saint Seiya, Sangokushi, SD Gundam Emotional Jam / Operation U.C. / Eiyuuden Kishi / G Gen Gather Beat: todos bien,
  PVR = software. Sin arreglos. 140 ROMs probadas. RUN=DIM usa DMA de sonido (emulado). Ring Infinity PCM con silencios.
- A medir en Flycast (respaldo frecuente): Clock Tower, Crazy Climber, Crash Gear Turbo, Mingle Magnet, SD Gundam Eiyuuden.
- Siguiente: lote 12 desde SD Gundam Eiyuuden Musha Densetsu / G Generation Gather Beat 2.

## 2026-11-27 (9): lote 10 (15 juegos)
- Mr. Driller, Namco Super Wars, Naruto, Nazo Ou Pocket, Evangelion Shito Ikusei, Nice On, Nobunaga no Yabo, Oekaki Logic,
  Pocket Fighter, Doraemon, Pro Mahjong Kiwame, Puyo Puyo Tsu, Puzzle Bobble, Rainbow Islands, Raku Jongg: todos bien,
  PVR = software. Sin arreglos. 125 ROMs probadas. Siguiente: lote 11 desde Rekishi Simulation Sangokushi II.

## 2026-11-27 (8): lote 9 (15 juegos) y cola de precarga
- Magical Drop, Mahjong Touryuumon, Makai Toushi Sa-Ga, Medarot, Conan (3), Memories of Festa, Meta Communication,
  Mikeneko Holmes, Mingle Magnet, Gundam Vol.2 Jaburo, MSVS, Moero Pro Yakyu Rookies, Morita Shougi: PVR = software.
- Arreglo: `out_cpu` (OUT E6/E7/EE/EF): si un OUT a C0-C3 cambia el banco del segmento de CS:IP, ese segmento ve el banco
  viejo una instruccion mas (pf_delay en el bloque chk de cpu_line). Conan - Nishi no Meitantei arranca con OUT C0 y
  JMP 2000:0000 que solo esta en el banco 31 (en la consola, ya precargado). 110 ROMs: solo cambia esa.
- Pendientes: Mahjong Touryuumon no escribe frecuencias (80-87) ni volumenes; lee B3 (serie) y 90. Oir (como
  Silversword). Mingle Magnet: scroll por linea, respaldo en todos los frames (medir en Flycast con Clock Tower etc.).
- Siguiente: lote 10 desde Mr. Driller. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote09.

## 2026-11-27 (7): lote 8 (15 juegos)
- Keiba Yosou, Gundam Giren no Yabou / Seed / Vol.1 / Vol.3, Kinnikuman (2), Kiss Yori, Kosodate Quiz, Kurupara!, Kyoso Uma
  Ikusei, Langrisser Millenium, Last Alive, LastStand, Lode Runner: todos avanzan; PVR = software. Sin arreglos.
- Last Alive: PCM por 0x89 (~160 muestras/frame); tras la intro todas 0x80 = silencio real (comprobado).
- 95 ROMs probadas. Siguiente: lote 9 desde Magical Drop. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote08.

## 2026-11-27 (6): lote 7 (15 juegos)
- Hanafuda Shiyou Yo, Hanjyuku Hero, Harobots, Hataraku Chocobo, HxH Greed Island / Ichi O Tsugu Mono / Michibi Kareshi
  Mono / Sorezore no Ketsui, Inu Yasha (3), Itou Jun Uzumaki, Judgement Silversword, Bistro Recipe, Klonoa: todos
  avanzan; PVR = software. Sin arreglos del nucleo.
- Pendiente: Judgement Silversword (Rebirth, 512 KB, SRAM 256 KB usada como RAM con ~400k cambios de C1, CE=0) solo usa
  el canal de ruido; el temporizador HBlank de su musica funciona (A2=03, cada 16 lineas). No es la SRAM a 00/FF. Oir en
  Flycast/consola si tiene musica.
- Siguiente: lote 8 desde Keiba Yosou Shien Shinkaron. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote07.

## 2026-11-27 (5): lote 6 (15 juegos) y dos arreglos de sonido
- One Piece Treasure Wars 1/2, Front Mission, Ganso Jajamaru Kun, Crash Gear Turbo, Saiyuuki Retribution, Glocal
  Hexcite, Golden Axe, Gomoku Narabe, Gorakuoh TANGO!, Gransta Chronicle, Guilty Gear Petit 1/2, GunPey, GunPey Ex:
  todos avanzan y suenan; PVR = software en las 65 ROMs probadas hasta ahora.
- Sonido: tablas de onda en io[0x8F] << 6 con los 8 bits (antes & 0x3F): GG Petit 1/2 (0x84), Saiyuuki (0x88) mudos;
  Front Mission y Dragonball suenan mas completos.
- Temporizadores HBlank/VBlank sin repeticion: ya no se apaga el bit de activacion al llegar a 0 (Mednafen); escribir
  A4/A5 lo rearma. Glocal Hexcite arma asi su musica. Makaimura/Riviera iguales.
- Pendiente: Crash Gear Turbo cae a software en 940/1800 frames (como Clock Tower y Crazy Climber): medir en Flycast.
- Siguiente: lote 7 desde Hanafuda Shiyou Yo. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote06.

## 2026-11-27 (4): lote 5 de compatibilidad
- Final Fantasy IV, Final Lap 2000, Final Lap Special, Fire Pro Wrestling, Fishing Freaks, Flash Koibito-kun, One Piece
  Chopper / Grand Battle Swan Colloseum / Mezase Kaizoku Ou / Niji no Shima Densetsu: todos avanzan; PVR = software.
- Arreglo: puerto serie 0xB3 sin emular. Final Lap 2000 esperaba el bit 2 (bufer de envio libre) tras el titulo.
  Ahora lee (io & 0xF0) | 0x04 como Mednafen sin cable. Tambien lo leen Anchor Field Z, Armored Unit y Beat Mania
  (cambian sus hashes; comprobados con capturas: bien). Makaimura/Riviera iguales.
- Siguiente: lote 6 desde One Piece - Treasure Wars. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote05.

## 2026-11-27 (3): ROM paginada (Beat Mania, 16 MB) y rendimiento
- Nucleo: `ws_load_rom_paged(w, size, huecos, lector, ctx)`: cache de bancos de 64 KB, lector externo; pg_get al mapear
  (remap / remap_seg), LRU por sello, nunca se expulsa un banco mapeado en una ventana. Sin coste para ROMs enteras.
  `remap_seg`: C2/C3 solo recalculan su ventana (Beat Mania los cambia ~430 veces por frame; C0 se escribe 1 vez).
- `tests/test_paged.c`: paginada == entera frame a frame (Beat Mania 15000 frames con 16 y 120 huecos, Makaimura,
  Riviera, Crazy Climber), y estados cruzados. Con 112 huecos Beat Mania lee 55 bancos en 200 s.
- DC (dc/main.c): ROM > 8 MB => paginada, fichero abierto, 112 huecos (7 MB, baja de 8 en 8 si no hay memoria);
  id de la VMU = CRC del ultimo MB. Flycast: 30-44 ms por banco, ~40 lecturas por partida, menus a velocidad completa.
- Cancion de Beat Mania: un tile se copia partido entre lineas en cada frame => respaldo a software en el 59 % de los
  frames. `ws_set_scene_tile_merge` (solo para paginadas; el resto sigue exacto, 42 ROMs 0 px) junta reescrituras a 1-2
  lineas: 2658 -> 388 frames de respaldo. Aun asi la cancion va al 88-100 %: CPU emulada ~10,8 ms/frame en Flycast
  (15100 instr/frame sin esperas, 1350 OUT/frame; Makaimura 4100). Para ir sobrado hace falta un nucleo mas rapido.
- WSDC_SCRIPT_BM (dc/bench.c, con WSDC_REPLAY): secuencia hasta una cancion. Kit: ya no descarta ROMs > 8 MB, avisa.

## 2026-11-27 (2): ingles por defecto, permiso para la VMU, 240p centrado, modo seguro para tele de tubo
- Idioma: `TR("en", "es")` (dc/ui.h) en todos los textos; g_set.lang 0 = ingles por defecto. Opciones > Language.
- Menu de pausa nuevo: Continuar, Guardar/Cargar estado, Copiar partida a la VMU, Opciones (submenu: video, pantalla,
  FPS, A/B, giro, partidas en la VMU, idioma, guardar ajustes), Reiniciar, Otra ROM, Salir.
- Partidas: g_set.vmu_save = Preguntar (defecto) / Siempre / Nunca. Con Preguntar, un juego sin fichero en la VMU no lo
  crea solo: save_needs_answer() -> main pregunta con ui_ask ("Copy it to the VMU? (N blocks)", save_blocks()).
  Si ya tiene fichero, se actualiza sola. "Copiar partida a la VMU" = save_force(). Probado en Flycast con Bokan.
- Ajustes en la VMU: fichero WSDC_CFG (1 bloque) solo con "Guardar ajustes en la VMU"; se leen al arrancar.
- 240p NTSC: el modo de KOS pone la imagen en la linea 24 de 262 y las ultimas lineas caian en el borrado (en Flycast
  15 lineas de borde arriba y 0 abajo con un vertical). gpu_set_video sube bitmapy/bordery 7 lineas (vid_set_mode_ex);
  ahora ~8 y 8. VGA y PAL sin tocar.
- VIEW_SAFE ("Segura TV (CRT)"): lo mas grande dentro del 90 % central. Vertical en 240p: 216 lineas (encoge).
- WSDC_TESTSET=n (pruebas): espanol y pantalla n al arrancar. Autotest: abre el menu nuevo y Opciones.

## 2026-11-27: prueba en Flycast de verticales; Beat Mania no cabe
- Beat Mania (16 MB, 256 bancos de 64 KB todos distintos: datos reales, PCM) no cabe en los 16 MB de la Dreamcast:
  "No hay memoria para la ROM". Es la unica ROM > 8 MB del set. El kit la avisa y la descarta (commit 5592574).
  Medido (2026-11-27): NO esta inflada (zlib de la ROM entera = 70 %, solo 0,5 MB de bloques de 4 KB repetidos: datos
  ya comprimidos). NO usa Hyper Voice ni DMA de sonido (0 escrituras a 0x52 y 0x64-0x6B): su sonido ya se emula.
  Jugando 200 s (menus + una cancion): 50 bancos de 64 KB distintos (3,2 MB), ~6 por frame en la cancion, fallos de
  cache LRU solo en el primer uso de cada banco (peor segundo: 3-4). => paginar bancos desde el disco es viable.
- Disco de prueba con 4 verticales (Crazy Climber, Digimon WSC, Anaza Hebun, D's Garage) en
  E:\Claude CODE carpeta\wsdc\prueba-vertical\Verticales.

## 2026-11-26 (6): lote 4, giro vertical y prioridad de sprites
- Giro: con la proyeccion de proj.h, GPU_ROT_CW deja los verticales CABEZA ABAJO (comprobado aplicando la formula a
  capturas de Beat Mania y Digimon WSC). Por defecto ahora rot_ccw = 1. Los mapeos de cruceta estaban cruzados:
  CCW -> sh 1 (arriba = Y2, abajo = Y4), CW -> sh 3; comprobado en el menu de Beat Mania (Y4 baja el cursor, X3
  confirma, X4 vuelve). Antes el defecto (CW + sh 1) tenia la cruceta bien y la imagen al reves.
- Prioridad de sprites como el hardware (Mednafen): entre sprites gana el indice menor y despues se compara con el FG.
  draw_sprites usa `taken[]`. Escena: `spr_conflict()` busca (al empezar el frame y en la linea 142, con la tabla
  latcheada) pixeles opacos de un sprite "detras" con indice menor sobre uno "delante"; desde esa linea, respaldo
  (spr_conf). Final Fantasy (menu de oficios) tenia 805 frames con pixeles mal en dc/gpu.c; ahora 0.
- Lote 4: Digimon Medley, Digital Partner, Dokodemo Hamster 1 y 3, Dragonball, D's Garage 21, Engacho!, Fever Sankyo,
  Final Fantasy, Final Fantasy II. 42 ROMs (lotes 1-4 + Makaimura + Riviera) con test_gpu: 0 px. Makaimura/Riviera iguales.
- sweep_sheet.py gira los verticales (antihorario) y sweep.sh hace una hoja extra vNN con SWEEP_ALLKEYS.
- Siguiente: lote 5 desde Final Fantasy IV. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote04.

## 2026-11-26 (5): lote 3 de compatibilidad y cuatro arreglos
- Densha de Go! 2, Dicing Knight Period, Digimon Adventure Anode Tamer, D1 Tamers, Tag Tamers, D Project, Digimon
  Digital Monsters (mono y WSC), Digimon Tamers Battle Spirit y Brave Tamer: todos avanzan; PVR = software (0 px).
- `.wsc` => consola Color siempre (`ws_set_force_color`, antes de cargar; lo usan dc/main.c y los tests). Dicing Knight
  y Tamers Battle Spirit tienen el bit de color de la cabecera a 0.
- `cmode()`: paletas de color solo con puerto 0x60 bit 7; una Color en modo mono usa los puertos de tonos y la
  transparencia de mono. (Riviera: solo cambia el frame 0 del software.)
- SP inicial 0x2000 (lo que deja la BIOS). Tamers Battle Spirit no fija la pila: con SP=0 bajaba desde 0xFFFE sobre la
  RAM de paletas y un REP MOVSW de paleta 13 rompia la direccion de retorno.
- RTC del cartucho (0xCA/0xCB) como Mednafen: siempre listo, comando 0x15 = fecha/hora BCD; hora = rtc_base +
  frames/75,47 (PC: 1/1/2000; DC: `rtc_unix_secs()`). Dicing Knight esperaba en IN 0xCA. Savestate v2 (rtc_frames,
  rtc_idx): los estados v1 ya no cargan.
- Contador de opcodes sin implementar en el nucleo (`ws_bad_opcodes`); antes el barrido solo los veia con WS_TRACE.
  30 juegos de los lotes 1-3: 0.
- test_gpu usa 64 bandas como la DC (GPU_BANDS); con 64, Clock Tower y Crazy Climber siguen en respaldo ~70 %.
- Corregido un fallo mio en regress.c (linea de HASHALL entre if/else). Makaimura identico; Riviera solo frame 0.
- Siguiente: lote 4 desde Digimon Tamers - Digimon Medley. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote03.

## 2026-11-26 (4): lote 2 de compatibilidad
- Card Captor Sakura, Chaos Gear, Cho Denki Card Battle, Chocobo no Fushigi na Dungeon, Chou Aniki, Macross True Love
  Song, Clock Tower, Crazy Climber, Dark Eyes, Densha de Go!: todos arrancan y avanzan; PVR = software (0 px).
- Arreglo: INS/OUTS (0x6C-0x6F) eran un no-op; ahora en do_string (con REP, prefijo de segmento en OUTS, chk tras
  OUTS). Cho Denki carga las paletas mono con REP OUTSB (salia todo negro). Hashes de Makaimura/Riviera iguales.
- Rendimiento a vigilar: Clock Tower y Crazy Climber superan las 32 bandas (scroll por linea) y pasan a software
  desde la linea 20-72 en ~70 % de los frames. Medir en Flycast; opcion: subir band_limit o bandas de solo scroll.
- inspect: FORCEPAL=1 pone paletas mono visibles en el ultimo frame (ver contenido con la pantalla negra).
- Siguiente: lote 3 desde Densha de Go! 2. Resultados en E:\Claude CODE carpeta\wsdc\compatibilidad\lote02.

## 2026-11-26 (3): barrido de compatibilidad, lote 1 (commit 0129fe9)
- `tools/sweep.sh` (D=carpeta con ROMs cortas + lista.txt, OUT=salida): `tests/sweep.c` 1 min por ROM con botones
  automaticos (cabecera, imagenes distintas por tramo = congelado, % de audio, opcodes no implementados, 8 capturas ->
  `tools/sweep_sheet.py`) y `test_gpu` (dc/gpu.c contra software). SWEEP_ALLKEYS=1 pulsa cada boton por turno.
- OJO: `test_scene` usa un rasterizador de referencia sin paleta B: da diferencias falsas. Fiarse de `test_gpu`.
- Lote 1 = 10 primeras comerciales del GoodWSx (sin PD ni [f]/[o]/[T]): Alchemist Marie & Elie, Anaza Hebun, Anchor
  Field Z, Arc The Lad, Armored Unit, Bakusou Dekatora Densetsu, Digimon Frontier, Beat Mania, Blue Wing Blitz, Bokan
  Densetsu. Todos arrancan y avanzan; 0 opcodes no implementados; PVR = software (0 px) en los 10.
- Arreglos: HLT despierta con IRQ habilitada aunque IF=0 (Dekatora hacia CLI+HLT: negro y mudo); `render_line` no
  limpiaba `opq` con solo sprites (lectura sin inicializar; logo de Bokan). Hashes de Makaimura/Riviera iguales.
- Resultados y capturas en E:\Claude CODE carpeta\wsdc\compatibilidad\lote01. Siguiente: lote 2 desde "Card Captor Sakura".
- Nota: el `uint64_t` sobre dpage+0x20 en tiles_midframe esta desalineado a 8 (UBSan); en SH4 son 2 lecturas de 32 bits
  alineadas a 4, funciona, pero ojo si cambia el struct.

## 2026-11-26 (2): estados guardados / savestates (commit c32cdc0)
- Nucleo: `ws_state_save(w, buf, cap)` (buf NULL = tamano) y `ws_state_load` -> "WSSV" v1, serializado campo a campo en
  little endian (no se copia el struct: punteros y caches se rehacen al cargar). Cabecera con color, bancos de ROM y
  tamanos de SRAM/EEPROM: un estado de otro juego da -3, otra version -2, longitud mala -4, y NO toca la maquina.
  Incluye CPU, IRAM 64 KB, puertos, SRAM/EEPROM, DMA, timers, sonido (contadores, LFSR, filtros), sprites latcheados.
  Tras cargar: remap, caches de tiles/paletas sucias, ring de audio vaciado. Sin comprimir ~132 KB.
- `tests/test_state.c` (Makaimura y Riviera, escena y software, 6 puntos hasta el frame 2700): guardar, seguir 600 frames
  y comparar con un nucleo nuevo que carga el estado -> hashes IGUALES. Tambien rechazos -2/-3/-4.
- DC: `dc/vmufile.c` (capa comun con vmufs: leer, paquete VMS, escritura en hilo que antes comprueba si cabe) usada por
  `save.c` y `state.c`. 3 ranuras por juego: en memoria y en la VMU como "WS<CRC8>S<n>"; envoltorio "WSSZ" v1 + longitud
  + CRC32 + hora RTC + zlib nivel 1. Makaimura ~8,5 KB (18 bloques), Riviera ~16 KB (~33).
- Menu: "Guardar estado"/"Cargar estado", ranura con izquierda/derecha, A dos veces si la ranura esta ocupada; linea de
  estado con fecha y bloques. Medido en Flycast: guardar 38 ms (antes 316: la comprobacion de espacio leia el directorio
  de la VMU en el hilo principal, ahora va en el hilo de escritura), cargar de memoria 13 ms, de la VMU 0,58 s; copia a
  la VMU 2,2 s en segundo plano. Hash tras cargar (memoria y VMU tras reiniciar) = hash al guardar.
- Prueba: EXTRA="-DWSDC_STATETEST=1" (fase 1 guarda/carga/compara) y =2 (otro arranque, carga de la VMU).
- Ojo (documentado en el LEEME): el estado incluye la SRAM; cargar uno viejo rebobina tambien la partida del cartucho.

## 2026-11-26: partidas en la VMU (commit 5a6f3ea)
- `dc/save.c`: fichero /vmu/<puerto><ranura>/WS<CRC32 de la ROM> con cabecera VMS (icono "WS", titulo); se abre con
  O_META (si no, fs_vmu de KOS 2.2 quita/pone su propia cabecera). Contenido: "WSDC", version, longitudes, CRC y
  zlib(SRAM o EEPROM del cartucho + EEPROM interna). Makaimura: 32.896 -> ~410 bytes (3 bloques).
- Carga al arrancar el juego (antes de emular). Guardado automatico: contador del nucleo `ws_save_counter` (escrituras
  en SRAM y EEPROM); tras 2 s sin escrituras (o 60 s seguidos) y como mucho uno cada 20 s; si el CRC no cambia no se
  escribe. Siempre al abrir el menu, al cambiar de ROM y al salir. Escribir en la VMU tarda ~1,1 s (Flycast): va en un
  hilo (thd_create) con su copia del paquete; el juego no se para (medido: 76 FPS, 0 huecos de audio durante la escritura).
- Nucleo: el banco de SRAM (puerto 0xC1) se limita al tamano del chip (antes, con 0xC1=0xFF un juego de 32 KB escribia en
  el banco 7 del bufer y esa partida no se habria guardado). Hashes de regresion identicos.
- Prueba: EXTRA="-DWSDC_SAVETEST=1 -DWSDC_SEED=n" escribe un patron y guarda; =2 (otro arranque) carga y compara. OK.
- Tipos de guardado en GoodWSx: 179 juegos SRAM 32 KB, 43 SRAM 8 KB, 54 EEPROM, 11 SRAM 128-512 KB, 86 sin guardado.
- Pendiente: ver el icono en el gestor de la BIOS real; ajustes del emulador en la VMU.

## 2026-11-25 (3): primer juego de WonderSwan COLOR - Riviera (8 MB, color, SRAM 0x02) - a velocidad completa
ROM en ~/wsdc_roms/riviera.wsc (no va al repo). GDI de prueba con los dos juegos: disc2.sh (scratchpad) / make-disc.sh.
- CPU: Riviera gastaba el 58 % en `inc word [02E4] ; test byte [0315],1 ; jnz` (contador aleatorio esperando al vblank,
  en 2031:2). `counter_loop` (core/ws.c) salta ese patron de forma exacta: 11.761 -> 5.765 instr/frame, hashes iguales.
- Escena: cambios de paleta a mitad de frame -> segunda paleta en los bancos 32-63 de la PVR (palB, banda.palset).
  Un cambio por frame va entero por la PVR; dos o mas siguen cayendo a software (pasa en un tramo con fundidos).
- Escena: en color, refresh_pal solo compara los 512 bytes de paleta si se escribio en 0xFE00-0xFFFF (bit2 de dpage).
- FALLO DE EMULACION CORREGIDO (el usuario confirmo con una captura real que las franjas son negras): el color 0 de la
  capa BG tambien es transparente (color: todas las paletas; mono: 4-7 y 12-15) y deja ver el color de fondo (0x01).
  Riviera usa magenta como color 0 y en un barrido de transicion salian franjas magenta. BG ahora va en la lista PT.
  Makaimura no cambia (su hash de software sigue igual).
- Flycast, Riviera con WSDC_REPLAY: 75 FPS, 58-60 img, CPU 47-63 %, escena ~0,5 ms, 0 huecos de audio. Carga 8 MB en 4,3 s.
- Hashes nuevos (tests/regress.c, 3000 frames): Makaimura software 5688f41a (igual), escena 441c58c8; Riviera software
  3ff9a460 audio 12e49acf regs c9576ee4, escena 0f92def0. PVR vs software (test_gpu, GPU_SCRIPT=1, 3000 frames): 0 px en
  los dos.
- Herramientas: tests/inspect.c (estado de video + PPM en el frame N), WS_IPHIST (direcciones mas ejecutadas),
  test_gpu GPU_SCRIPT=1 / GPU_MAGENTA=1, WSDC_PICK2 (la prueba automatica abre la 2a ROM de la carpeta).
PENDIENTE (anotado a peticion del usuario): decodificacion cacheada por bloques o recompilador V30->SH4 para el
siguiente salto de CPU; varios cambios de paleta por frame (fundidos linea a linea) en hardware; guardar SRAM/EEPROM
en la VMU (Riviera guarda en SRAM); probar en consola real.

## 2026-11-25 (2): nucleo mas rapido (commit 998c94a), todo con hashes identicos y 23.636 vectores OK
Herramientas: `dc/bench.c` (EXTRA="-DWSDC_BENCH [-DWS_DCPROF] [-DWS_PROFILE]"): en la Dreamcast ejecuta /rd/game.ws 3000
frames con los botones de tests/regress.c, saca tiempos por tramos y LOS MISMOS HASHES que el PC (1868f007 / 6d4170bc: la
SH4 da lo mismo que el PC). Con WS_PROFILE ademas un microbanco por instruccion (ns/instr; /5 = instrucciones SH4).
`-DWSDC_REPLAY`: la aplicacion real con esos botones por frame emulado (medidas repetibles del juego con parallax).
Cambios (scripts reproducibles en tools/nucleo-rapido/: cpu_local.py, no_r8p.py, reapply.py, en ese orden sobre 6a26b13):
- Estado de CPU en `cpu_t` copiado a una variable local por linea (`cpu_line`); r8p -> get8/set8 e idle_check sin
  memcmp, para que nada tome la direccion del estado local. (Por si solo no gano: es la base de lo demas.)
- IRQ/HLT/ciclos de GDMA solo se miran tras OUT, STI, POPF, IRET y HLT (`c->chk`): -14 %.
- ALU con operacion y ancho constantes (ALU_CASES, ALU_DYN), Jcc por condicion (JCC), desplazamientos con operacion
  constante, lecturas/escrituras de 16 bits con un solo calculo de direccion, idle_check en dos fases.
- Probado y DESCARTADO: puntero directo a los bytes de la instruccion (fetch_setup): empeoraba todo (coste fijo por
  instruccion + peor reparto de registros en la funcion gigante).
Resultado banco (tramo con parallax, limite 32 bandas): CPU emulada 9,9 -> 7,2 ms/frame (1,37x). Total 27,8 -> 24,4 s.
Aplicacion real (REPLAY, zona pesada): antes CPU 9-10 ms, 25-47 img, algun hueco de audio; ahora CPU 6,3-7,4 ms,
44-60 img, 0 huecos; en el pico sigue al 98-99 % en Flycast.
Microbanco (ns/instr en Flycast, incluye ~100 ns de coste por linea repartido): nop 398, mov r,r 637, mov r,[m] 983,
add r,imm 924, cmp [m],imm 1086, jz 610, push/pop 537, lodsw 1035, shl 1014.
Lo que queda para ir mucho mas rapido (2-3x) ya no es retocar el interprete: decodificacion cacheada por bloques
(no volver a leer/decodificar opcode y modrm) o un recompilador V30->SH4. La escena (~4 ms por imagen con ~47 bandas
de parallax) es ahora el segundo coste: cada banda fina repite filas de tiles.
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
