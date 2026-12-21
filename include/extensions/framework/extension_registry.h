#pragma once

#include <stddef.h>

#include "service_extension.h"

// Runtime list of carousel entries. Compiled extensions register themselves
// with HOMELAB_REGISTER_EXTENSION; file-based apps are added at boot. The host
// calls finalize() once, after which the list is sorted by order, then name.
namespace extension_registry {

constexpr size_t kCapacity = 24;
constexpr size_t kBackgroundCapacity = 8;
constexpr int kDefaultOrder = 100;

// Safe to call during static initialization. Returns false when full.
bool add(const ServiceExtension& extension, int order);
void finalize();
size_t count();
const ServiceExtension& at(size_t index);

// Background extensions have no carousel entry and no screens: they run on their own task and
// only contribute settings fields. The shell never calls their draw, open, handle_key or tick
// (leave them null); it calls initialize() once at boot, before Wi-Fi is up.
bool add_background(const ServiceExtension& extension);
size_t background_count();
const ServiceExtension& background_at(size_t index);
void start_background();

}  // namespace extension_registry

// Place once at namespace scope in the extension's .cpp file, after the
// descriptor definition. Lower order values appear first in the carousel.
#define HOMELAB_REGISTER_EXTENSION(descriptor, order)                        \
    namespace {                                                              \
    [[maybe_unused]] const bool homelab_extension_registered =               \
        ::extension_registry::add((descriptor), (order));                    \
    }

// Same, for an extension with no carousel entry (see add_background).
#define HOMELAB_REGISTER_BACKGROUND_EXTENSION(descriptor)                    \
    namespace {                                                              \
    [[maybe_unused]] const bool homelab_background_registered =              \
        ::extension_registry::add_background((descriptor));                  \
    }
