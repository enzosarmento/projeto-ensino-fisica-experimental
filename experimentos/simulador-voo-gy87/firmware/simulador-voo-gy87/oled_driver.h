#pragma once

#include <Wire.h>
#include <stdint.h>
#include "config.h"
#include "gfx_fb.h"

// ============================================================================
// Lightweight I2C OLED Driver (SSD1306 / SH1106 128x64, zero external libs)
// ============================================================================

class OledDisplay {
public:
    bool begin(TwoWire& wire) {
        wire_ = &wire;
        addr_ = probeAddress();
        if (addr_ == 0) {
            ready_ = false;
            return false;
        }

        // Initialization sequence (compatible with SSD1306 and SH1106)
        static const uint8_t initCmds[] = {
            0xAE,       // Display OFF
            0xD5, 0x80, // Display clock divide ratio / oscillator freq
            0xA8, 0x3F, // Multiplex ratio = 64 (0x3F)
            0xD3, 0x00, // Display offset = 0
            0x40,       // Display start line = 0
            0x8D, 0x14, // Charge pump ON (SSD1306)
            0x20, 0x02, // Page addressing mode (works on both SSD1306 & SH1106)
#if OLED_FLIP_180
            0xA0,       // Segment remap normal
            0xC0,       // COM scan normal
#else
            0xA1,       // Segment remap 127->0
            0xC8,       // COM scan remapped
#endif
            0xDA, 0x12, // COM pins hardware config (128x64)
            0x81, cfg::OLED_CONTRAST,
            0xD9, 0xF1, // Pre-charge period
            0xDB, 0x40, // VCOMH deselect level
            0xA4,       // Entire display ON follows RAM
            0xA6,       // Normal (non-inverted) display
            0x2E,       // Deactivate scroll
            0xAF        // Display ON
        };

        for (size_t i = 0; i < sizeof(initCmds); ++i) {
            if (!sendCommand(initCmds[i])) {
                ready_ = false;
                return false;
            }
        }

        ready_ = true;
        return true;
    }

    bool isReady() const { return ready_; }
    uint8_t address() const { return addr_; }

    void flush(const GfxFramebuffer& fb) {
        if (!ready_ || !wire_) return;

        const uint8_t* data = fb.data();
        const uint8_t colOffset = (OLED_DRIVER_SH1106 != 0) ? 2 : 0;

        for (uint8_t page = 0; page < GfxFramebuffer::PAGES; ++page) {
            sendCommand(static_cast<uint8_t>(0xB0 | page));
            sendCommand(static_cast<uint8_t>(0x00 | (colOffset & 0x0F)));
            sendCommand(static_cast<uint8_t>(0x10 | ((colOffset >> 4) & 0x0F)));

            const uint8_t* pagePtr = data + static_cast<int>(page) * GfxFramebuffer::WIDTH;
            // Send 128 bytes in 32-byte chunks to stay safely within Wire TX buffer limits
            for (int offset = 0; offset < GfxFramebuffer::WIDTH; offset += 32) {
                wire_->beginTransmission(addr_);
                wire_->write(static_cast<uint8_t>(0x40));
                wire_->write(pagePtr + offset, 32);
                wire_->endTransmission();
            }
        }
    }

private:
    TwoWire* wire_ = nullptr;
    uint8_t addr_ = 0;
    bool ready_ = false;

    uint8_t probeAddress() {
        const uint8_t candidates[2] = { 0x3C, 0x3D };
        for (uint8_t c : candidates) {
            wire_->beginTransmission(c);
            if (wire_->endTransmission() == 0) {
                return c;
            }
        }
        return 0;
    }

    bool sendCommand(uint8_t cmd) {
        wire_->beginTransmission(addr_);
        wire_->write(static_cast<uint8_t>(0x00));
        wire_->write(cmd);
        return wire_->endTransmission() == 0;
    }
};
