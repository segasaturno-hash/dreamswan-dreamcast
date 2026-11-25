/* realpath() para compilar cdi4dc (img4dc, GPLv3) con mingw: Windows no lo tiene; _fullpath hace lo mismo. */
#include <stdlib.h>
#include <limits.h>
char *realpath(const char *path, char *resolved) {
    return _fullpath(resolved, path, resolved ? _MAX_PATH : 0);
}
