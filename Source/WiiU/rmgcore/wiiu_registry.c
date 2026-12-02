/* Static library registry for the Wii U port, see wiiu_registry.h. */
#include <string.h>

#include "wiiu_registry.h"

typedef struct wiiu_registry_entry {
    const char *name;
    const wiiu_symbol *table;
} wiiu_registry_entry;

static wiiu_registry_entry l_entries[WIIU_REGISTRY_MAX_LIBRARIES];
static size_t l_count;

/* Returns the index of name in the registry, or l_count when it is not registered. */
static size_t find_index(const char *name)
{
    size_t i;
    for (i = 0; i < l_count; ++i) {
        if (strcmp(l_entries[i].name, name) == 0)
            return i;
    }
    return l_count;
}

bool wiiu_register_library(const char *name, const wiiu_symbol *table)
{
    size_t len;
    size_t index;

    if (name == NULL || table == NULL)
        return false;

    len = strnlen(name, WIIU_REGISTRY_NAME_MAX + 1);
    if (len == 0 || len > WIIU_REGISTRY_NAME_MAX)
        return false;
    /* only base names: a name like "../x.so" or "/vol/x.so" must never match a registered library */
    if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL)
        return false;

    index = find_index(name);
    if (index < l_count) {
        l_entries[index].table = table;
        return true;
    }
    if (l_count >= WIIU_REGISTRY_MAX_LIBRARIES)
        return false;

    l_entries[l_count].name = name;
    l_entries[l_count].table = table;
    ++l_count;
    return true;
}

const wiiu_symbol *wiiu_find_library(const char *name)
{
    size_t index;

    if (name == NULL)
        return NULL;

    index = find_index(name);
    return index < l_count ? l_entries[index].table : NULL;
}

wiiu_function wiiu_library_symbol(const wiiu_symbol *table, const char *symbol)
{
    const wiiu_symbol *entry;

    if (table == NULL || symbol == NULL)
        return NULL;

    for (entry = table; entry->name != NULL; ++entry) {
        if (strcmp(entry->name, symbol) == 0)
            return entry->addr;
    }
    return NULL;
}

size_t wiiu_library_names(const char **names, size_t max)
{
    size_t i;
    size_t n = l_count < max ? l_count : max;

    for (i = 0; i < n; ++i)
        names[i] = l_entries[i].name;
    return n;
}
