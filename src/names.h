#ifndef NAMES_H
#define NAMES_H

#include "libunshield.h"

/** Select how the names in a cabinet are read. The encoding is NULL to select it
    from the languages of the installer. If is_raw, names are not changed at all. */
bool names_open(Unshield* unshield, const char* encoding, bool is_raw);
void names_close(void);

/** A name from the cabinet as UTF-8, to show it. Use free() for the result. */
char* name_to_utf8(const char* name);

/** Add a name from the cabinet to a path, as UTF-8 and without characters that
    cannot be in file names on all systems. The name can be a path, with slashes or
    backslashes. Returns false if the path is too long. */
bool append_name(char* path, size_t size, const char* name, bool make_lowercase);

/** Remember a path. Returns false if it was already remembered. */
bool remember_path(const char* path);

#endif
