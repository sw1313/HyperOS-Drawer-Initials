#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The drawer resolver checks the list, item and string layouts before activation.
// All references are borrowed on the Dart thread. This leaf never enters the VM.
typedef uintptr_t Ref;
typedef struct { Ref data; size_t count; } List;
typedef struct { Ref object; size_t length; unsigned width; } String;
typedef struct { Ref item; size_t cursor; } Candidate;

extern const uint8_t initials_begin[], initials_end[];

static uint32_t field(Ref object, size_t offset) {
    return *(const uint32_t *)(object - 1 + offset);
}

static unsigned class_id(Ref object) {
    return (object & 1) ? field(object, 0) >> 12 : 0;
}

static Ref reference_at(Ref object, size_t offset, Ref heap) {
    return heap + field(object, offset);
}

static List list_view(Ref object, unsigned growable_id, Ref heap) {
    if (!growable_id || class_id(object) != growable_id) return (List){0};
    Ref data = reference_at(object, 16, heap);
    uint32_t length = field(object, 12);
    if (!(data & 1) || (length & 1) || length > field(data, 12)) return (List){0};
    return (List){data, length >> 1};
}

static Ref element(List list, size_t index, Ref heap) {
    return reference_at(list.data, 16 + index * sizeof(uint32_t), heap);
}

static String string_view(Ref object) {
    unsigned cid = class_id(object);
    if (cid != 0x5e && cid != 0x5f) return (String){0};
    return (String){object, field(object, 8) >> 1, cid == 0x5e ? 1u : 2u};
}

static unsigned unit(String text, size_t index) {
    uintptr_t data = text.object - 1 + 16;
    return text.width == 1 ? ((const uint8_t *)data)[index] : ((const uint16_t *)data)[index];
}

static unsigned letter(unsigned value) {
    if (value >= 'A' && value <= 'Z') return value + ('a' - 'A');
    return value >= 'a' && value <= 'z' ? value : 0;
}

static unsigned next_initial(String title, List syllables, size_t *index, Ref heap) {
    size_t start = *index;
    unsigned code = unit(title, (*index)++);
    if (code >= 0xd800 && code <= 0xdbff && *index < title.length) {
        unsigned low = unit(title, *index);
        if (low >= 0xdc00 && low <= 0xdfff) {
            ++*index;
            code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
        }
    }
    if (code < 0x3400 || code - 0x3400 >= (uintptr_t)initials_end - (uintptr_t)initials_begin) return 0;
    unsigned fallback = initials_begin[code - 0x3400];
    if (!fallback || syllables.count != title.length) return fallback;
    String reading = string_view(element(syllables, start, heap));
    unsigned host_initial = reading.length ? letter(unit(reading, 0)) : 0;
    return host_initial ? host_initial : fallback;
}

static bool matches(Ref app, String query, unsigned growable_id, Ref heap) {
    String title = string_view(reference_at(app, 0x64, heap));
    if (title.width != 2 || title.length < query.length) return false;
    List syllables = list_view(reference_at(app, 0x120, heap), growable_id, heap);
    // Each start is independent, so overlapping readings such as hhm / hm work.
    for (size_t start = 0; start <= title.length - query.length; ++start) {
        size_t cursor = start;
        size_t matched = 0;
        while (matched < query.length && cursor < title.length &&
               next_initial(title, syllables, &cursor, heap) == letter(unit(query, matched))) {
            ++matched;
        }
        if (matched == query.length) return true;
    }
    return false;
}

Candidate next_candidate(Ref drawer, Ref results, Ref query_ref, size_t cursor, Ref heap) {
    String query = string_view(query_ref);
    if (!query.length) return (Candidate){0};
    for (size_t i = 0; i < query.length; ++i)
        if (!letter(unit(query, i))) return (Candidate){0};
    unsigned growable_id = class_id(results);
    List apps = list_view(drawer, growable_id, heap);
    List found = list_view(results, growable_id, heap);
    if (!found.data || cursor < apps.count) return (Candidate){0};
    for (size_t i = cursor - apps.count; i < apps.count; ++i) {
        Ref app = element(apps, i, heap);
        if (!matches(app, query, growable_id, heap)) continue;
        size_t j = 0;
        while (j < found.count && element(found, j, heap) != app) ++j;
        if (j == found.count) return (Candidate){app, apps.count + i + 1};
    }
    return (Candidate){0};
}
