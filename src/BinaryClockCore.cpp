#include "BinaryClockCore.h"

BinaryClockCore::BinaryClockCore() 
    : _hour(0), _minute(0), _second(0) {
}

void BinaryClockCore::setTime(uint8_t hour, uint8_t minute, uint8_t second) {
    _hour = hour;
    _minute = minute;
    _second = second;
    normalizeTime();
}

void BinaryClockCore::incrementSecond() {
    _second++;
    normalizeTime();
}

TimeData BinaryClockCore::getTime() const {
    TimeData td;
    td.hour = _hour;
    td.minute = _minute;
    td.second = _second;
    return td;
}

BinaryTime BinaryClockCore::getBinaryTime() const {
    BinaryTime bt;
    
    // Extract digits
    uint8_t h1 = _hour / 10;    // Hour tens
    uint8_t h2 = _hour % 10;    // Hour units
    uint8_t m1 = _minute / 10;  // Minute tens
    uint8_t m2 = _minute % 10;  // Minute units
    uint8_t s1 = _second / 10;  // Second tens
    uint8_t s2 = _second % 10;  // Second units
    
    // Convert each digit to 4-bit binary
    dec2bin(h1, bt.h1Bits);
    dec2bin(h2, bt.h2Bits);
    dec2bin(m1, bt.m1Bits);
    dec2bin(m2, bt.m2Bits);
    dec2bin(s1, bt.s1Bits);
    dec2bin(s2, bt.s2Bits);
    
    return bt;
}

void BinaryClockCore::dec2bin(uint8_t decimal, uint8_t bits[4]) {
    // Convert decimal digit (0-9) to 4-bit binary array
    // bits[0] = LSB (bit 0)
    // bits[3] = MSB (bit 3)
    // Similar to the Lua dec2bin function
    for (int i = 0; i < 4; i++) {
        bits[i] = (decimal >> i) & 1;
    }
}

String BinaryClockCore::getTimeString() const {
    char buffer[9];  // "HH:MM:SS\0"
    snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", _hour, _minute, _second);
    return String(buffer);
}

void BinaryClockCore::normalizeTime() {
    // Handle second overflow
    if (_second >= 60) {
        _minute += _second / 60;
        _second %= 60;
    }
    
    // Handle minute overflow
    if (_minute >= 60) {
        _hour += _minute / 60;
        _minute %= 60;
    }
    
    // Handle hour overflow (24-hour format)
    if (_hour >= 24) {
        _hour %= 24;
    }
}
