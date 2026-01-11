/**
 * @file font_render.c
 * @brief UTF-8 font renderer implementation
 */

#include "font_render.h"
#include "chinese_font.h"
#include "ssd1306_fonts.h"
#include <string.h>

// Screen dimensions
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64

/**
 * @brief Decode one UTF-8 character
 *
 * @param str Input string pointer
 * @param codepoint Output Unicode code point
 * @return Number of bytes consumed (1-4), or 0 on error
 */
static int utf8_decode_char(const char *str, uint32_t *codepoint)
{
    const uint8_t *s = (const uint8_t *)str;

    if (s[0] == 0) {
        return 0;
    }

    // 1-byte ASCII (0xxxxxxx)
    if ((s[0] & 0x80) == 0) {
        *codepoint = s[0];
        return 1;
    }

    // 2-byte sequence (110xxxxx 10xxxxxx)
    if ((s[0] & 0xE0) == 0xC0) {
        if ((s[1] & 0xC0) != 0x80) return 0;
        *codepoint = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    }

    // 3-byte sequence (1110xxxx 10xxxxxx 10xxxxxx) - Chinese is here
    if ((s[0] & 0xF0) == 0xE0) {
        if ((s[1] & 0xC0) != 0x80) return 0;
        if ((s[2] & 0xC0) != 0x80) return 0;
        *codepoint = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        return 3;
    }

    // 4-byte sequence (11110xxx 10xxxxxx 10xxxxxx 10xxxxxx)
    if ((s[0] & 0xF8) == 0xF0) {
        if ((s[1] & 0xC0) != 0x80) return 0;
        if ((s[2] & 0xC0) != 0x80) return 0;
        if ((s[3] & 0xC0) != 0x80) return 0;
        *codepoint = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
                     ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        return 4;
    }

    // Invalid UTF-8
    return 0;
}

bool font_is_chinese(uint32_t codepoint)
{
    // CJK Unified Ideographs: U+4E00 - U+9FFF
    // CJK Extension A: U+3400 - U+4DBF
    // Common punctuation: U+3000 - U+303F
    // Fullwidth Forms: U+FF00 - U+FFEF (！，。？etc)
    return (codepoint >= 0x4E00 && codepoint <= 0x9FFF) ||
           (codepoint >= 0x3400 && codepoint <= 0x4DBF) ||
           (codepoint >= 0x3000 && codepoint <= 0x303F) ||
           (codepoint >= 0xFF00 && codepoint <= 0xFFEF);
}

// Convert fullwidth punctuation to ASCII equivalent
static uint8_t fullwidth_to_ascii(uint32_t codepoint)
{
    // Fullwidth ASCII variants: U+FF01-U+FF5E map to ASCII 0x21-0x7E
    if (codepoint >= 0xFF01 && codepoint <= 0xFF5E) {
        return (uint8_t)(codepoint - 0xFF01 + 0x21);
    }
    // Fullwidth space
    if (codepoint == 0x3000) {
        return ' ';
    }
    return 0;
}

// Check if codepoint is fullwidth punctuation (not CJK character)
static bool is_fullwidth_punct(uint32_t codepoint)
{
    return (codepoint >= 0xFF00 && codepoint <= 0xFFEF) ||
           (codepoint >= 0x3000 && codepoint <= 0x303F);
}

uint8_t font_get_char_width(uint32_t codepoint, uint8_t font_size)
{
    // Fullwidth punctuation: use ASCII width (they'll be converted to ASCII for display)
    if (is_fullwidth_punct(codepoint)) {
        return (font_size == FONT_SIZE_12) ? 6 : 8;
    }
    // CJK characters: full width
    if (font_is_chinese(codepoint)) {
        return (font_size == FONT_SIZE_12) ? 12 : 16;
    }
    // ASCII: half width
    return (font_size == FONT_SIZE_12) ? 6 : 8;
}

/**
 * @brief Get pixel from 12x12 bitmap (HZK12 format)
 * HZK12: 24 bytes per character, 2 bytes per row, 12 pixels per row
 */
static inline uint8_t get_bitmap_pixel_12(const uint8_t *bitmap, int row, int col)
{
    if (row < 0 || row >= 12 || col < 0 || col >= 12) return 0;
    int byte_idx = row * 2 + (col / 8);
    int bit_idx = 7 - (col % 8);
    return (bitmap[byte_idx] >> bit_idx) & 0x01;
}

/**
 * @brief Draw 12x12 Chinese character bitmap directly (no scaling)
 */
static void draw_chinese_bitmap_12(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                                   const uint8_t *bitmap, uint8_t mode)
{
    for (int row = 0; row < 12; row++) {
        for (int col = 0; col < 12; col++) {
            uint8_t pixel = get_bitmap_pixel_12(bitmap, row, col);
            if (mode) pixel = !pixel;

            uint8_t px = x + col;
            uint8_t py = y + row;
            if (px < SCREEN_WIDTH && py < SCREEN_HEIGHT) {
                ssd1306_fill_point(dev, px, py, pixel);
            }
        }
    }
}

/**
 * @brief Draw Chinese character (12x12 from HZK12)
 */
static bool draw_chinese_char_12(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                                 uint32_t unicode, uint8_t mode)
{
    // Convert Unicode to GB2312
    uint16_t gb2312 = chinese_font_unicode_to_gb2312(unicode);
    if (gb2312 == 0) {
        // Character not found, draw placeholder box
        for (int i = 0; i < 12; i++) {
            ssd1306_fill_point(dev, x, y + i, 1);
            ssd1306_fill_point(dev, x + 11, y + i, 1);
        }
        for (int i = 0; i < 12; i++) {
            ssd1306_fill_point(dev, x + i, y, 1);
            ssd1306_fill_point(dev, x + i, y + 11, 1);
        }
        return false;
    }

    // Get bitmap (12x12, 24 bytes)
    const uint8_t *bitmap = chinese_font_get_bitmap(gb2312);
    if (!bitmap) {
        return false;
    }

    draw_chinese_bitmap_12(dev, x, y, bitmap, mode);
    return true;
}

bool font_draw_chinese_char(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                            uint32_t unicode, uint8_t mode)
{
    return draw_chinese_char_12(dev, x, y, unicode, mode);
}

void font_draw_string_utf8(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                           const char *str, uint8_t font_size, uint8_t mode)
{
    if (!str || !dev) return;

    uint8_t start_x = x;
    uint8_t curr_x = x;
    uint8_t curr_y = y;

    while (*str) {
        uint32_t codepoint;
        int bytes = utf8_decode_char(str, &codepoint);

        if (bytes == 0) {
            // Invalid UTF-8, skip one byte
            str++;
            continue;
        }

        // Handle newline
        if (codepoint == '\n') {
            curr_x = start_x;
            curr_y += font_size;
            str += bytes;
            continue;
        }

        // Get character width
        uint8_t char_width = font_get_char_width(codepoint, font_size);

        // Check line wrap
        if (curr_x + char_width > SCREEN_WIDTH) {
            curr_x = start_x;
            curr_y += font_size;
        }

        // Check vertical overflow
        if (curr_y + font_size > SCREEN_HEIGHT) {
            break;  // No more room
        }

        // Draw character
        if (is_fullwidth_punct(codepoint)) {
            // Convert fullwidth punctuation to ASCII and draw
            uint8_t ascii_char = fullwidth_to_ascii(codepoint);
            if (ascii_char) {
                ssd1306_draw_char(dev, curr_x, curr_y, ascii_char, font_size, mode);
            }
            curr_x += char_width;
        } else if (font_is_chinese(codepoint)) {
            // Draw Chinese character (12x12 native from HZK12)
            draw_chinese_char_12(dev, curr_x, curr_y, codepoint, mode);
            curr_x += 12;
        } else {
            // Draw ASCII using original SSD1306 function
            ssd1306_draw_char(dev, curr_x, curr_y, (uint8_t)codepoint, font_size, mode);
            curr_x += char_width;
        }

        str += bytes;
    }
}
