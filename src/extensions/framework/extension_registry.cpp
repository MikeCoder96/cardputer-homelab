#include "extensions/framework/extension_registry.h"

#include <string.h>

namespace extension_registry {
namespace {

// Plain zero-initialized storage: valid before any static constructor runs,
// so registration order across translation units does not matter.
const ServiceExtension* entries[kCapacity];
int orders[kCapacity];
size_t entry_count;

const ServiceExtension* background_entries[kBackgroundCapacity];
size_t background_entry_count;

bool comes_before(size_t left, size_t right) {
    if (orders[left] != orders[right]) {
        return orders[left] < orders[right];
    }
    return strcmp(entries[left]->name, entries[right]->name) < 0;
}

}  // namespace

bool add(const ServiceExtension& extension, int order) {
    if (entry_count >= kCapacity) {
        return false;
    }
    entries[entry_count] = &extension;
    orders[entry_count] = order;
    ++entry_count;
    return true;
}

void finalize() {
    for (size_t index = 1; index < entry_count; ++index) {
        for (size_t cursor = index; cursor > 0 && comes_before(cursor, cursor - 1); --cursor) {
            const ServiceExtension* extension = entries[cursor];
            entries[cursor] = entries[cursor - 1];
            entries[cursor - 1] = extension;
            const int order = orders[cursor];
            orders[cursor] = orders[cursor - 1];
            orders[cursor - 1] = order;
        }
    }
}

bool add_background(const ServiceExtension& extension) {
    if (background_entry_count >= kBackgroundCapacity) {
        return false;
    }
    background_entries[background_entry_count++] = &extension;
    return true;
}

size_t count() {
    return entry_count;
}

size_t background_count() {
    return background_entry_count;
}

const ServiceExtension& background_at(size_t index) {
    return *background_entries[index];
}

void start_background() {
    for (size_t index = 0; index < background_entry_count; ++index) {
        if (background_entries[index]->initialize != nullptr) {
            background_entries[index]->initialize();
        }
    }
}

const ServiceExtension& at(size_t index) {
    return *entries[index];
}

}  // namespace extension_registry
