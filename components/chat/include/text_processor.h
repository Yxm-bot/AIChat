/**
 * @file text_processor.h
 * @brief Text processing utilities for OLED display
 */

#ifndef TEXT_PROCESSOR_H
#define TEXT_PROCESSOR_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// OLED display constraints
#define OLED_MAX_CHARS_PER_LINE  16
#define OLED_MAX_LINES           4
#define OLED_LINE_BUFFER_SIZE    17  // 16 chars + null terminator

/**
 * @brief Format text for OLED display
 *
 * Formats text to fit within OLED constraints, handling word wrapping
 * and truncation with ellipsis.
 *
 * @param text Input text
 * @param max_chars_per_line Maximum characters per line (default 16)
 * @param max_lines Maximum number of lines (default 4)
 * @return Formatted text (caller must free), or NULL on error
 */
char* text_format_for_oled(const char *text, int max_chars_per_line, int max_lines);

/**
 * @brief Split text into lines for OLED display
 *
 * @param text Input text
 * @param lines Output array of lines (each line is 17 bytes including null)
 * @param max_lines Maximum number of lines to fill
 * @return Number of lines filled
 */
int text_split_lines(const char *text, char lines[][OLED_LINE_BUFFER_SIZE], int max_lines);

/**
 * @brief Truncate text to specified length
 *
 * @param text Text to truncate (modified in place)
 * @param max_chars Maximum characters (including ellipsis if added)
 * @param add_ellipsis If true, add "..." when truncating
 */
void text_truncate(char *text, int max_chars, bool add_ellipsis);

/**
 * @brief Get display length of a line (for OLED positioning)
 *
 * @param text Line text
 * @return Display length in characters
 */
int text_display_length(const char *text);

#ifdef __cplusplus
}
#endif

#endif // TEXT_PROCESSOR_H
