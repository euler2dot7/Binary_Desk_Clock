#ifndef HTTP_UTILS_H
#define HTTP_UTILS_H

/**
 * HttpUtils - small, allocation-free helpers for URLs and HTTP headers.
 *
 * Header-only and free of Arduino dependencies so it can be unit-tested on
 * the host (see test/test_native).
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "TimeZoneRules.h"

namespace httputil {

enum { URL_HOST_LEN = 64, URL_PATH_LEN = 200 };

struct Url {
    bool https;
    char host[URL_HOST_LEN];
    uint16_t port;
    char path[URL_PATH_LEN];   // path + query, always starts with '/'
};

inline bool ieq(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

inline bool ieqn(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (!a[i] || !b[i]) return false;
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    }
    return b[n] == 0;
}

inline bool istartsWith(const char* s, const char* prefix) {
    while (*prefix) {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
        s++; prefix++;
    }
    return true;
}

inline void copyStr(char* dst, size_t dstLen, const char* src, size_t n) {
    if (dstLen == 0) return;
    if (n >= dstLen) n = dstLen - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

inline void copyStr(char* dst, size_t dstLen, const char* src) {
    copyStr(dst, dstLen, src, strlen(src));
}

inline void appendStr(char* dst, size_t dstLen, const char* src) {
    size_t used = strlen(dst);
    if (used + 1 >= dstLen) return;
    copyStr(dst + used, dstLen - used, src);
}

/** Parse an absolute http(s) URL. Returns false for anything else. */
inline bool parseUrl(const char* url, Url& out) {
    memset(&out, 0, sizeof(out));
    const char* p;
    if (istartsWith(url, "https://")) { out.https = true; p = url + 8; }
    else if (istartsWith(url, "http://")) { out.https = false; p = url + 7; }
    else return false;
    out.port = out.https ? 443 : 80;

    const char* hostEnd = p;
    while (*hostEnd && *hostEnd != ':' && *hostEnd != '/' && *hostEnd != '?' && *hostEnd != '#') hostEnd++;
    if (hostEnd == p) return false;
    copyStr(out.host, sizeof(out.host), p, hostEnd - p);

    p = hostEnd;
    if (*p == ':') {
        long port = strtol(p + 1, (char**)&p, 10);
        if (port <= 0 || port > 65535) return false;
        out.port = (uint16_t)port;
    }
    if (*p == '/' || *p == '?') {
        if (*p == '?') { out.path[0] = '/'; copyStr(out.path + 1, sizeof(out.path) - 1, p); }
        else copyStr(out.path, sizeof(out.path), p);
    } else {
        copyStr(out.path, sizeof(out.path), "/");
    }
    char* hash = strchr(out.path, '#');
    if (hash) *hash = 0;
    return true;
}

/** Lower-cased host part of an absolute URL, or empty string. */
inline bool hostFromUrl(const char* url, char* host, size_t hostLen) {
    Url u;
    if (!parseUrl(url, u)) { if (hostLen) host[0] = 0; return false; }
    copyStr(host, hostLen, u.host);
    for (char* c = host; *c; c++) *c = (char)tolower((unsigned char)*c);
    return true;
}

/** "scheme://host[:port]" of an absolute URL. */
inline void originOf(const Url& u, char* out, size_t outLen) {
    out[0] = 0;
    appendStr(out, outLen, u.https ? "https://" : "http://");
    appendStr(out, outLen, u.host);
    bool defaultPort = (u.https && u.port == 443) || (!u.https && u.port == 80);
    if (!defaultPort) {
        char buf[8];
        snprintf(buf, sizeof(buf), ":%u", (unsigned)u.port);
        appendStr(out, outLen, buf);
    }
}

/**
 * Resolve a (possibly relative) reference against an absolute base URL.
 * Handles absolute URLs, "//host/...", "/path", "?query" and "relative/path".
 */
inline void resolveUrl(const char* base, const char* ref, char* out, size_t outLen) {
    if (outLen == 0) return;
    out[0] = 0;
    if (istartsWith(ref, "http://") || istartsWith(ref, "https://")) { copyStr(out, outLen, ref); return; }
    Url b;
    if (!parseUrl(base, b)) { copyStr(out, outLen, ref); return; }
    if (!*ref) { copyStr(out, outLen, base); return; }

    if (ref[0] == '/' && ref[1] == '/') {
        appendStr(out, outLen, b.https ? "https:" : "http:");
        appendStr(out, outLen, ref);
        return;
    }
    originOf(b, out, outLen);
    if (ref[0] == '/') { appendStr(out, outLen, ref); return; }

    char path[URL_PATH_LEN];
    copyStr(path, sizeof(path), b.path);
    char* q = strchr(path, '?');
    if (q) *q = 0;
    if (ref[0] == '?') {
        appendStr(out, outLen, path);
        appendStr(out, outLen, ref);
        return;
    }
    char* slash = strrchr(path, '/');
    if (slash) slash[1] = 0; else copyStr(path, sizeof(path), "/");
    appendStr(out, outLen, path);
    appendStr(out, outLen, ref);
}

/** Find "HH:MM:SS" in an HTTP Date header value. Returns UTC seconds of day. */
inline bool parseHttpDate(const char* value, uint32_t& secondsOfDay) {
    for (const char* p = value; p[0] && p[1] && p[2] && p[3] && p[4] && p[5] && p[6] && p[7]; p++) {
        if (isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[1]) && p[2] == ':' &&
            isdigit((unsigned char)p[3]) && isdigit((unsigned char)p[4]) && p[5] == ':' &&
            isdigit((unsigned char)p[6]) && isdigit((unsigned char)p[7])) {
            int h = (p[0] - '0') * 10 + (p[1] - '0');
            int m = (p[3] - '0') * 10 + (p[4] - '0');
            int s = (p[6] - '0') * 10 + (p[7] - '0');
            if (h > 23 || m > 59 || s > 59) return false;
            secondsOfDay = (uint32_t)h * 3600 + (uint32_t)m * 60 + (uint32_t)s;
            return true;
        }
    }
    return false;
}

/**
 * Parse an IMF-fixdate HTTP Date ("Wed, 07 Oct 2026 08:12:34 GMT") into a
 * UTC epoch. Returns false for anything else.
 */
inline bool parseHttpDateEpoch(const char* value, uint32_t& epoch) {
    const char* p = strchr(value, ',');
    p = p ? p + 1 : value;
    while (*p == ' ') p++;
    char* end;
    long day = strtol(p, &end, 10);
    if (end == p || day < 1 || day > 31) return false;
    p = end;
    while (*p == ' ') p++;
    static const char* const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    int month = 0;
    for (int i = 0; i < 12; i++) {
        if (istartsWith(p, months[i])) { month = i + 1; break; }
    }
    if (!month) return false;
    p += 3;
    long year = strtol(p, &end, 10);
    if (end == p || year < 1970 || year > 2105) return false;
    uint32_t sod;
    if (!parseHttpDate(end, sod)) return false;
    epoch = (uint32_t)tzrules::daysFromCivil((int32_t)year, (uint32_t)month, (uint32_t)day) * 86400UL + sod;
    return true;
}

enum ProbeVerdict { PROBE_NO_REPLY, PROBE_ONLINE, PROBE_CAPTIVE };

/**
 * Classify the answer to an IP-only probe (GET http://1.1.1.1/ etc.).
 * The real servers redirect to themselves over HTTPS; a captive portal
 * redirects elsewhere or serves its own page inline.
 */
inline ProbeVerdict classifyProbe(int httpCode, const char* location, const char* probeHost) {
    if (httpCode <= 0) return PROBE_NO_REPLY;
    if (httpCode >= 300 && httpCode < 400 && location && location[0]) {
        char host[URL_HOST_LEN];
        if (!hostFromUrl(location, host, sizeof(host))) return PROBE_CAPTIVE;
        static const char* const good[] = { "1.1.1.1", "one.one.one.one", "8.8.8.8", "dns.google" };
        if (ieq(host, probeHost)) return PROBE_ONLINE;
        for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
            if (ieq(host, good[i])) return PROBE_ONLINE;
        }
        return PROBE_CAPTIVE;
    }
    return PROBE_CAPTIVE;
}

/** application/x-www-form-urlencoded encoding. Returns false if out is too small. */
inline bool urlEncodeAppend(char* out, size_t outLen, const char* in) {
    static const char hex[] = "0123456789ABCDEF";
    size_t used = strlen(out);
    for (const unsigned char* p = (const unsigned char*)in; *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            if (used + 2 > outLen) return false;
            out[used++] = (char)*p;
        } else if (*p == ' ') {
            if (used + 2 > outLen) return false;
            out[used++] = '+';
        } else {
            if (used + 4 > outLen) return false;
            out[used++] = '%';
            out[used++] = hex[*p >> 4];
            out[used++] = hex[*p & 0x0F];
        }
    }
    out[used] = 0;
    return true;
}

} // namespace httputil

#endif // HTTP_UTILS_H
