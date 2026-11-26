#ifndef TIME_STORE_RING_H
#define TIME_STORE_RING_H

/**
 * TimeStoreRing - wear-levelled log of the clock time in raw flash.
 *
 * Saving every few seconds would wear out the EEPROM sector (flash, ~100k
 * erase cycles) within days. Instead 8-byte records are appended to a ring
 * of sectors: flash bits can be programmed 1 -> 0 without an erase, so a
 * sector is only erased when the ring enters it again (once per 512 saves).
 * With 16 sectors and a save every 5 s that is ~2 erases per sector per day.
 *
 * On boot the valid record with the highest sequence number wins. A record
 * torn by a power cut (or leftover data in the area) fails its 15-bit check
 * and is skipped.
 *
 * Header-only, no Arduino dependency: the flash is reached through
 * FlashIo so the ring is unit-tested on the host with a RAM fake.
 */

#include <stdint.h>
#include <stddef.h>

namespace timestore {

enum : uint32_t { SECTOR_SIZE = 4096, RECORD_SIZE = 8, SLOTS = SECTOR_SIZE / RECORD_SIZE };

/** seq + packed word: bits 0..16 = hour<<12 | minute<<6 | second, bits 17..31 = check. */
struct Record {
    uint32_t seq;
    uint32_t packed;

    uint8_t hour() const   { return (uint8_t)((packed >> 12) & 0x1F); }
    uint8_t minute() const { return (uint8_t)((packed >> 6) & 0x3F); }
    uint8_t second() const { return (uint8_t)(packed & 0x3F); }
};
static_assert(sizeof(Record) == RECORD_SIZE, "record must stay 8 bytes");

/** Raw flash access; addresses are relative to the ring start, 4-byte aligned. */
class FlashIo {
public:
    virtual ~FlashIo() {}
    virtual bool read(uint32_t offset, void* data, size_t len) = 0;
    virtual bool write(uint32_t offset, const void* data, size_t len) = 0;
    virtual bool eraseSector(uint32_t sectorIndex) = 0;
};

/** 15-bit check over seq and the time bits (FNV-1a, folded). */
inline uint32_t checkBits(uint32_t seq, uint32_t time17) {
    uint32_t h = 2166136261UL;
    for (int i = 0; i < 4; i++) { h ^= (seq >> (8 * i)) & 0xFF; h *= 16777619UL; }
    for (int i = 0; i < 3; i++) { h ^= (time17 >> (8 * i)) & 0xFF; h *= 16777619UL; }
    return (h ^ (h >> 15) ^ (h >> 30)) & 0x7FFF;
}

inline Record makeRecord(uint32_t seq, uint8_t hour, uint8_t minute, uint8_t second) {
    uint32_t t = ((uint32_t)hour << 12) | ((uint32_t)minute << 6) | second;
    Record r;
    r.seq = seq;
    r.packed = t | (checkBits(seq, t) << 17);
    return r;
}

inline bool isValid(const Record& r) {
    return r.seq != 0xFFFFFFFFUL && r.hour() < 24 && r.minute() < 60 && r.second() < 60 &&
           (r.packed >> 17) == checkBits(r.seq, r.packed & 0x1FFFF);
}

inline bool isBlank(const Record& r) {
    const uint8_t* p = (const uint8_t*)&r;
    for (size_t i = 0; i < sizeof(r); i++) if (p[i] != 0xFF) return false;
    return true;
}

class Ring {
public:
    Ring(FlashIo& io, uint32_t sectors) : _io(io), _sectors(sectors) { reset(); }

    /** Scan the ring. Returns true and fills `latest` if a saved time exists. */
    bool begin(Record& latest) {
        reset();
        bool found = false;
        uint32_t bestSector = 0, bestSlot = 0;
        for (uint32_t s = 0; s < _sectors; s++) {
            for (uint32_t i = 0; i < SLOTS; i++) {
                Record r;
                if (!readSlot(s, i, r) || !isValid(r)) continue;
                if (!found || r.seq > latest.seq) {
                    latest = r;
                    bestSector = s;
                    bestSlot = i;
                    found = true;
                }
            }
        }
        if (!found) return false;

        _seq = latest.seq + 1;
        // Continue in the same sector at the first blank slot after the newest record
        for (uint32_t i = bestSlot + 1; i < SLOTS; i++) {
            Record r;
            if (readSlot(bestSector, i, r) && isBlank(r)) {
                _sector = bestSector;
                _slot = i;
                return true;
            }
        }
        _sector = (bestSector + 1) % _sectors;
        _slot = 0;
        return true;
    }

    /** Append one record; erases a sector when the ring enters it. */
    bool save(uint8_t hour, uint8_t minute, uint8_t second) {
        if (_sectors == 0) return false;
        if (_slot == 0 && !_io.eraseSector(_sector)) return false;
        Record r = makeRecord(_seq, hour, minute, second);
        bool ok = _io.write(offsetOf(_sector, _slot), &r, sizeof(r));
        // Advance even on failure so a bad slot is not retried forever
        _seq++;
        if (++_slot >= SLOTS) {
            _slot = 0;
            _sector = (_sector + 1) % _sectors;
        }
        return ok;
    }

    uint32_t sector() const { return _sector; }
    uint32_t slot() const { return _slot; }
    uint32_t nextSeq() const { return _seq; }

private:
    FlashIo& _io;
    uint32_t _sectors;
    uint32_t _sector;
    uint32_t _slot;
    uint32_t _seq;

    void reset() { _sector = 0; _slot = 0; _seq = 0; }

    static uint32_t offsetOf(uint32_t sector, uint32_t slot) {
        return sector * SECTOR_SIZE + slot * RECORD_SIZE;
    }

    bool readSlot(uint32_t sector, uint32_t slot, Record& r) {
        return _io.read(offsetOf(sector, slot), &r, sizeof(r));
    }
};

} // namespace timestore

#endif // TIME_STORE_RING_H
