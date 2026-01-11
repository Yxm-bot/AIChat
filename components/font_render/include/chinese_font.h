/**
 * @file chinese_font.h
 * @brief Chinese font data (GB2312 Level-1, 3755 characters, 16x16 bitmap)
 */

#ifndef CHINESE_FONT_H
#define CHINESE_FONT_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Font parameters
#define CHINESE_FONT_WIDTH   16   // Character width in pixels
#define CHINESE_FONT_HEIGHT  16   // Character height in pixels
#define CHINESE_FONT_BYTES   32   // Bytes per character (16*16/8)

// GB2312 Level-1 range: 0xB0A1 - 0xD7F9 (3755 characters)
#define GB2312_L1_START_QU   16   // Starting Qu (area code), 0-based: 0xB0 - 0xA0 = 0x10
#define GB2312_L1_END_QU     55   // Ending Qu
#define GB2312_L1_COUNT      3755 // Total characters

/**
 * @brief Unicode to GB2312 lookup table entry
 */
typedef struct {
    uint16_t unicode;   // Unicode code point (only lower 16 bits needed for CJK Basic)
    uint16_t gb2312;    // GB2312 code (high byte: Qu+0xA0, low byte: Wei+0xA0)
} unicode_gb2312_map_t;

/**
 * @brief Get font bitmap data for a GB2312 character
 *
 * @param gb2312_code GB2312 code (e.g., 0xB0A1)
 * @return Pointer to 32-byte bitmap data, or NULL if not found
 */
const uint8_t* chinese_font_get_bitmap(uint16_t gb2312_code);

/**
 * @brief Convert Unicode to GB2312
 *
 * @param unicode Unicode code point
 * @return GB2312 code, or 0 if not found
 */
uint16_t chinese_font_unicode_to_gb2312(uint32_t unicode);

/**
 * @brief Check if GB2312 code is valid Level-1 character
 *
 * @param gb2312_code GB2312 code
 * @return true if valid
 */
bool chinese_font_is_valid_gb2312(uint16_t gb2312_code);

#ifdef __cplusplus
}
#endif

#endif // CHINESE_FONT_H
