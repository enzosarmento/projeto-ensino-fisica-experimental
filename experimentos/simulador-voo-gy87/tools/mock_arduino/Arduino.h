#pragma once

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOW  0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

inline uint32_t g_mockMillis = 0;

inline void pinMode(uint8_t, uint8_t) {}
inline int digitalRead(uint8_t) { return HIGH; }
inline void delay(uint32_t ms) { g_mockMillis += ms; }
inline uint32_t millis() { return g_mockMillis; }
inline uint32_t micros() { return g_mockMillis * 1000u; }

struct MockSerial {
    void begin(unsigned long) {}
    int available() { return 0; }
    int read() { return -1; }
    void print(const char*) {}
    void print(int) {}
    void print(float, int = 2) {}
    void println() {}
    void println(const char*) {}
    void println(int) {}
    void println(uint32_t) {}
    void println(float, int = 2) {}
};

inline MockSerial Serial;
