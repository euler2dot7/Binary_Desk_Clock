#ifndef SETTINGS_MANAGER_H
#define SETTINGS_MANAGER_H

#include <Arduino.h>
#include <EEPROM.h>
#include "Config.h"

/**
 * SettingsManager - Store/retrieve persistent settings
 */
struct ClockSettings {
    uint8_t magic;           // Magic byte for validation
    uint8_t brightness;      // Display brightness 0-15
    int32_t timezoneOffset;  // Timezone offset in seconds
    char timezoneName[32];   // Timezone name for display
    uint16_t timeDisplayInterval;  // Minutes between decimal time displays, 0 = off
};

class SettingsManager {
public:
    SettingsManager();
    
    void begin();
    void save();
    void load();
    void reset();
    
    // Brightness
    uint8_t getBrightness() const { return _settings.brightness; }
    void setBrightness(uint8_t brightness);
    
    // Timezone
    int32_t getTimezoneOffset() const { return _settings.timezoneOffset; }
    void setTimezoneOffset(int32_t offset);
    String getTimezoneName() const { return String(_settings.timezoneName); }
    void setTimezoneName(const char* name);

    // Periodic decimal time display (minutes, 0 = off)
    uint16_t getTimeDisplayInterval() const { return _settings.timeDisplayInterval; }
    void setTimeDisplayInterval(uint16_t minutes);
    
private:
    ClockSettings _settings;
    bool _dirty;
};

#endif // SETTINGS_MANAGER_H
