#ifndef INSTANCE_SEARCH_H
#define INSTANCE_SEARCH_H

// Find the single live instance of a class by walking the malloc zones of this
// process, like lldb's heap tools do.

#include <objc/runtime.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <stdint.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif

struct instance_search {
    uintptr_t cls;
    uintptr_t mask;
    size_t min_size;
    uintptr_t found;
    int count;
};

static inline uintptr_t instance_search_strip(uintptr_t isa)
{
#if __has_feature(ptrauth_calls)
    return (uintptr_t) ptrauth_strip((void *) isa, ptrauth_key_process_independent_data);
#else
    return isa;
#endif
}

static kern_return_t instance_search_read(task_t task, vm_address_t address, vm_size_t size, void **ptr)
{
    (void) task; (void) size;
    *ptr = (void *) address;
    return KERN_SUCCESS;
}

// Runs with the zone locked: must not allocate, log or send messages.
static void instance_search_record(task_t task, void *context, unsigned type, vm_range_t *ranges, unsigned count)
{
    (void) task; (void) type;
    struct instance_search *search = context;
    for (unsigned i = 0; i < count; ++i) {
        if (ranges[i].size < search->min_size) continue;
        uintptr_t isa = *(uintptr_t *) ranges[i].address;
        if (instance_search_strip(isa & search->mask) != search->cls) continue;
        if (++search->count == 1) search->found = ranges[i].address;
    }
}

// The isa layout differs per architecture: probe the mask on a real NSObject.
static inline uintptr_t instance_search_isa_mask(void)
{
    static const uintptr_t masks[] = { 0x007ffffffffffff8ULL, 0x0000000ffffffff8ULL, 0x00007ffffffffff8ULL };
    Class probe_class = objc_getClass("NSObject");
    id probe = class_createInstance(probe_class, 0);
    if (!probe) return 0;

    uintptr_t isa = *(uintptr_t *) (__bridge void *) probe;
    uintptr_t result = 0;
    for (size_t i = 0; i < sizeof(masks) / sizeof(masks[0]); ++i) {
        if (instance_search_strip(isa & masks[i]) == (uintptr_t) probe_class) { result = masks[i]; break; }
    }
    object_dispose(probe);
    return result;
}

// Returns the only live instance of cls (exact class), or nil if there are none
// or several. *count receives the number found.
static inline id instance_search_single(Class cls, int *count)
{
    *count = 0;
    if (!cls) return nil;

    struct instance_search search = {
        .cls = (uintptr_t) cls,
        .mask = instance_search_isa_mask(),
        .min_size = class_getInstanceSize(cls),
    };
    if (!search.mask) return nil;

    vm_address_t *zones = NULL;
    unsigned zone_count = 0;
    if (malloc_get_all_zones(TASK_NULL, instance_search_read, &zones, &zone_count) != KERN_SUCCESS) return nil;

    for (unsigned i = 0; i < zone_count; ++i) {
        malloc_zone_t *zone = (malloc_zone_t *) zones[i];
        if (!zone || !zone->introspect || !zone->introspect->enumerator) continue;
        if (zone->introspect->force_lock) zone->introspect->force_lock(zone);
        zone->introspect->enumerator(TASK_NULL, &search, MALLOC_PTR_IN_USE_RANGE_TYPE, (vm_address_t) zone, instance_search_read, instance_search_record);
        if (zone->introspect->force_unlock) zone->introspect->force_unlock(zone);
    }

    *count = search.count;
    return search.count == 1 ? (__bridge id) (void *) search.found : nil;
}

#endif
