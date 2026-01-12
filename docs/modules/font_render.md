# font_render 模块

## 功能
UTF-8字体渲染，支持中英文混合显示，用于SSD1306 OLED。

## 字体尺寸

| 常量 | ASCII | 中文 |
|------|-------|------|
| `FONT_SIZE_12` | 6x12 | 12x12 |
| `FONT_SIZE_16` | 8x16 | 16x16 |

## 接口

| 函数 | 说明 |
|------|------|
| `font_draw_string_utf8(dev, x, y, str, size, mode)` | 绘制UTF-8字符串 |
| `font_draw_chinese_char(dev, x, y, unicode, mode)` | 绘制单个中文字符 |
| `font_is_chinese(codepoint)` | 判断是否为中文字符 |
| `font_get_char_width(codepoint, size)` | 获取字符显示宽度 |

## 参数说明

| 参数 | 说明 |
|------|------|
| dev | SSD1306设备句柄 |
| x | X坐标（0-127） |
| y | Y坐标（0-63） |
| str | UTF-8编码字符串 |
| size | 字体大小（FONT_SIZE_12/16） |
| mode | 0=正常，1=反色 |

## 使用示例

```c
ssd1306_handle_t dev = display_get_handle();

// 显示中英文混合
font_draw_string_utf8(dev, 0, 0, "Hello 你好", FONT_SIZE_12, 0);

// 获取字符宽度
uint8_t w = font_get_char_width(0x4E2D, FONT_SIZE_12);  // '中'字宽度=12
```

## 依赖
- ssd1306
- 内嵌GB2312字库
