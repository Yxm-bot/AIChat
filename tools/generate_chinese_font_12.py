#!/usr/bin/env python3
"""
从 HZK12 字库生成 chinese_font.c (12x12 点阵)

使用方法:
1. 运行: python generate_chinese_font_12.py HZK12
2. 将生成的 chinese_font.c 复制到 components/font_render/
"""

import sys
import os

def gb2312_to_unicode(qu, wei):
    """将 GB2312 区位码转换为 Unicode"""
    gb_code = bytes([qu + 0xA0, wei + 0xA0])
    try:
        return ord(gb_code.decode('gb2312'))
    except:
        return 0xFFFF

def load_hzk12(filename):
    """加载 HZK12 字库文件"""
    with open(filename, 'rb') as f:
        return f.read()

def get_char_bitmap_12(hzk_data, qu, wei):
    """获取指定区位的字符位图 (12x12, 24字节)
    qu: 区码 (1-94)
    wei: 位码 (1-94)
    """
    # HZK12 索引计算: (区码-1)*94 + (位码-1), 每字符24字节
    offset = ((qu - 1) * 94 + (wei - 1)) * 24
    if offset + 24 <= len(hzk_data):
        return hzk_data[offset:offset+24]
    return bytes(24)

def generate_font_c(hzk_data):
    """生成 chinese_font.c 文件内容"""
    output = []
    output.append('''/**
 * @file chinese_font.c
 * @brief Chinese font data (GB2312 Level-1, 12x12 bitmap)
 *
 * Auto-generated from HZK12 font file
 * Contains 3755 commonly used Chinese characters
 */

#include "chinese_font.h"
#include <string.h>

// ============================================================================
// Unicode to Index Mapping Table (sorted by Unicode for binary search)
// ============================================================================

typedef struct {
    uint16_t unicode;
    uint16_t index;
} unicode_index_t;

''')

    # 生成 GB2312 一级汉字的 Unicode 映射
    unicode_to_index = []
    font_data = []
    index = 0

    for qu in range(16, 56):  # 区码 16-55 (对应 0xB0-0xD7)
        for wei in range(1, 95):  # 位码 1-94 (对应 0xA1-0xFE)
            # 跳过 D7F9 之后的无效区域
            if qu == 55 and wei > 89:
                continue

            unicode_val = gb2312_to_unicode(qu, wei)
            if unicode_val != 0xFFFF and unicode_val != 0:
                unicode_to_index.append((unicode_val, index))
                bitmap = get_char_bitmap_12(hzk_data, qu, wei)
                font_data.append((bitmap, unicode_val))
                index += 1

    print(f"Total characters: {len(font_data)}", file=sys.stderr)

    # 按 Unicode 排序
    unicode_to_index.sort(key=lambda x: x[0])

    output.append('static const unicode_index_t s_unicode_map[] = {\n')
    for i, (unicode_val, idx) in enumerate(unicode_to_index):
        if i % 8 == 0:
            output.append('    ')
        output.append('{0x%04X,%4d},' % (unicode_val, idx))
        if (i + 1) % 8 == 0:
            output.append('\n')
    output.append('\n};\n\n')
    output.append('#define UNICODE_MAP_SIZE (sizeof(s_unicode_map) / sizeof(s_unicode_map[0]))\n\n')

    # 生成字体位图数据 (12x12, 24字节/字符)
    output.append('// ============================================================================\n')
    output.append('// Font Bitmap Data (12x12, 24 bytes per character)\n')
    output.append('// ============================================================================\n\n')
    output.append('static const uint8_t s_font_data[][24] = {\n')

    for i, (bitmap, unicode_val) in enumerate(font_data):
        output.append('    {')
        for j, b in enumerate(bitmap):
            output.append('0x%02X,' % b)
        output.append('}, // %d U+%04X\n' % (i, unicode_val))

    output.append('};\n\n')
    output.append('#define FONT_DATA_SIZE (sizeof(s_font_data) / sizeof(s_font_data[0]))\n\n')

    # 生成函数实现
    output.append('''
// ============================================================================
// Functions
// ============================================================================

static int find_unicode_index(uint32_t unicode)
{
    if (unicode > 0xFFFF) return -1;

    int left = 0;
    int right = UNICODE_MAP_SIZE - 1;

    while (left <= right) {
        int mid = (left + right) / 2;
        if (s_unicode_map[mid].unicode == (uint16_t)unicode) {
            return s_unicode_map[mid].index;
        } else if (s_unicode_map[mid].unicode < (uint16_t)unicode) {
            left = mid + 1;
        } else {
            right = mid - 1;
        }
    }
    return -1;
}

uint16_t chinese_font_unicode_to_gb2312(uint32_t unicode)
{
    int idx = find_unicode_index(unicode);
    if (idx < 0) return 0;
    return (uint16_t)(0xB0A1 + idx);
}

const uint8_t* chinese_font_get_bitmap(uint16_t gb2312_code)
{
    int index = gb2312_code - 0xB0A1;
    if (index < 0 || index >= (int)FONT_DATA_SIZE) {
        return NULL;
    }
    return s_font_data[index];
}

bool chinese_font_is_valid_gb2312(uint16_t gb2312_code)
{
    int index = gb2312_code - 0xB0A1;
    return (index >= 0 && index < (int)FONT_DATA_SIZE);
}
''')

    return ''.join(output)

def main():
    if len(sys.argv) < 2:
        print("Usage: python generate_chinese_font_12.py <HZK12 file>")
        sys.exit(1)

    hzk_file = sys.argv[1]
    if not os.path.exists(hzk_file):
        print(f"Error: file not found: {hzk_file}", file=sys.stderr)
        sys.exit(1)

    hzk_data = load_hzk12(hzk_file)
    print(f"Loaded HZK12, size: {len(hzk_data)} bytes", file=sys.stderr)

    c_code = generate_font_c(hzk_data)
    print(c_code)

    print(f"Done!", file=sys.stderr)

if __name__ == '__main__':
    main()
