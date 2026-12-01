<p align="center"><img src="assets/dreamswan.webp" alt="DreamSwan" width="560"></p>

# DreamSwan — emulador de WonderSwan y WonderSwan Color para Sega Dreamcast

[English](README.md) · **Español**

> Proyecto de aficionados, libre, gratuito y hecho por diversión. **No se puede vender**: si alguien te ha cobrado por él, te
> han engañado. **No incluye ningún juego**: aporta tus propios backups legales si quieres jugar.

**Autor:** Alfonso M. González "Ryo Suzuki" — [SEGASaturno](https://www.segasaturno.com), desarrollado con la ayuda de
Claude (la IA de Anthropic) como asistente de programación.
**Estado:** beta (v0.9). Muy probado en PC y en Flycast; las pruebas en consola real acaban de empezar.

---

## Por qué existe
Solo quería una cosa: jugar al *Makaimura* (la versión de WonderSwan de Ghosts'n Goblins) en mi Dreamcast. La emulación de
WonderSwan en la consola no había avanzado mucho, así que empecé a escribir un emulador pequeño solo para ese juego… y fue
creciendo hasta convertirse en un emulador completo de WonderSwan / WonderSwan Color que corre toda la biblioteca.
DreamSwan es el resultado.

## Qué es (y qué no es)
- **Un emulador original.** El núcleo (`core/ws.c`) está escrito desde cero para este proyecto, con la documentación pública
  del hardware de WonderSwan (sobre todo la [wiki WSdev](https://ws.nesdev.org/)). **No** es un port ni contiene código de
  ningún otro emulador (ni Mednafen, ni ares, ni ninguno).
- En unos pocos detalles *sin documentar* (por ejemplo, el contenido por defecto del perfil del dueño de la consola o lo que
  responde el puerto serie cuando no hay cable) hice que DreamSwan se comporte igual que otros emuladores conocidos, porque
  hay juegos que dependen de ello. Es igualar el comportamiento, no copiar código.
- Escrito en C para la CPU SH-4 de la Dreamcast, con [KallistiOS](https://github.com/KallistiOS/KallistiOS).

## Qué usa
| Parte | Cómo |
|---|---|
| CPU | intérprete propio de la NEC V30MZ (la CPU de la WonderSwan), comprobado contra un modelo de referencia independiente en Python con 23.636 vectores de prueba |
| Gráficos | la **PowerVR** de la Dreamcast dibuja cada fotograma como quads de tiles y sprites, a partir de un atlas con paleta en la memoria de vídeo; el render por software solo sirve de respaldo para los efectos que la PVR no puede hacer (una prueba compara los dos, píxel a píxel) |
| Sonido | el chip **AICA** a 24 kHz, con ajuste dinámico de la velocidad |
| Mandos y partidas | bus Maple: mando y **VMU** (partidas y estados guardados, solo si tú quieres) |
| Juegos grandes | **ROM paginada**: los juegos de hasta 16 MB se leen del disco por partes (bloques de 64 KB) |
| Kit de Windows | PowerShell + el `tar.exe` que trae Windows (para abrir archivos comprimidos) + `img4dc` (para escribir el CDI) |
| Librerías | KallistiOS, zlib, newlib |

## Características
- WonderSwan (mono) y WonderSwan Color, juegos horizontales y verticales (giro automático).
- Partidas en la VMU (**pregunta antes**), 3 estados guardados por juego, reloj del cartucho y EEPROM interna con perfil del dueño.
- Vídeo 240p (320×240) y 480, modo "seguro para TV" para televisores de tubo, interfaz en inglés y español.
- Explorador con nombres de fichero reales y largos, menú de pausa (mantén START, o L+R+START) y créditos.

## Capturas
<p align="center">
<img src="docs/screenshots/splash.png" alt="Pantalla de arranque de DreamSwan" width="31%">
<img src="docs/screenshots/makaimura-gameplay.png" alt="Makaimura en DreamSwan" width="31%">
<img src="docs/screenshots/pause-menu.png" alt="Menú de pausa" width="31%">
</p>
<p align="center"><em>Pantalla de arranque · Makaimura funcionando (captura en Flycast) · menú de pausa</em></p>

## Crear un disco: arrastrar y listo (Windows)
1. Descarga `DreamSwan-v0.9-kit.zip` de la página de [Releases](../../releases) y descomprímelo.
2. **Arrastra tus juegos sobre `CREAR-DISCO.bat`**: ficheros `.ws` / `.wsc`, una carpeta o un archivo comprimido (`.zip`, `.7z`, `.rar`).
3. Junto a lo que has arrastrado aparece una carpeta con un **`.cdi`** (para grabar en un CD-R) y una carpeta **`GDI`** (para GDEMU y Flycast).

Todo lo que arrastres entra en el disco, tal cual, con su nombre real. Si no cabe en un CD-R, crea varios discos él solo.
Instrucciones completas, mandos y opciones: [`kit/LEEME.txt`](kit/LEEME.txt).

## Compatibilidad
Se han probado unos 200 juegos, la totalidad del catálogo de WonderSwan y WonderSwan Color (mono y color), y también varias
traducciones de aficionados. Cada uno se ejecutó en PC con pulsaciones automáticas durante al menos un minuto, comprobando que
arranca, que la imagen cambia, que suena, que no ejecuta ninguna instrucción de CPU sin implementar y que el render de la
Dreamcast coincide con el de software (0 píxeles de diferencia). Muchos se revisaron además a ojo con capturas, y varios se
ejecutaron en Flycast.

**Ojo:** No he jugado todos hasta el final. "Funciona" significa que arranca, muestra sus menús, corre y responde; todavía puede
haber algún fallo en lo más profundo de un juego. Si encuentras alguno, avísame.

**Problemas conocidos y límites**
- **Velocidad:** la CPU se interpreta. La mayoría van a velocidad completa en Flycast, pero algunos juegos pesados pueden ir justos
  en una Dreamcast real (candidatos: Clock Tower, Crazy Climber, Gekitou Crash Gear Turbo, Mingle Magnet y SD Gundam Eiyuuden).
  La solución prevista es un recompilador (V30MZ → SH-4).
- **El juego más grande (16 MB, Beat Mania)** es una ROM paginada: se lee del disco por partes, y en las canciones va entre el
  88 % y el 100 % de la velocidad.
- **Sin emular:** Hyper Voice (un modo de sonido extra del modelo Color), el modo "hold" del DMA, escribir la hora del reloj del
  cartucho, el cable link y el módem (el puerto serie responde "nada conectado": no hay partidas entre consolas ni Mobile Wonder Gate).
- **Consola real:** aún sin verificar; los tiempos y la velocidad de lectura del CD-R pueden ser distintos a los de Flycast.
- Los caracteres fuera de Latin-1 (japonés, chino…) en los nombres salen como `?` en pantalla; el juego se abre igual.

## Compilar desde el código
Hace falta una toolchain de KallistiOS (`source ~/dc/kos/environ.sh`).
```
make                                  # wsdc.elf (los juegos se eligen en el explorador)
make ROMDISK=juego.ws                 # .elf con un juego dentro (/rd)
./make-disc.sh carpeta_juegos salida  # imagen GDI con una carpeta de .ws/.wsc
bash kit/make-kit.sh                  # el kit de Windows: build-kit/wsdc-kit(.zip)
python3 tools/gen-splash.py           # regenera dc/splash_img.c desde assets/dreamswan.webp
```
Pruebas en PC (sin Dreamcast): `make pc-test` (vectores de CPU y pruebas del núcleo), `make pc-gpu ROM=juego.ws` (salida de la PVR
contra el render por software) y `tests/sweep.c` + `tools/sweep.sh` (barrido de compatibilidad con pulsaciones automáticas).
`ESTADO.md` es el diario de desarrollo, con medidas y lo pendiente.

## Hoja de ruta
- Probar en consola real (CD-R y GDEMU) y corregir lo que salga.
- CPU más rápida (decodificación en caché o recompilador V30MZ → SH-4).
- Hyper Voice, DMA hold y cable link entre dos Dreamcast (quizá).
- Más pruebas con los juegos menos comunes y con las traducciones.

## Legal — por favor, léelo
Proyecto de aficionados sin ánimo de lucro, hecho como hobby y por diversión, sin ninguna relación con Bandai, Bandai Namco
ni SEGA. Es gratuito y no se debe vender.
- **DreamSwan es libre, gratuito y no se puede vender.** Puedes usarlo, estudiarlo, modificarlo y compartirlo gratis; **no**
  puedes venderlo ni cobrar por él, meterlo en un producto de pago ni distribuirlo con publicidad. Mira [`LICENSE`](LICENSE)
  (licencia no comercial en lenguaje sencillo, con resumen en español).
- **No incluye juegos ni ofrece ninguno.** DreamSwan no contiene datos de ningún juego, y este proyecto no aloja, enlaza ni
  distribuye ninguno. Aporta tus propios backups legales si quieres jugar y respeta las leyes de tu país.
- **Sin vinculación.** WonderSwan, WonderSwan Color, SwanCrystal, Bandai, Sega, Dreamcast y cualquier otro nombre son marcas de
  sus propietarios y solo se citan para decir con qué funciona el programa.
- **Sin garantía.** Se ofrece "tal cual". El autor no se hace responsable de los daños que pueda sufrir tu consola, tus discos,
  tus tarjetas de memoria o tus datos.
- **Las partes de terceros** conservan sus licencias: KallistiOS, zlib, newlib e `img4dc` (que usa el kit de Windows). Mira
  [`kit/licencias/`](kit/licencias/).
- Este texto es una explicación en lenguaje sencillo, no asesoramiento legal.

## Créditos y agradecimientos
- **Alfonso M. González "Ryo Suzuki"** ([SEGASaturno](https://www.segasaturno.com)): idea, diseño, pruebas y dirección.
- Programado con la ayuda de **Claude** (la IA de Anthropic) como asistente de programación.
- La comunidad de la **wiki WSdev**, por documentar el hardware de WonderSwan.
- Los desarrolladores de **KallistiOS** y la escena homebrew de Dreamcast. **Flycast**, por hacer posibles las pruebas.
- **SiZiOUS / Kazade**, por `img4dc`.

## Colaborar
Los avisos de fallos (con el nombre del juego y lo que pasa) son muy bienvenidos. Los pull requests también, bajo la misma licencia.
