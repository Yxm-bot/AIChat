/**
 * @file text_processor.c
 * @brief Text processing utilities for OLED display
 */

#include "text_processor.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

char* text_format_for_oled(const char *text, int max_chars_per_line, int max_lines)
{
    if (!text) return NULL;

    if (max_chars_per_line <= 0) max_chars_per_line = OLED_MAX_CHARS_PER_LINE;
    if (max_lines <= 0) max_lines = OLED_MAX_LINES;

    // Calculate maximum output size
    int max_size = (max_chars_per_line + 1) * max_lines + 1;
    char *result = (char*)malloc(max_size);
    if (!result) return NULL;

    char lines[OLED_MAX_LINES][OLED_LINE_BUFFER_SIZE];
    int line_count = text_split_lines(text, lines, max_lines);

    // Combine lines with newline separators
    result[0] = '\0';
    for (int i = 0; i < line_count; i++) {
        if (i > 0) strcat(result, "\n");
        strcat(result, lines[i]);
    }

    return result;
}

int text_split_lines(const char *text, char lines[][OLED_LINE_BUFFER_SIZE], int max_lines)
{
    if (!text || !lines || max_lines <= 0) return 0;

    // Initialize all lines
    for (int i = 0; i < max_lines; i++) {
        lines[i][0] = '\0';
    }

    int current_line = 0;
    int line_pos = 0;
    int text_len = strlen(text);
    int i = 0;

    while (i < text_len && current_line < max_lines) {
        // Skip leading whitespace at start of line
        while (i < text_len && text[i] == ' ' && line_pos == 0) {
            i++;
        }

        // Handle newlines in input
        if (text[i] == '\n') {
            lines[current_line][line_pos] = '\0';
            current_line++;
            line_pos = 0;
            i++;
            continue;
        }

        // Find the end of the current word
        int word_start = i;
        int word_end = i;
        while (word_end < text_len && text[word_end] != ' ' && text[word_end] != '\n') {
            word_end++;
        }
        int word_len = word_end - word_start;

        // Check if word fits on current line
        if (line_pos + word_len <= OLED_MAX_CHARS_PER_LINE) {
            // Add space before word if not at start of line
            if (line_pos > 0 && line_pos < OLED_MAX_CHARS_PER_LINE) {
                lines[current_line][line_pos++] = ' ';
            }
            // Copy word
            for (int j = word_start; j < word_end && line_pos < OLED_MAX_CHARS_PER_LINE; j++) {
                lines[current_line][line_pos++] = text[j];
            }
            lines[current_line][line_pos] = '\0';
            i = word_end;
            // Skip space after word
            if (i < text_len && text[i] == ' ') i++;
        } else if (word_len > OLED_MAX_CHARS_PER_LINE) {
            // Word is too long, need to split it
            if (line_pos > 0) {
                // Start new line for long word
                current_line++;
                if (current_line >= max_lines) break;
                line_pos = 0;
            }
            // Copy as much as possible
            while (i < word_end && current_line < max_lines) {
                if (line_pos >= OLED_MAX_CHARS_PER_LINE) {
                    lines[current_line][line_pos] = '\0';
                    current_line++;
                    if (current_line >= max_lines) break;
                    line_pos = 0;
                }
                lines[current_line][line_pos++] = text[i++];
            }
            if (current_line < max_lines) {
                lines[current_line][line_pos] = '\0';
            }
            // Skip space after word
            if (i < text_len && text[i] == ' ') i++;
        } else {
            // Word doesn't fit, move to next line
            lines[current_line][line_pos] = '\0';
            current_line++;
            if (current_line >= max_lines) break;
            line_pos = 0;
            // Don't advance i, process word again on new line
        }
    }

    // Ensure last line is null-terminated
    if (current_line < max_lines && line_pos > 0) {
        lines[current_line][line_pos] = '\0';
    }

    // Count actual lines used
    int count = 0;
    for (int j = 0; j < max_lines; j++) {
        if (lines[j][0] != '\0') count = j + 1;
    }

    // If there's more text, add ellipsis to last line
    if (i < text_len && count > 0) {
        int last_line = count - 1;
        int len = strlen(lines[last_line]);
        if (len >= 3) {
            lines[last_line][len - 3] = '.';
            lines[last_line][len - 2] = '.';
            lines[last_line][len - 1] = '.';
        } else if (len + 3 <= OLED_MAX_CHARS_PER_LINE) {
            strcat(lines[last_line], "...");
        }
    }

    return count;
}

void text_truncate(char *text, int max_chars, bool add_ellipsis)
{
    if (!text || max_chars <= 0) return;

    int len = strlen(text);
    if (len <= max_chars) return;

    if (add_ellipsis && max_chars > 3) {
        text[max_chars - 3] = '.';
        text[max_chars - 2] = '.';
        text[max_chars - 1] = '.';
        text[max_chars] = '\0';
    } else {
        text[max_chars] = '\0';
    }
}

int text_display_length(const char *text)
{
    if (!text) return 0;
    return strlen(text);
}
