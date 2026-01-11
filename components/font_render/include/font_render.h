/**
 * @file font_render.h
 * @brief UTF-8 font renderer with Chinese support for SSD1306 OLED
 */

#ifndef FONT_RENDER_H
#define FONT_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include "ssd1306.h"

#ifdef __cplusplus
extern "C" {
#endif

// Font sizes
#define FONT_SIZE_12    12  // 6x12 ASCII, 12x12 Chinese
#define FONT_SIZE_16    16  // 8x16 ASCII, 16x16 Chinese

/**
 * @brief Draw a UTF-8 encoded string on OLED
 *
 * Supports mixed ASCII and Chinese characters.
 * ASCII uses original SSD1306 fonts, Chinese uses embedded GB2312 font.
 *
 * @param dev SSD1306 device handle
 * @param x Starting X position (0-127)
 * @param y Starting Y position (0-63)
 * @param str UTF-8 encoded string
 * @param font_size Font size (FONT_SIZE_12 or FONT_SIZE_16)
 * @param mode 0: normal, 1: inverse
 */
void font_draw_string_utf8(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                           const char *str, uint8_t font_size, uint8_t mode);

/**
 * @brief Draw a single Chinese character
 *
 * @param dev SSD1306 device handle
 * @param x X position
 * @param y Y position
 * @param unicode Unicode code point (0x4E00-0x9FFF for CJK)
 * @param mode 0: normal, 1: inverse
 * @return true if character was found and drawn, false otherwise
 */
bool font_draw_chinese_char(ssd1306_handle_t dev, uint8_t x, uint8_t y,
                            uint32_t unicode, uint8_t mode);

/**
 * @brief Check if a Unicode code point is a Chinese character
 *
 * @param codepoint Unicode code point
 * @return true if Chinese character
 */
bool font_is_chinese(uint32_t codepoint);

/**
 * @brief Get the display width of a character
 *
 * @param codepoint Unicode code point
 * @param font_size Font size
 * @return Width in pixels (6/8 for ASCII, 12/16 for Chinese)
 */
uint8_t font_get_char_width(uint32_t codepoint, uint8_t font_size);

#ifdef __cplusplus
}
#endif

#endif // FONT_RENDER_H
