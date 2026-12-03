#include "drawer_layout.h"
#include <stdbool.h>

// These offsets select pool/static-table immediates in the named methods.
// Keep register operands, local branches, frame slots, data fields and the
// managed list append/write barrier in the fingerprint.
static const uint16_t controller_pool[] = {
    0x24, 0x28, 0x40, 0x50, 0x58, 0xd0, 0xe0, 0xe4, 0x104, 0x108, 0x148, 0x164, 0x168
};
static const uint16_t drawer_items_pool[] = {0x20, 0x24, 0x3c, 0x40};
static const uint16_t pinyin_pool[] = {0x58, 0x5c, 0x13c, 0x158, 0x15c};

typedef struct {
    size_t bytes;
    uint64_t digest;
    const uint16_t *pool;
    size_t pool_count;
} Method;

static const Method controller = {644, UINT64_C(0x4bf13ad842be2752), controller_pool, sizeof(controller_pool)/sizeof(uint16_t)};
static const Method drawer_items = {112, UINT64_C(0x24068afd21f28afe), drawer_items_pool, sizeof(drawer_items_pool)/sizeof(uint16_t)};
static const Method chinese_pinyin = {460, UINT64_C(0xd2bf89385e32e5bb), pinyin_pool, sizeof(pinyin_pool)/sizeof(uint16_t)};
static const Method substring_matches = {576, UINT64_C(0x97e2abb2828d1121), NULL, 0};

static bool same_layout(const uint32_t *code, size_t count, size_t start, const Method *method) {
    if (start >= count || method->bytes / 4 > count - start) return false;
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t pool = 0;
    for (size_t i = 0; i < method->bytes / 4; ++i) {
        uint32_t word = code[start + i];
        if ((word >> 26) == 0x25) word &= 0xfc000000; // BL target moves between builds.
        if (pool < method->pool_count && i * 4 == method->pool[pool]) {
            word &= ~(UINT32_C(0xfff) << 10);
            ++pool;
        }
        hash = (hash ^ word) * UINT64_C(1099511628211);
    }
    return hash == method->digest;
}

// Follow a direct call within this libapp.so code segment, or return count.
static size_t callee(const uint32_t *code, size_t count, size_t start, size_t offset) {
    if (start >= count || offset / 4 >= count - start) return count;
    size_t pc = start + offset / 4;
    uint32_t word = code[pc];
    if ((word >> 26) != 0x25) return count;
    int64_t delta = (int64_t)(word & 0x3ffffff) - ((word & 0x2000000) ? 0x4000000 : 0);
    int64_t target = (int64_t)pc + delta;
    return target >= 0 && (uint64_t)target < count ? (size_t)target : count;
}

void locate_drawer(const uint32_t *code, size_t bytes, DrawerLayout *layout) {
    const size_t count = bytes / 4;
    if (count < controller.bytes / 4) return;
    for (size_t i = 0; i <= count - controller.bytes / 4; ++i) {
        if (code[i + 2] != 0xd10161ef || code[i + 3] != 0xf85ff040) continue;
        if (!same_layout(code, count, i, &controller)) continue;
        // The laptop controller otherwise has the same code, but calls getAppList().
        size_t items = callee(code, count, i, 0x6c);
        if (!same_layout(code, count, items, &drawer_items)) continue;
        size_t pinyin = callee(code, count, i, 0x1a4);
        if (!same_layout(code, count, pinyin, &chinese_pinyin)) continue;
        size_t starts_with = callee(code, count, pinyin, 0xf8);
        size_t strings = callee(code, count, starts_with, 0x84);
        // Its Latin-1 and UTF-16 fast paths establish the string CIDs and layout.
        if (!same_layout(code, count, strings, &substring_matches)) continue;
        if (++layout->matches != 1) {
            layout->append = layout->finish = 0;
            return;
        }
        layout->append = (uintptr_t)(code + i + 0x1ac / 4);
        layout->finish = (uintptr_t)(code + i + 0x250 / 4);
    }
}
