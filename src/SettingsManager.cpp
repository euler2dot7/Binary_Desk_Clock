#include "SettingsManager.h"

SettingsManager::SettingsManager() : _dirty(false) {
    reset();
}

void SettingsManager::begin() {
    load();
}

void SettingsManager::reset() {
    _settings.magic = EEPROM_SETTINGS_MAGIC;
    _settings.brightness = DEFAULT_BRIGHTNESS;
    _settings.timezoneOffset = DEFAULT_TIMEZONE_OFFSET;
    strncpy(_settings.timezoneName, "Europe/Rome", sizeof(_settings.timezoneName) - 1);
    _settings.timezoneName[sizeof(_settings.timezoneName) - 1] = '\0';
    _settings.timeDisplayInterval = DEFAULT_TIME_DISPLAY_INTERVAL;
}

void SettingsManager::save() {
    _settings.magic = EEPROM_SETTINGS_MAGIC;
    EEPROM.put(EEPROM_SETTINGS_ADDR, _settings);
    EEPROM.commit();
    _dirty = false;
    Serial.println("Settings saved to EEPROM");
}

void SettingsManager::load() {
    ClockSettings temp;
    EEPROM.get(EEPROM_SETTINGS_ADDR, temp);
    
    if (temp.magic == EEPROM_SETTINGS_MAGIC_V1) {
        // Older layout: same leading fields, no display interval yet
        temp.magic = EEPROM_SETTINGS_MAGIC;
        temp.timeDisplayInterval = DEFAULT_TIME_DISPLAY_INTERVAL;
        _settings = temp;
        save();
        Serial.println("Settings migrated (time display interval added)");
    } else if (temp.magic == EEPROM_SETTINGS_MAGIC) {
        _settings = temp;
        if (_settings.timeDisplayInterval > MAX_TIME_DISPLAY_INTERVAL) {
            _settings.timeDisplayInterval = DEFAULT_TIME_DISPLAY_INTERVAL;
        }
    }
    if (temp.magic == EEPROM_SETTINGS_MAGIC) {
        Serial.print("Settings loaded - Brightness: ");
        Serial.print(_settings.brightness);
        Serial.print(", Timezone: ");
        Serial.print(_settings.timezoneName);
        Serial.print(" (");
        Serial.print(_settings.timezoneOffset);
        Serial.print("s), time display every ");
        Serial.print(_settings.timeDisplayInterval);
        Serial.println(" min");
    } else {
        Serial.println("No saved settings found, using defaults");
        reset();
        save();
    }
}

void SettingsManager::setBrightness(uint8_t brightness) {
    _settings.brightness = brightness & 0x0F;  // Clamp to 0-15
    _dirty = true;
}

void SettingsManager::setTimezoneOffset(int32_t offset) {
    _settings.timezoneOffset = offset;
    _dirty = true;
}

void SettingsManager::setTimeDisplayInterval(uint16_t minutes) {
    _settings.timeDisplayInterval = minutes > MAX_TIME_DISPLAY_INTERVAL ? MAX_TIME_DISPLAY_INTERVAL : minutes;
    _dirty = true;
}

void SettingsManager::setTimezoneName(const char* name) {
    strncpy(_settings.timezoneName, name, sizeof(_settings.timezoneName) - 1);
    _settings.timezoneName[sizeof(_settings.timezoneName) - 1] = '\0';
    _dirty = true;
}
