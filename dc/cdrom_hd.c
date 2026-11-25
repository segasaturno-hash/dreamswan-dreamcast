/* wsdc - lectura de discos GD-ROM (imagenes GDI en GDEMU / Flycast). Tomado del port de BennuGD2 (compat/dc_cdrom.c).
 * El fs_iso9660 de KOS 2.2.2 siempre lee la tabla de pistas de baja densidad y en un GD-ROM solo ve la pista 1
 * (relleno), nunca la 3 (alta densidad, sector 45000) donde van el programa y las ROMs. Se intercepta al enlazar
 * (-Wl,--wrap=cdrom_read_toc): primero se pide la tabla de alta densidad y, si no hay (CD-R), la de baja. */
#include <kos.h>
#include <dc/cdrom.h>

int __real_cdrom_read_toc(CDROM_TOC *toc, bool high_density);

int __wrap_cdrom_read_toc(CDROM_TOC *toc, bool high_density) {
    if (!high_density && __real_cdrom_read_toc(toc, true) == ERR_OK && cdrom_locate_data_track(toc))
        return ERR_OK;
    return __real_cdrom_read_toc(toc, high_density);
}
