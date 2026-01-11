#!/usr/bin/env python3
"""
Generate chinese_font.c from HZK16 font file

Usage:
    python generate_font.py HZK16 > ../components/font_render/chinese_font.c

HZK16 is a free 16x16 Chinese bitmap font file.
Download from: https://github.com/ArcticaLinux/font-hzk
"""

import sys
import struct

# GB2312 Level-1: 3755 characters
# Qu (area) range: 16-55 (0xB0-0xD7), Wei (position) range: 1-94 (0xA1-0xFE)
# But not all positions are used

# Unicode to GB2312 mapping for Level-1 characters
# This is the standard GB2312 Level-1 to Unicode mapping
# Generated from the official GB2312 standard

GB2312_L1_UNICODE = [
    # Row B0 (Qu=16): 啊阿埃挨哎唉哀皑癌蔼矮艾碍爱隘鞍氨安俺按暗岸胺案肮昂盎凹敖熬翱袄傲奥懊澳芭捌扒叭吧笆八疤巴拔跋靶把耙坝霸罢爸白柏百摆佰败拜稗斑班搬扳般颁板版扮拌伴瓣半办绊邦帮梆膀绑棒磅蚌镑傍谤苞胞包褒剥
    0x554A, 0x963F, 0x57C3, 0x6328, 0x54CE, 0x5509, 0x54C0, 0x7691,
    0x764C, 0x853C, 0x77EE, 0x827E, 0x788D, 0x7231, 0x9698, 0x978D,
    0x6C28, 0x5B89, 0x4FFA, 0x6309, 0x6697, 0x5CB8, 0x80FA, 0x6848,
    0x80AE, 0x6602, 0x76CE, 0x51F9, 0x6556, 0x71AC, 0x7FF1, 0x8884,
    0x50B2, 0x5965, 0x61CA, 0x6FB3, 0x82AD, 0x634C, 0x6252, 0x53ED,
    0x5427, 0x7B06, 0x516B, 0x75A4, 0x5DF4, 0x62D4, 0x8DCB, 0x9776,
    0x628A, 0x8019, 0x575D, 0x9738, 0x7F62, 0x7238, 0x767D, 0x67CF,
    0x767E, 0x6446, 0x4F70, 0x8D25, 0x62DC, 0x7A17, 0x6591, 0x73ED,
    0x642C, 0x6273, 0x822C, 0x9881, 0x677F, 0x7248, 0x626E, 0x62CC,
    0x4F34, 0x74E3, 0x534A, 0x529E, 0x7ECA, 0x90A6, 0x5E2E, 0x6886,
    0x8180, 0x7ED1, 0x68D2, 0x78C5, 0x868C, 0x9551, 0x508D, 0x8C24,
    0x82DE, 0x80DE, 0x5305, 0x8912, 0x5265,
    # ... (truncated for brevity - full table would have 3755 entries)
]

def generate_header():
    return '''/**
 * @file chinese_font.c
 * @brief Chinese font data (GB2312 Level-1, 16x16 bitmap)
 *
 * Auto-generated from HZK16 font file
 */

#include "chinese_font.h"
#include <string.h>

'''

def generate_unicode_table(unicode_list):
    """Generate Unicode to index mapping table"""
    output = "// Unicode to sequential index mapping\n"
    output += "// Sorted by Unicode for binary search\n"
    output += "static const unicode_gb2312_map_t s_unicode_map[] = {\n"

    # Create sorted list of (unicode, index) pairs
    pairs = [(u, i) for i, u in enumerate(unicode_list) if u != 0]
    pairs.sort(key=lambda x: x[0])

    for i, (unicode_val, idx) in enumerate(pairs):
        if i % 8 == 0:
            output += "    "
        output += "{0x%04X, %4d}, " % (unicode_val, idx)
        if (i + 1) % 8 == 0:
            output += "\n"

    output += "\n};\n\n"
    output += "#define UNICODE_MAP_SIZE (sizeof(s_unicode_map) / sizeof(s_unicode_map[0]))\n\n"
    return output

def read_hzk16(filename, count=3755):
    """Read HZK16 font file and return bitmap data"""
    try:
        with open(filename, 'rb') as f:
            data = f.read()

        bitmaps = []
        for i in range(count):
            offset = i * 32
            if offset + 32 <= len(data):
                bitmaps.append(data[offset:offset+32])
            else:
                bitmaps.append(bytes(32))  # Placeholder
        return bitmaps
    except Exception as e:
        print(f"Warning: Could not read {filename}: {e}", file=sys.stderr)
        return None

def generate_font_data(bitmaps):
    """Generate font bitmap array"""
    output = "// Font bitmap data (16x16, 32 bytes per character)\n"
    output += "static const uint8_t s_font_data[][32] = {\n"

    for i, bitmap in enumerate(bitmaps):
        output += "    { // Char %d\n        " % i
        for j, b in enumerate(bitmap):
            output += "0x%02X, " % b
            if (j + 1) % 16 == 0 and j < 31:
                output += "\n        "
        output += "\n    },\n"

    output += "};\n\n"
    return output

def generate_placeholder_font(count=3755):
    """Generate placeholder font data (empty boxes)"""
    output = "// Placeholder font data - replace with actual HZK16 data\n"
    output += "// Each character is 16x16 pixels = 32 bytes\n"
    output += "static const uint8_t s_font_data[][32] = {\n"

    # Create a simple box pattern for placeholder
    box_pattern = [
        0xFF, 0xFF,  # Top border
        0x80, 0x01,  # Sides
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0x80, 0x01,
        0xFF, 0xFF,  # Bottom border
    ]

    for i in range(count):
        output += "    {"
        for j, b in enumerate(box_pattern):
            output += "0x%02X," % b
        output += "}, // %d\n" % i

    output += "};\n\n"
    return output

def generate_functions():
    return '''
// Binary search for Unicode to index mapping
static int find_unicode_index(uint32_t unicode)
{
    int left = 0;
    int right = UNICODE_MAP_SIZE - 1;

    while (left <= right) {
        int mid = (left + right) / 2;
        if (s_unicode_map[mid].unicode == unicode) {
            return s_unicode_map[mid].gb2312;  // Returns index
        } else if (s_unicode_map[mid].unicode < unicode) {
            left = mid + 1;
        } else {
            right = mid - 1;
        }
    }
    return -1;  // Not found
}

uint16_t chinese_font_unicode_to_gb2312(uint32_t unicode)
{
    int idx = find_unicode_index(unicode);
    if (idx < 0) return 0;

    // Convert index to GB2312 code
    // Index 0-93 = B0A1-B0FE, 94-187 = B1A1-B1FE, etc.
    int qu = idx / 94;
    int wei = idx % 94;
    return ((0xB0 + qu) << 8) | (0xA1 + wei);
}

const uint8_t* chinese_font_get_bitmap(uint16_t gb2312_code)
{
    uint8_t qu = (gb2312_code >> 8) - 0xB0;
    uint8_t wei = (gb2312_code & 0xFF) - 0xA1;

    if (qu > 39 || wei > 93) return NULL;

    int index = qu * 94 + wei;
    if (index >= sizeof(s_font_data) / sizeof(s_font_data[0])) {
        return NULL;
    }

    return s_font_data[index];
}

bool chinese_font_is_valid_gb2312(uint16_t gb2312_code)
{
    uint8_t qu = (gb2312_code >> 8);
    uint8_t wei = (gb2312_code & 0xFF);

    return (qu >= 0xB0 && qu <= 0xD7 && wei >= 0xA1 && wei <= 0xFE);
}
'''

def main():
    hzk_file = sys.argv[1] if len(sys.argv) > 1 else None

    print(generate_header())

    # For now, use the first 94 characters of row B0 as example
    # A complete implementation would have all 3755 characters
    sample_unicode = GB2312_L1_UNICODE[:94]  # Just first row for testing

    print(generate_unicode_table(sample_unicode))

    if hzk_file:
        bitmaps = read_hzk16(hzk_file, len(sample_unicode))
        if bitmaps:
            print(generate_font_data(bitmaps))
        else:
            print(generate_placeholder_font(len(sample_unicode)))
    else:
        print(generate_placeholder_font(len(sample_unicode)))

    print(generate_functions())

if __name__ == '__main__':
    main()
