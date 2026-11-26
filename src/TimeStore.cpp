#include "TimeStore.h"
#include <flash_hal.h>

TimeStore::TimeStore()
    : _flash(FS_PHYS_ADDR),
      _ring(_flash, (FS_PHYS_SIZE >= TIME_STORE_SECTORS * timestore::SECTOR_SIZE) ? TIME_STORE_SECTORS : 0),
      _available(FS_PHYS_SIZE >= TIME_STORE_SECTORS * timestore::SECTOR_SIZE), _saving(false) {
}

bool TimeStore::begin(uint8_t& hour, uint8_t& minute, uint8_t& second) {
    if (!_available) {
        Serial.println(F("TimeStore: no free flash area (filesystem size too small), time not persisted"));
        return false;
    }
    timestore::Record r;
    unsigned long t0 = millis();
    bool found = _ring.begin(r);
    Serial.printf_P(PSTR("TimeStore: flash 0x%06X, %u sectors, scanned in %lu ms\n"),
                    (unsigned)FS_PHYS_ADDR, (unsigned)TIME_STORE_SECTORS, millis() - t0);
    if (!found) {
        Serial.println(F("TimeStore: no saved time"));
        return false;
    }
    hour = r.hour();
    minute = r.minute();
    second = r.second();
    Serial.printf_P(PSTR("TimeStore: saved time %02u:%02u:%02u (record #%lu)\n"),
                    hour, minute, second, (unsigned long)r.seq);
    return true;
}

bool TimeStore::save(uint8_t hour, uint8_t minute, uint8_t second) {
    if (!_available) return false;
    bool first = !_saving;
    _saving = true;
    bool ok = _ring.save(hour, minute, second);
#ifdef TIMESTORE_DEBUG
    Serial.printf_P(PSTR("[TS] save %02u:%02u:%02u at %lu ms\n"), hour, minute, second, millis());
#endif
    if (!ok) {
        Serial.println(F("TimeStore: flash write failed"));
    } else if (first) {
        Serial.printf_P(PSTR("TimeStore: saving every %u s from now (sector %lu slot %lu)\n"),
                        (unsigned)(TIME_SAVE_INTERVAL_MS / 1000), (unsigned long)_ring.sector(),
                        (unsigned long)_ring.slot());
    }
    return ok;
}

bool TimeStore::EspFlash::read(uint32_t offset, void* data, size_t len) {
    return ESP.flashRead(_base + offset, (uint32_t*)data, len);
}

bool TimeStore::EspFlash::write(uint32_t offset, const void* data, size_t len) {
    return ESP.flashWrite(_base + offset, (const uint32_t*)data, len);
}

bool TimeStore::EspFlash::eraseSector(uint32_t sectorIndex) {
    return ESP.flashEraseSector(_base / timestore::SECTOR_SIZE + sectorIndex);
}
