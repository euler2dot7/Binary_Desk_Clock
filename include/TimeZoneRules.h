#ifndef TIME_ZONE_RULES_H
#define TIME_ZONE_RULES_H

/**
 * TimeZoneRules - UTC epoch -> local time with EU summer time.
 *
 * The settings store a fixed base offset (e.g. 3600 for Rome). For the
 * European zones (UTC+0, +1, +2) summer time is added automatically:
 * from 01:00 UTC on the last Sunday of March to 01:00 UTC on the last
 * Sunday of October.
 *
 * Header-only, no Arduino dependency: unit-tested on the host.
 */

#include <stdint.h>

namespace tzrules {

/** Days since 1970-01-01 for a proleptic Gregorian date (H. Hinnant's algorithm). */
inline int32_t daysFromCivil(int32_t y, uint32_t m, uint32_t d) {
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const uint32_t yoe = (uint32_t)(y - era * 400);
    const uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

/** Year of a UTC epoch (seconds since 1970). */
inline int32_t yearOf(uint32_t epoch) {
    int32_t z = (int32_t)(epoch / 86400) + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const uint32_t doe = (uint32_t)(z - era * 146097);
    const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const uint32_t mp = (5 * doy + 2) / 153;
    const uint32_t m = mp < 10 ? mp + 3 : mp - 9;
    return (int32_t)yoe + era * 400 + (m <= 2);
}

/** Epoch of 01:00 UTC on the last Sunday of the given month. */
inline uint32_t lastSundayOneUtc(int32_t year, uint32_t month) {
    int32_t lastDay = daysFromCivil(year, month + 1, 1) - 1;   // month <= 11 here
    int32_t weekday = (lastDay + 4) % 7;                        // 1970-01-01 was a Thursday; 0 = Sunday
    return (uint32_t)(lastDay - weekday) * 86400UL + 3600UL;
}

inline bool usesEuSummerTime(int32_t baseOffset) {
    return baseOffset == 0 || baseOffset == 3600 || baseOffset == 7200;
}

inline bool euSummerTime(uint32_t utcEpoch) {
    int32_t y = yearOf(utcEpoch);
    return utcEpoch >= lastSundayOneUtc(y, 3) && utcEpoch < lastSundayOneUtc(y, 10);
}

/** Offset in effect at utcEpoch for a configured base offset. */
inline int32_t effectiveOffset(int32_t baseOffset, uint32_t utcEpoch) {
    if (usesEuSummerTime(baseOffset) && euSummerTime(utcEpoch)) return baseOffset + 3600;
    return baseOffset;
}

/** Local seconds of day for a UTC epoch. */
inline uint32_t localSecondsOfDay(int32_t baseOffset, uint32_t utcEpoch) {
    int64_t local = (int64_t)utcEpoch + effectiveOffset(baseOffset, utcEpoch);
    int64_t sod = local % 86400;
    if (sod < 0) sod += 86400;
    return (uint32_t)sod;
}

} // namespace tzrules

#endif // TIME_ZONE_RULES_H
