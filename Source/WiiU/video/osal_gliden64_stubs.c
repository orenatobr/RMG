/* Minimal OSAL for GLideN64 on Wii U. The core provides osal_mkdirp. Files and keys are not used by the
 * Wii U port: there is no keyboard, and texture packs and dumps are disabled.
 * ponytail: no file access, path probing always reports "missing". Add real stat() when texture packs
 * (or on-disk caches) are enabled on Wii U. */
#include <stddef.h>
#include <wchar.h>

int osal_path_existsW(const wchar_t *path)
{
    (void)path;
    return 0;
}

int osal_is_absolute_path(const wchar_t *name)
{
    return name != NULL && name[0] == L'/';
}

int osal_is_directory(const wchar_t *name)
{
    (void)name;
    return 0;
}

void osal_keys_init(void) {}
void osal_keys_quit(void) {}
void osal_keys_update_state(void) {}

unsigned int osal_is_key_pressed(unsigned int key, unsigned int mask)
{
    (void)key;
    (void)mask;
    return 0;
}
