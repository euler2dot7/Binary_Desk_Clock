#ifndef TIME_STORE_H
#define TIME_STORE_H

#include <Arduino.h>
#include "Config.h"
#include "TimeStoreRing.h"

/**
 * TimeStore - keeps the last known clock time across reboots.
 *
 * Once the clock holds a real time (synced, set by hand, or restored) it is
 * saved every TIME_SAVE_INTERVAL_MS into a ring of raw flash sectors at the
 * start of the (unused) filesystem area. A USB upload does not touch that
 * area, so the time also survives re-flashing. Time spent powered off is
 * not known: the clock resumes from the last save and NTP corrects it once
 * the internet is reachable.
 */
class TimeStore {
public:
    TimeStore();

    /** Scan flash. Returns true and the saved time if one exists. */
    bool begin(uint8_t& hour, uint8_t& minute, uint8_t& second);
    bool save(uint8_t hour, uint8_t minute, uint8_t second);
    bool available() const { return _available; }

private:
    class EspFlash : public timestore::FlashIo {
    public:
        explicit EspFlash(uint32_t base) : _base(base) {}
        bool read(uint32_t offset, void* data, size_t len) override;
        bool write(uint32_t offset, const void* data, size_t len) override;
        bool eraseSector(uint32_t sectorIndex) override;
    private:
        uint32_t _base;
    };

    EspFlash _flash;
    timestore::Ring _ring;
    bool _available;
    bool _saving;
};

#endif // TIME_STORE_H
