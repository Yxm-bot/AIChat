#!/usr/bin/env python3
"""
从 HZK16 字库生成 chinese_font.c

使用方法:
1. 下载 HZK16: https://github.com/aguegu/BitmapFont/raw/master/font/HZK16
2. 运行: python generate_chinese_font.py HZK16
3. 将生成的 chinese_font.c 复制到 components/font_render/
"""

import sys
import os

def gb2312_to_unicode(qu, wei):
    """将 GB2312 区位码转换为 Unicode"""
    # GB2312 编码: 高字节 = 区码 + 0xA0, 低字节 = 位码 + 0xA0
    gb_code = bytes([qu + 0xA0, wei + 0xA0])
    try:
        # 使用 Python 内置的 gb2312 编码转换
        return ord(gb_code.decode('gb2312'))
    except:
        return 0xFFFF  # 无效字符

def load_hzk16(filename):
    """加载 HZK16 字库文件"""
    with open(filename, 'rb') as f:
        return f.read()

def get_char_bitmap(hzk_data, qu, wei):
    """获取指定区位的字符位图
    qu: 区码 (1-94)
    wei: 位码 (1-94)
    """
    # HZK16 索引计算: (区码-1)*94 + (位码-1)
    offset = ((qu - 1) * 94 + (wei - 1)) * 32
    if offset + 32 <= len(hzk_data):
        return hzk_data[offset:offset+32]
    return bytes(32)

def generate_font_c(hzk_data):
    """生成 chinese_font.c 文件内容"""
    output = []
    output.append('''/**
 * @file chinese_font.c
 * @brief Chinese font data (GB2312 Level-1, 16x16 bitmap)
 *
 * Auto-generated from HZK16 font file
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
    # 一级汉字: 区码 16-55 (0xB0-0xD7), 位码 1-94 (0xA1-0xFE)
    unicode_to_index = []
    font_data = []
    index = 0

    for qu in range(16, 56):  # 区码 16-55 (对应 0xB0-0xD7)
        for wei in range(1, 95):  # 位码 1-94 (对应 0xA1-0xFE)
            # 跳过 D7F9 之后的无效区域
            if qu == 55 and wei > 89:  # D7区只到89位
                continue

            unicode_val = gb2312_to_unicode(qu, wei)
            if unicode_val != 0xFFFF and unicode_val != 0:
                unicode_to_index.append((unicode_val, index))
                # 获取字体位图
                bitmap = get_char_bitmap(hzk_data, qu, wei)
                font_data.append((bitmap, unicode_val))
                index += 1

    print(f"共生成 {len(font_data)} 个汉字", file=sys.stderr)

    # 按 Unicode 排序（用于二分查找）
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

    # 生成字体位图数据
    output.append('// ============================================================================\n')
    output.append('// Font Bitmap Data (16x16, 32 bytes per character)\n')
    output.append('// ============================================================================\n\n')
    output.append('static const uint8_t s_font_data[][32] = {\n')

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
        print("用法: python generate_chinese_font.py <HZK16文件路径>")
        print("")
        print("下载 HZK16:")
        print("  https://github.com/aguegu/BitmapFont/raw/master/font/HZK16")
        print("")
        print("示例:")
        print("  python generate_chinese_font.py HZK16 > ../components/font_render/chinese_font.c")
        sys.exit(1)

    hzk_file = sys.argv[1]
    if not os.path.exists(hzk_file):
        print(f"错误: 文件不存在: {hzk_file}", file=sys.stderr)
        sys.exit(1)

    hzk_data = load_hzk16(hzk_file)
    print(f"已加载 HZK16, 大小: {len(hzk_data)} 字节", file=sys.stderr)

    c_code = generate_font_c(hzk_data)
    print(c_code)

    print(f"生成完成!", file=sys.stderr)

if __name__ == '__main__':
    main()
