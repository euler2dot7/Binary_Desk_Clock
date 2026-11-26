#ifndef BINARY_CLOCK_CORE_H
#define BINARY_CLOCK_CORE_H

#include <Arduino.h>

/**
 * BinaryClockCore - Core time logic and representation
 * 
 * Responsibilities:
 * - Keep current time (hours, minutes, seconds)
 * - Convert decimal digits to 4-bit binary arrays
 * - Provide time data in format suitable for binary display
 */

struct BinaryTime {
    uint8_t h1Bits[4];  // Hour tens digit (4 bits)
    uint8_t h2Bits[4];  // Hour units digit (4 bits)
    uint8_t m1Bits[4];  // Minute tens digit (4 bits)
    uint8_t m2Bits[4];  // Minute units digit (4 bits)
    uint8_t s1Bits[4];  // Second tens digit (4 bits)
    uint8_t s2Bits[4];  // Second units digit (4 bits)
};

struct TimeData {
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
};

class BinaryClockCore {
public:
    BinaryClockCore();
    
    // Time management
    void setTime(uint8_t hour, uint8_t minute, uint8_t second);
    void incrementSecond();
    TimeData getTime() const;
    BinaryTime getBinaryTime() const;
    
    // Helper to convert decimal digit (0-9) to 4-bit binary array
    // Similar to dec2bin(num, 4) from Lua script
    static void dec2bin(uint8_t decimal, uint8_t bits[4]);
    
    // Format time as string "HH:MM:SS"
    String getTimeString() const;
    
private:
    uint8_t _hour;
    uint8_t _minute;
    uint8_t _second;
    
    // Normalize time values (handle overflow)
    void normalizeTime();
};

#endif // BINARY_CLOCK_CORE_H
