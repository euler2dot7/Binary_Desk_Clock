#ifndef COUNTDOWN_TIMER_H
#define COUNTDOWN_TIMER_H

#include <stdint.h>
#include <ctype.h>

/**
 * CountdownTimer - a single countdown, set from serial or the web page.
 *
 * Arduino-free (the caller passes millis()) so it is unit-tested natively.
 * Wrap-safe: only differences of millis() values are used.
 */

// Longest accepted timer: 23:59:59
#define COUNTDOWN_MAX_SECONDS 86399UL

class CountdownTimer {
public:
    explicit CountdownTimer(uint32_t ringMs = 30000UL)
        : _running(false), _ringing(false), _start(0), _durationMs(0),
          _ringStart(0), _ringMs(ringMs) {}

    // Start (or restart) the countdown. Returns false for 0 or too long.
    bool start(uint32_t seconds, uint32_t nowMs) {
        if (seconds == 0 || seconds > COUNTDOWN_MAX_SECONDS) return false;
        _start = nowMs;
        _durationMs = seconds * 1000UL;
        _running = true;
        _ringing = false;
        return true;
    }

    // Stops the countdown and silences the alarm animation
    void cancel() { _running = false; _ringing = false; }
    bool isRunning() const { return _running; }
    uint32_t durationSeconds() const { return _durationMs / 1000UL; }

    // Whole seconds left, rounded up (shows 1 until it really ends)
    uint32_t remainingSeconds(uint32_t nowMs) const {
        if (!_running) return 0;
        uint32_t elapsed = nowMs - _start;
        if (elapsed >= _durationMs) return 0;
        return (_durationMs - elapsed + 999UL) / 1000UL;
    }

    // Fraction left scaled to 0..scale (for a progress bar)
    uint32_t remainingScaled(uint32_t nowMs, uint32_t scale) const {
        if (!_running || _durationMs == 0) return 0;
        uint32_t elapsed = nowMs - _start;
        if (elapsed >= _durationMs) return 0;
        uint64_t left = _durationMs - elapsed;
        return (uint32_t)((left * scale + _durationMs - 1) / _durationMs);
    }

    // True exactly once, when the countdown reaches zero (then it stops)
    bool poll(uint32_t nowMs) {
        if (!_running) return false;
        if (nowMs - _start >= _durationMs) {
            _running = false;
            _ringing = true;
            _ringStart = nowMs;
            return true;
        }
        return false;
    }

    // The alarm animation runs for ringMs after the countdown ends
    bool isRinging(uint32_t nowMs) {
        if (_ringing && nowMs - _ringStart >= _ringMs) _ringing = false;
        return _ringing;
    }
    uint32_t ringElapsedMs(uint32_t nowMs) const { return nowMs - _ringStart; }

    /**
     * Parse a duration: "90" (seconds), "5m", "1h30m", "90s", "MM:SS" or "HH:MM:SS".
     * Returns false on bad syntax, zero, or more than COUNTDOWN_MAX_SECONDS.
     */
    static bool parseDuration(const char* text, uint32_t& seconds) {
        if (text == nullptr) return false;
        while (*text == ' ') text++;
        if (*text == '\0') return false;

        uint32_t total = 0;
        bool hasColon = false;
        for (const char* p = text; *p; p++) if (*p == ':') hasColon = true;

        if (hasColon) {
            // MM:SS or HH:MM:SS, each part 1-2 digits
            uint32_t parts[3];
            int n = 0;
            const char* p = text;
            while (true) {
                if (n == 3 || !isdigit((unsigned char)*p)) return false;
                uint32_t v = 0;
                int digits = 0;
                while (isdigit((unsigned char)*p)) {
                    v = v * 10 + (uint32_t)(*p - '0');
                    if (++digits > 2) return false;
                    p++;
                }
                parts[n++] = v;
                if (*p == ':') { p++; continue; }
                while (*p == ' ') p++;
                if (*p != '\0') return false;
                break;
            }
            if (n < 2) return false;
            uint32_t h = 0, m, s;
            if (n == 3) { h = parts[0]; m = parts[1]; s = parts[2]; }
            else        { m = parts[0]; s = parts[1]; }
            if (s > 59 || (n == 3 && m > 59)) return false;
            if (n == 2 && m > 99) return false;
            total = h * 3600 + m * 60 + s;
        } else {
            // Number groups with optional h/m/s units; a bare number is seconds
            const char* p = text;
            int lastUnitRank = 4;   // units must go h -> m -> s
            bool any = false;
            while (*p) {
                if (!isdigit((unsigned char)*p)) return false;
                uint32_t v = 0;
                int digits = 0;
                while (isdigit((unsigned char)*p)) {
                    v = v * 10 + (uint32_t)(*p - '0');
                    if (++digits > 5) return false;
                    p++;
                }
                char u = (char)tolower((unsigned char)*p);
                int rank;
                uint32_t mult;
                if (u == 'h')      { rank = 3; mult = 3600; p++; }
                else if (u == 'm') { rank = 2; mult = 60;   p++; }
                else if (u == 's') { rank = 1; mult = 1;    p++; }
                else if (u == '\0' || u == ' ') { rank = 1; mult = 1; }
                else return false;
                if (rank >= lastUnitRank) return false;
                lastUnitRank = rank;
                total += v * mult;
                any = true;
                while (*p == ' ') p++;
            }
            if (!any) return false;
        }
        if (total == 0 || total > COUNTDOWN_MAX_SECONDS) return false;
        seconds = total;
        return true;
    }

    /**
     * Parse a time of day "HH:MM" or "HH:MM:SS" into seconds since midnight.
     */
    static bool parseClockTime(const char* text, uint32_t& secOfDay) {
        if (text == nullptr) return false;
        while (*text == ' ') text++;
        uint32_t parts[3] = {0, 0, 0};
        int n = 0;
        const char* p = text;
        while (true) {
            if (n == 3 || !isdigit((unsigned char)*p)) return false;
            uint32_t v = 0;
            int digits = 0;
            while (isdigit((unsigned char)*p)) {
                v = v * 10 + (uint32_t)(*p - '0');
                if (++digits > 2) return false;
                p++;
            }
            parts[n++] = v;
            if (*p == ':') { p++; continue; }
            while (*p == ' ') p++;
            if (*p != '\0') return false;
            break;
        }
        if (n < 2 || parts[0] > 23 || parts[1] > 59 || parts[2] > 59) return false;
        secOfDay = parts[0] * 3600 + parts[1] * 60 + parts[2];
        return true;
    }

    // Seconds from `nowSec` until the next `targetSec` (both seconds of day).
    // Returns 0 when they are equal (that time is now).
    static uint32_t secondsUntil(uint32_t nowSec, uint32_t targetSec) {
        return (targetSec + 86400UL - nowSec % 86400UL) % 86400UL;
    }

private:
    bool _running;
    bool _ringing;
    uint32_t _start;
    uint32_t _durationMs;
    uint32_t _ringStart;
    uint32_t _ringMs;
};

#endif // COUNTDOWN_TIMER_H
