#pragma once

#include <stdint.h>
#include <string.h>
#include <math.h>
#include "config.h"

// ============================================================================
// 1-bit Page-Organized Framebuffer (128x64, native SSD1306/SH1106 layout)
// Includes Cohen-Sutherland 2D line clipping and compact 3x5 bitmap font.
// ============================================================================

class GfxFramebuffer {
public:
    static constexpr int WIDTH  = cfg::SCREEN_W;
    static constexpr int HEIGHT = cfg::SCREEN_H;
    static constexpr int PAGES  = HEIGHT / 8;
    static constexpr int BUF_SIZE = WIDTH * PAGES;

    GfxFramebuffer() {
        clear();
        resetClipRect();
    }

    void clear(bool on = false) {
        memset(buf_, on ? 0xFF : 0x00, BUF_SIZE);
    }

    const uint8_t* data() const { return buf_; }
    uint8_t* data() { return buf_; }

    void setClipRect(int x0, int y0, int x1, int y1) {
        clipX0_ = (x0 < 0) ? 0 : x0;
        clipY0_ = (y0 < 0) ? 0 : y0;
        clipX1_ = (x1 >= WIDTH) ? (WIDTH - 1) : x1;
        clipY1_ = (y1 >= HEIGHT) ? (HEIGHT - 1) : y1;
    }

    void resetClipRect() {
        clipX0_ = 0;
        clipY0_ = 0;
        clipX1_ = WIDTH - 1;
        clipY1_ = HEIGHT - 1;
    }

    inline void setPixel(int x, int y, bool on = true) {
        if (x < clipX0_ || x > clipX1_ || y < clipY0_ || y > clipY1_) return;
        const int idx = x + (y >> 3) * WIDTH;
        const uint8_t mask = static_cast<uint8_t>(1u << (y & 7));
        if (on) {
            buf_[idx] |= mask;
        } else {
            buf_[idx] &= static_cast<uint8_t>(~mask);
        }
    }

    inline bool getPixel(int x, int y) const {
        if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return false;
        const int idx = x + (y >> 3) * WIDTH;
        return (buf_[idx] & (1u << (y & 7))) != 0;
    }

    void drawHLine(int x, int y, int w, bool on = true) {
        if (w <= 0) return;
        for (int i = 0; i < w; ++i) setPixel(x + i, y, on);
    }

    void drawVLine(int x, int y, int h, bool on = true) {
        if (h <= 0) return;
        for (int i = 0; i < h; ++i) setPixel(x, y + i, on);
    }

    void drawRect(int x, int y, int w, int h, bool on = true) {
        if (w <= 0 || h <= 0) return;
        drawHLine(x, y, w, on);
        drawHLine(x, y + h - 1, w, on);
        drawVLine(x, y, h, on);
        drawVLine(x + w - 1, y, h, on);
    }

    void fillRect(int x, int y, int w, int h, bool on = true) {
        if (w <= 0 || h <= 0) return;
        for (int py = y; py < y + h; ++py) {
            for (int px = x; px < x + w; ++px) {
                setPixel(px, py, on);
            }
        }
    }

    void drawCircle(int cx, int cy, int r, bool on = true) {
        if (r <= 0) {
            setPixel(cx, cy, on);
            return;
        }
        int x = r;
        int y = 0;
        int err = 1 - x;
        while (x >= y) {
            setPixel(cx + x, cy + y, on);
            setPixel(cx + y, cy + x, on);
            setPixel(cx - y, cy + x, on);
            setPixel(cx - x, cy + y, on);
            setPixel(cx - x, cy - y, on);
            setPixel(cx - y, cy - x, on);
            setPixel(cx + y, cy - x, on);
            setPixel(cx + x, cy - y, on);
            ++y;
            if (err < 0) {
                err += 2 * y + 1;
            } else {
                --x;
                err += 2 * (y - x) + 1;
            }
        }
    }

    void drawLine(int x0, int y0, int x1, int y1, bool on = true) {
        if (!clipLine2D(x0, y0, x1, y1)) return;
        int dx = abs(x1 - x0);
        int sx = (x0 < x1) ? 1 : -1;
        int dy = -abs(y1 - y0);
        int sy = (y0 < y1) ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            setPixel(x0, y0, on);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    void drawDashedLine(int x0, int y0, int x1, int y1, int dashLen = 3, int gapLen = 3, bool on = true) {
        if (!clipLine2D(x0, y0, x1, y1)) return;
        int dx = abs(x1 - x0);
        int sx = (x0 < x1) ? 1 : -1;
        int dy = -abs(y1 - y0);
        int sy = (y0 < y1) ? 1 : -1;
        int err = dx + dy;
        const int period = (dashLen + gapLen > 0) ? (dashLen + gapLen) : 1;
        int step = 0;
        for (;;) {
            if ((step % period) < dashLen) {
                setPixel(x0, y0, on);
            }
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
            ++step;
        }
    }

    // 3x5 compact bitmap font rendering
    void drawChar(int x, int y, char c, int scale = 1, bool on = true) {
        const uint16_t glyph = lookupGlyph3x5(c);
        for (int row = 0; row < 5; ++row) {
            const uint8_t bits = static_cast<uint8_t>((glyph >> ((4 - row) * 3)) & 0x7);
            for (int col = 0; col < 3; ++col) {
                if (bits & (1u << (2 - col))) {
                    if (scale <= 1) {
                        setPixel(x + col, y + row, on);
                    } else {
                        fillRect(x + col * scale, y + row * scale, scale, scale, on);
                    }
                }
            }
        }
    }

    void drawText(int x, int y, const char* str, int scale = 1, bool on = true) {
        if (!str) return;
        const int adv = 4 * ((scale < 1) ? 1 : scale);
        int cx = x;
        for (size_t i = 0; str[i] != '\0'; ++i) {
            drawChar(cx, y, str[i], scale, on);
            cx += adv;
        }
    }

    int measureTextWidth(const char* str, int scale = 1) const {
        if (!str || str[0] == '\0') return 0;
        const int s = (scale < 1) ? 1 : scale;
        const int len = static_cast<int>(strlen(str));
        return len * 4 * s - s;
    }

    void drawInt(int x, int y, int val, int scale = 1, bool on = true) {
        char tmp[16];
        intToStr(val, tmp, sizeof(tmp));
        drawText(x, y, tmp, scale, on);
    }

    void drawFloat1(int x, int y, float val, int scale = 1, bool on = true) {
        char tmp[20];
        float1ToStr(val, tmp, sizeof(tmp));
        drawText(x, y, tmp, scale, on);
    }

    static void intToStr(int v, char* out, size_t outCap) {
        if (outCap < 2) return;
        size_t pos = 0;
        unsigned int uv = 0;
        if (v < 0) {
            out[pos++] = '-';
            uv = static_cast<unsigned int>(-(v + 1)) + 1u;
        } else {
            uv = static_cast<unsigned int>(v);
        }
        char rev[14];
        int rlen = 0;
        do {
            rev[rlen++] = static_cast<char>('0' + (uv % 10u));
            uv /= 10u;
        } while (uv > 0 && rlen < 13);
        for (int i = rlen - 1; i >= 0 && pos + 1 < outCap; --i) {
            out[pos++] = rev[i];
        }
        out[pos] = '\0';
    }

    static void float1ToStr(float v, char* out, size_t outCap) {
        if (outCap < 4) return;
        int scaled = static_cast<int>(lroundf(v * 10.0f));
        size_t pos = 0;
        if (scaled < 0) {
            out[pos++] = '-';
            scaled = -scaled;
        }
        int ip = scaled / 10;
        int fp = scaled % 10;
        char intBuf[14];
        intToStr(ip, intBuf, sizeof(intBuf));
        for (int i = 0; intBuf[i] != '\0' && pos + 3 < outCap; ++i) {
            out[pos++] = intBuf[i];
        }
        if (pos + 2 < outCap) {
            out[pos++] = '.';
            out[pos++] = static_cast<char>('0' + fp);
        }
        out[pos] = '\0';
    }

private:
    uint8_t buf_[BUF_SIZE];
    int clipX0_ = 0;
    int clipY0_ = 0;
    int clipX1_ = WIDTH - 1;
    int clipY1_ = HEIGHT - 1;

    uint8_t outCode(int x, int y) const {
        uint8_t code = 0;
        if (x < clipX0_) code |= 1;
        else if (x > clipX1_) code |= 2;
        if (y < clipY0_) code |= 4;
        else if (y > clipY1_) code |= 8;
        return code;
    }

    bool clipLine2D(int& x0, int& y0, int& x1, int& y1) const {
        uint8_t c0 = outCode(x0, y0);
        uint8_t c1 = outCode(x1, y1);
        for (int iter = 0; iter < 16; ++iter) {
            if ((c0 | c1) == 0) return true;
            if ((c0 & c1) != 0) return false;
            uint8_t cOut = c0 ? c0 : c1;
            int64_t x = 0;
            int64_t y = 0;
            const int64_t dx = static_cast<int64_t>(x1) - static_cast<int64_t>(x0);
            const int64_t dy = static_cast<int64_t>(y1) - static_cast<int64_t>(y0);

            if (cOut & 8) { // bottom (y > clipY1_)
                if (dy == 0) return false;
                x = x0 + dx * (clipY1_ - y0) / dy;
                y = clipY1_;
            } else if (cOut & 4) { // top (y < clipY0_)
                if (dy == 0) return false;
                x = x0 + dx * (clipY0_ - y0) / dy;
                y = clipY0_;
            } else if (cOut & 2) { // right (x > clipX1_)
                if (dx == 0) return false;
                y = y0 + dy * (clipX1_ - x0) / dx;
                x = clipX1_;
            } else { // left (x < clipX0_)
                if (dx == 0) return false;
                y = y0 + dy * (clipX0_ - x0) / dx;
                x = clipX0_;
            }

            if (cOut == c0) {
                x0 = static_cast<int>(x);
                y0 = static_cast<int>(y);
                c0 = outCode(x0, y0);
            } else {
                x1 = static_cast<int>(x);
                y1 = static_cast<int>(y);
                c1 = outCode(x1, y1);
            }
        }
        return false;
    }

    static constexpr uint16_t pack3x5(uint8_t r0, uint8_t r1, uint8_t r2, uint8_t r3, uint8_t r4) {
        return static_cast<uint16_t>(
            ((r0 & 0x7u) << 12) |
            ((r1 & 0x7u) << 9)  |
            ((r2 & 0x7u) << 6)  |
            ((r3 & 0x7u) << 3)  |
            (r4 & 0x7u)
        );
    }

    static uint16_t lookupGlyph3x5(char c) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        switch (c) {
            case '0': return pack3x5(7, 5, 5, 5, 7);
            case '1': return pack3x5(2, 6, 2, 2, 7);
            case '2': return pack3x5(7, 1, 7, 4, 7);
            case '3': return pack3x5(7, 1, 7, 1, 7);
            case '4': return pack3x5(5, 5, 7, 1, 1);
            case '5': return pack3x5(7, 4, 7, 1, 7);
            case '6': return pack3x5(7, 4, 7, 5, 7);
            case '7': return pack3x5(7, 1, 1, 2, 2);
            case '8': return pack3x5(7, 5, 7, 5, 7);
            case '9': return pack3x5(7, 5, 7, 1, 7);
            case 'A': return pack3x5(2, 5, 7, 5, 5);
            case 'B': return pack3x5(6, 5, 6, 5, 6);
            case 'C': return pack3x5(7, 4, 4, 4, 7);
            case 'D': return pack3x5(6, 5, 5, 5, 6);
            case 'E': return pack3x5(7, 4, 6, 4, 7);
            case 'F': return pack3x5(7, 4, 6, 4, 4);
            case 'G': return pack3x5(7, 4, 5, 5, 7);
            case 'H': return pack3x5(5, 5, 7, 5, 5);
            case 'I': return pack3x5(7, 2, 2, 2, 7);
            case 'J': return pack3x5(1, 1, 1, 5, 7);
            case 'K': return pack3x5(5, 5, 6, 5, 5);
            case 'L': return pack3x5(4, 4, 4, 4, 7);
            case 'M': return pack3x5(5, 7, 7, 5, 5);
            case 'N': return pack3x5(5, 7, 7, 7, 5);
            case 'O': return pack3x5(7, 5, 5, 5, 7);
            case 'P': return pack3x5(7, 5, 7, 4, 4);
            case 'Q': return pack3x5(7, 5, 5, 7, 1);
            case 'R': return pack3x5(7, 5, 6, 5, 5);
            case 'S': return pack3x5(7, 4, 7, 1, 7);
            case 'T': return pack3x5(7, 2, 2, 2, 2);
            case 'U': return pack3x5(5, 5, 5, 5, 7);
            case 'V': return pack3x5(5, 5, 5, 5, 2);
            case 'W': return pack3x5(5, 5, 7, 7, 5);
            case 'X': return pack3x5(5, 5, 2, 5, 5);
            case 'Y': return pack3x5(5, 5, 2, 2, 2);
            case 'Z': return pack3x5(7, 1, 2, 4, 7);
            case '+': return pack3x5(0, 2, 7, 2, 0);
            case '-': return pack3x5(0, 0, 7, 0, 0);
            case ':': return pack3x5(0, 2, 0, 2, 0);
            case '.': return pack3x5(0, 0, 0, 0, 2);
            case '/': return pack3x5(1, 1, 2, 4, 4);
            case '!': return pack3x5(2, 2, 2, 0, 2);
            case '%': return pack3x5(5, 1, 2, 4, 5);
            case '_': return pack3x5(0, 0, 0, 0, 7);
            case '>': return pack3x5(4, 2, 1, 2, 4);
            case '<': return pack3x5(1, 2, 4, 2, 1);
            case '=': return pack3x5(0, 7, 0, 7, 0);
            case '^': return pack3x5(2, 5, 0, 0, 0);
            case ' ':
            default:  return 0;
        }
    }
};
