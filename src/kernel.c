#include <stdint.h>
#include <stddef.h>

#define MULTIBOOT2_BOOT_MAGIC 0x36d76289u
#define MULTIBOOT_TAG_END 0u
#define MULTIBOOT_TAG_FRAMEBUFFER 8u

typedef struct {
    uint32_t type;
    uint32_t size;
} __attribute__((packed)) mb_tag_t;

typedef struct {
    mb_tag_t tag;
    uint64_t address;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
    uint8_t framebuffer_type;
    uint16_t reserved;
} __attribute__((packed)) mb_framebuffer_tag_t;

typedef struct {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed)) mb_info_t;

typedef struct {
    volatile uint32_t *pixels;
    uint32_t width, height, pitch;
} framebuffer_t;

static framebuffer_t fb;

static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static void pixel(int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || (uint32_t)x >= fb.width || (uint32_t)y >= fb.height) return;
    fb.pixels[(uint32_t)y * (fb.pitch / 4u) + (uint32_t)x] = color;
}

static void rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            pixel(xx, yy, color);
}

/* Compact 5x7 glyphs for the letters used by the boot dashboard. */
static const uint8_t font[][5] = {
    [0] = {0,0,0,0,0},
    ['A'] = {0x7e,0x11,0x11,0x11,0x7e}, ['B'] = {0x7f,0x49,0x49,0x49,0x36},
    ['C'] = {0x3e,0x41,0x41,0x41,0x22}, ['D'] = {0x7f,0x41,0x41,0x22,0x1c},
    ['E'] = {0x7f,0x49,0x49,0x49,0x41}, ['F'] = {0x7f,0x09,0x09,0x09,0x01},
    ['G'] = {0x3e,0x41,0x49,0x49,0x7a}, ['H'] = {0x7f,0x08,0x08,0x08,0x7f},
    ['I'] = {0x00,0x41,0x7f,0x41,0x00}, ['J'] = {0x20,0x40,0x41,0x3f,0x01},
    ['K'] = {0x7f,0x08,0x14,0x22,0x41}, ['L'] = {0x7f,0x40,0x40,0x40,0x40},
    ['M'] = {0x7f,0x02,0x0c,0x02,0x7f}, ['N'] = {0x7f,0x04,0x08,0x10,0x7f},
    ['O'] = {0x3e,0x41,0x41,0x41,0x3e}, ['P'] = {0x7f,0x09,0x09,0x09,0x06},
    ['Q'] = {0x3e,0x41,0x51,0x21,0x5e}, ['R'] = {0x7f,0x09,0x19,0x29,0x46},
    ['S'] = {0x46,0x49,0x49,0x49,0x31}, ['T'] = {0x01,0x01,0x7f,0x01,0x01},
    ['U'] = {0x3f,0x40,0x40,0x40,0x3f}, ['V'] = {0x1f,0x20,0x40,0x20,0x1f},
    ['W'] = {0x3f,0x40,0x30,0x40,0x3f}, ['X'] = {0x63,0x14,0x08,0x14,0x63},
    ['Y'] = {0x07,0x08,0x70,0x08,0x07}, ['Z'] = {0x61,0x51,0x49,0x45,0x43},
    ['0'] = {0x3e,0x51,0x49,0x45,0x3e}, ['1'] = {0x00,0x42,0x7f,0x40,0x00},
    ['2'] = {0x42,0x61,0x51,0x49,0x46}, ['3'] = {0x21,0x41,0x45,0x4b,0x31},
    ['4'] = {0x18,0x14,0x12,0x7f,0x10}, ['5'] = {0x27,0x45,0x45,0x45,0x39},
    ['6'] = {0x3c,0x4a,0x49,0x49,0x30}, ['7'] = {0x01,0x71,0x09,0x05,0x03},
    ['8'] = {0x36,0x49,0x49,0x49,0x36}, ['9'] = {0x06,0x49,0x49,0x29,0x1e},
    [':'] = {0x00,0x36,0x36,0x00,0x00}, ['-'] = {0x08,0x08,0x08,0x08,0x08}
};

static void text(int x, int y, const char *s, int scale, uint32_t color) {
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
        if (c < 128) {
            for (int col = 0; col < 5; ++col)
                for (int row = 0; row < 7; ++row)
                    if ((font[c][col] >> row) & 1u)
                        rect(x + col * scale, y + row * scale, scale, scale, color);
        }
        x += 6 * scale;
    }
}

static void tile(int x, int y, int w, int h, uint32_t color, const char *label) {
    rect(x, y, w, h, color);
    text(x + 18, y + h - 42, label, 2, rgb(255,255,255));
}

static void dashboard(void) {
    const uint32_t bg = rgb(22, 25, 27);
    const uint32_t green = rgb(16, 124, 16);
    rect(0, 0, (int)fb.width, (int)fb.height, bg);

    text(54, 38, "XBOX 360", 4, rgb(245,245,245));
    text(56, 94, "DASHBOARD", 2, rgb(170,178,180));
    rect(54, 132, (int)fb.width - 108, 2, rgb(76,82,84));

    int margin = 54, gap = 12;
    int tile_w = ((int)fb.width - 2 * margin - 3 * gap) / 4;
    int tile_h = 174;
    int y = 174;
    tile(margin, y, tile_w * 2 + gap, tile_h, green, "HOME");
    tile(margin + tile_w * 2 + 2 * gap, y, tile_w, tile_h, rgb(42,139,174), "SOCIAL");
    tile(margin + tile_w * 3 + 3 * gap, y, tile_w, tile_h, rgb(102,74,145), "GAMES");
    y += tile_h + gap;
    tile(margin, y, tile_w, tile_h, rgb(89,112,52), "VIDEO");
    tile(margin + tile_w + gap, y, tile_w, tile_h, rgb(153,91,45), "MUSIC");
    tile(margin + (tile_w + gap) * 2, y, tile_w, tile_h, rgb(55,112,126), "APPS");
    tile(margin + (tile_w + gap) * 3, y, tile_w, tile_h, rgb(75,91,105), "SETTINGS");

    text(56, (int)fb.height - 52, "XBOX 360 OS FOR PC - EARLY DEVELOPMENT BUILD", 1, rgb(180,188,190));
}

void kernel_main(uint32_t magic, const mb_info_t *info) {
    if (magic != MULTIBOOT2_BOOT_MAGIC || !info) for (;;) __asm__ volatile("hlt");
    const uint8_t *base = (const uint8_t *)info;
    uint32_t total = info->total_size;
    for (uint32_t off = 8; off + sizeof(mb_tag_t) <= total;) {
        const mb_tag_t *tag = (const mb_tag_t *)(base + off);
        if (tag->type == MULTIBOOT_TAG_END) break;
        if (tag->type == MULTIBOOT_TAG_FRAMEBUFFER && tag->size >= sizeof(mb_framebuffer_tag_t)) {
            const mb_framebuffer_tag_t *v = (const mb_framebuffer_tag_t *)tag;
            if (v->framebuffer_type == 1 && v->bpp == 32) {
                fb.pixels = (volatile uint32_t *)(uintptr_t)v->address;
                fb.width = v->width;
                fb.height = v->height;
                fb.pitch = v->pitch;
                dashboard();
                for (;;) __asm__ volatile("hlt");
            }
        }
        off = (off + tag->size + 7u) & ~7u;
    }
    for (;;) __asm__ volatile("hlt");
}
