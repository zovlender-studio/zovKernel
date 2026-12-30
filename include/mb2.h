#ifndef MB2_H
#define MB2_H
#include <stdint.h>

#define MB2_MAGIC   0x36D76289
#define MB2_TAG_MMAP 6
#define MB2_TAG_FB   8

struct mb2_tag { uint32_t type, size; };
struct mb2_mmap_entry { uint64_t addr, len; uint32_t type, reserved; };
struct mb2_tag_mmap { uint32_t type, size, entry_size, entry_version; };
struct mb2_tag_fb {
    uint32_t type, size;
    uint64_t addr;
    uint32_t pitch, width, height;
    uint8_t bpp, fb_type;
} __attribute__((packed));

static inline const void *mb2_find(uint32_t mbi, uint32_t type) {
    const uint8_t *p = (const uint8_t *)(uintptr_t)mbi + 8;
    for (;;) {
        const struct mb2_tag *t = (const struct mb2_tag *)p;
        if (t->type == 0) return 0;
        if (t->type == type) return t;
        p += (t->size + 7) & ~7u;
    }
}
#endif
