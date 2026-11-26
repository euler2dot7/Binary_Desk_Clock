/**
 * Host-side tests for the Arduino-free parts of the connectivity feature:
 * the streaming portal form parser and the HTTP/URL helpers.
 *
 *   ~/.platformio/penv/bin/pio test -e native
 */
#include <unity.h>
#include <string.h>
#include <string>

#include "PortalFormParser.h"
#include "HttpUtils.h"
#include "portal_page.h"
#include "TimeZoneRules.h"
#include "TimeStoreRing.h"
#include "CountdownTimer.h"

using namespace portal;
using namespace httputil;

void setUp() {}
void tearDown() {}

static void feedInChunks(FormParser& p, const char* html, size_t chunk) {
    size_t len = strlen(html);
    for (size_t off = 0; off < len; off += chunk) {
        size_t n = (off + chunk <= len) ? chunk : len - off;
        p.feed(html + off, n);
    }
    p.finish();
}

static bool bodyHas(const char* body, const char* needle) {
    return strstr(body, needle) != nullptr;
}

// ---------------------------------------------------------------------------
// Stage 1: the guest portal page of the fixture
// ---------------------------------------------------------------------------
void test_portal_page_form_is_found_when_streamed() {
    FormParser p;
    feedInChunks(p, PORTAL_PAGE_HTML, 64);

    TEST_ASSERT_TRUE(p.hasForm());
    const Form& f = p.form();
    TEST_ASSERT_TRUE(f.post);
    TEST_ASSERT_EQUAL_STRING("?zone=lan&redirurl=http://neverssl.com/&language=en", f.action);
    TEST_ASSERT_EQUAL(5, f.count);   // emailAddress, code, termsOfUse, connecter, connect
    TEST_ASSERT_NOT_NULL(f.find("emailAddress"));
    TEST_ASSERT_NOT_NULL(f.find("code"));
    TEST_ASSERT_EQUAL_STRING("checkbox", f.find("termsOfUse")->type);
    TEST_ASSERT_EQUAL_STRING("termsOfUSe", f.find("termsOfUse")->value);
    TEST_ASSERT_EQUAL_STRING("hidden", f.find("connect")->type);
    TEST_ASSERT_EQUAL_STRING("true", f.find("connect")->value);
    TEST_ASSERT_FALSE(p.isSecondStage());
}

void test_portal_page_body_after_fill() {
    FormParser p;
    feedInChunks(p, PORTAL_PAGE_HTML, 1);   // worst case: one byte at a time
    p.fill("abcdefgh@ijklmn.com", "guestpass123");

    char body[512];
    TEST_ASSERT_TRUE(p.buildBody(body, sizeof(body)));
    TEST_ASSERT_TRUE(bodyHas(body, "emailAddress=abcdefgh%40ijklmn.com"));
    TEST_ASSERT_TRUE(bodyHas(body, "code=guestpass123"));
    TEST_ASSERT_TRUE(bodyHas(body, "termsOfUse=termsOfUSe"));
    TEST_ASSERT_TRUE(bodyHas(body, "connect=true"));
    TEST_ASSERT_FALSE(bodyHas(body, "connecter"));   // submit button dropped
}

void test_action_resolves_against_portal_url() {
    char out[ACTION_LEN];
    resolveUrl("https://portal.example.net:8003/index.php?zone=lan&redirurl=http%3A%2F%2F1.1.1.1%2F",
               "?zone=lan&redirurl=http://1.1.1.1/&language=en", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("https://portal.example.net:8003/index.php?zone=lan&redirurl=http://1.1.1.1/&language=en", out);

    resolveUrl("https://portal.example.net:8003/index.php?zone=lan", "index.php?zone=lan", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("https://portal.example.net:8003/index.php?zone=lan", out);

    resolveUrl("https://portal.example.net:8003/a/b.php", "/c.php", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("https://portal.example.net:8003/c.php", out);

    resolveUrl("http://x.example/", "https://other.example/p", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("https://other.example/p", out);

    resolveUrl("http://x.example/a/", "", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("http://x.example/a/", out);
}

// ---------------------------------------------------------------------------
// Stage 2: pfSense's own "accept" form, as observed live on 2026-09-21
// ---------------------------------------------------------------------------
static const char STAGE2_HTML[] =
    "<html><body>"
    "<form method=\"post\" action=\"index.php?zone=lan\">"
    "<input name=\"auth_user\" type=\"text\" value=\"served@example.com\">"
    "<input name=\"auth_pass\" type=\"text\" value=\"served@example.com\">"
    "<input name=\"zone\" type=\"hidden\" value=\"lan\">"
    "<input name=\"redirurl\" type=\"hidden\" value=\"https://www.example.com/\">"
    "<input name=\"accept\" type=\"submit\" value=\"Continue\">"
    "</form></body></html>";

void test_stage2_form_keeps_accept_and_hidden_fields() {
    FormParser p;
    feedInChunks(p, STAGE2_HTML, 7);
    TEST_ASSERT_TRUE(p.hasForm());
    TEST_ASSERT_TRUE(p.isSecondStage());
    p.fill("abcdefgh@ijklmn.com", "guestpass123");

    char body[512];
    TEST_ASSERT_TRUE(p.buildBody(body, sizeof(body)));
    TEST_ASSERT_TRUE(bodyHas(body, "auth_user=abcdefgh%40ijklmn.com"));
    TEST_ASSERT_TRUE(bodyHas(body, "zone=lan"));
    TEST_ASSERT_TRUE(bodyHas(body, "redirurl=https%3A%2F%2Fwww.example.com%2F"));
    TEST_ASSERT_TRUE(bodyHas(body, "accept=Continue"));

    char out[ACTION_LEN];
    resolveUrl("https://portal.example.net:8003/index.php?zone=lan&redirurl=x", p.form().action, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("https://portal.example.net:8003/index.php?zone=lan", out);
}

// ---------------------------------------------------------------------------
// Portal v2 (Oct 2026): terms checkbox + hidden connect=true, no credentials
// ---------------------------------------------------------------------------
static const char PORTAL_V2_HTML[] =
    "<!DOCTYPE html><html lang=\"en\"><body><!-- terms -->"
    "<form id=\"enregistrement\" method='post' action=\"?zone=lan&redirurl=https://www.example.com/&language=en\">"
    "<div class=\"checkbox\"><input type=\"checkbox\" name=\"termsOfUse\" id=\"termsOfUse\" value=\"termsOfUSe\">"
    "<label for=\"termsOfUse\">I accept the Terms of use</label></div>"
    "<input type=\"submit\" class=\"btn btn-signin right\" name=\"connecter\" value=\"Connect\">"
    "<input type=\"hidden\" name=\"connect\" value=\"true\">"
    "</form></body></html>";

void test_portal_v2_terms_only() {
    FormParser p;
    feedInChunks(p, PORTAL_V2_HTML, 5);
    TEST_ASSERT_TRUE(p.hasForm());
    TEST_ASSERT_FALSE(p.isSecondStage());
    p.fill("abcdefgh@ijklmn.com", "");   // no password configured

    char body[256];
    TEST_ASSERT_TRUE(p.buildBody(body, sizeof(body)));
    TEST_ASSERT_EQUAL_STRING("termsOfUse=termsOfUSe&connect=true", body);
}

void test_empty_password_keeps_served_value() {
    FormParser p;
    const char html[] = "<form method=post><input type=password name=pw value=served>"
                        "<input type=radio name=r><input type=hidden name=h value=1></form>";
    feedInChunks(p, html, 3);
    p.fill("x@y.com", "");
    char body[128];
    TEST_ASSERT_TRUE(p.buildBody(body, sizeof(body)));
    TEST_ASSERT_EQUAL_STRING("pw=served&r=on&h=1", body);
}

void test_largest_form_wins_and_entities_decode() {
    const char* html =
        "<!-- <form action='commented-out'> -->"
        "<!DOCTYPE html><form action='/search'><input name='q'></form>"
        "<FORM Method=POST Action=\"?a=1&amp;b=2\">"
        "<input type='text' name='username' value=''/>"
        "<input type=password name=pw>"
        "<input type=\"hidden\" name=\"tok\" value=\"x&quot;y\">"
        "</FORM>";
    FormParser p;
    p.feed(html, strlen(html));
    p.finish();
    TEST_ASSERT_TRUE(p.hasForm());
    TEST_ASSERT_EQUAL_STRING("?a=1&b=2", p.form().action);
    TEST_ASSERT_TRUE(p.form().post);
    TEST_ASSERT_EQUAL(3, p.form().count);
    TEST_ASSERT_EQUAL_STRING("x\"y", p.form().find("tok")->value);

    p.fill("me@x.com", "secret");
    TEST_ASSERT_EQUAL_STRING("me@x.com", p.form().find("username")->value);
    TEST_ASSERT_EQUAL_STRING("secret", p.form().find("pw")->value);
}

// ---------------------------------------------------------------------------
// Probe classification and Date header
// ---------------------------------------------------------------------------
void test_probe_classification() {
    TEST_ASSERT_EQUAL(PROBE_CAPTIVE, classifyProbe(302,
        "https://portal.example.net:8003/index.php?zone=lan&redirurl=http%3A%2F%2F1.1.1.1%2F", "1.1.1.1"));
    TEST_ASSERT_EQUAL(PROBE_ONLINE, classifyProbe(301, "https://1.1.1.1/", "1.1.1.1"));
    TEST_ASSERT_EQUAL(PROBE_ONLINE, classifyProbe(302, "https://dns.google/", "8.8.8.8"));
    TEST_ASSERT_EQUAL(PROBE_CAPTIVE, classifyProbe(200, "", "1.1.1.1"));      // portal page served inline
    TEST_ASSERT_EQUAL(PROBE_CAPTIVE, classifyProbe(302, "http://10.0.0.1/login", "1.1.1.1"));
    TEST_ASSERT_EQUAL(PROBE_NO_REPLY, classifyProbe(0, "", "1.1.1.1"));
}

void test_http_date_parses_seconds_of_day() {
    uint32_t secs = 0;
    TEST_ASSERT_TRUE(parseHttpDate("Mon, 21 Sep 2026 09:03:52 GMT", secs));
    TEST_ASSERT_EQUAL_UINT32(9 * 3600 + 3 * 60 + 52, secs);
    TEST_ASSERT_TRUE(parseHttpDate("Thu, 01 Jan 1970 23:59:59 GMT", secs));
    TEST_ASSERT_EQUAL_UINT32(86399, secs);
    TEST_ASSERT_FALSE(parseHttpDate("no time here", secs));
    TEST_ASSERT_FALSE(parseHttpDate("Mon, 21 Sep 2026 25:03:52 GMT", secs));
}

void test_parse_url() {
    Url u;
    TEST_ASSERT_TRUE(parseUrl("https://portal.example.net:8003/index.php?zone=lan", u));
    TEST_ASSERT_TRUE(u.https);
    TEST_ASSERT_EQUAL_STRING("portal.example.net", u.host);
    TEST_ASSERT_EQUAL(8003, u.port);
    TEST_ASSERT_EQUAL_STRING("/index.php?zone=lan", u.path);

    TEST_ASSERT_TRUE(parseUrl("http://1.1.1.1", u));
    TEST_ASSERT_FALSE(u.https);
    TEST_ASSERT_EQUAL(80, u.port);
    TEST_ASSERT_EQUAL_STRING("/", u.path);

    TEST_ASSERT_FALSE(parseUrl("ftp://x/", u));

    char origin[96];
    parseUrl("https://portal.example.net:8003/x", u);
    originOf(u, origin, sizeof(origin));
    TEST_ASSERT_EQUAL_STRING("https://portal.example.net:8003", origin);
}

void test_http_date_epoch() {
    uint32_t e;
    TEST_ASSERT_TRUE(parseHttpDateEpoch("Wed, 07 Oct 2026 08:12:34 GMT", e));
    TEST_ASSERT_EQUAL_UINT32(1791360754UL, e);
    TEST_ASSERT_TRUE(parseHttpDateEpoch("Thu, 01 Jan 1970 00:00:01 GMT", e));
    TEST_ASSERT_EQUAL_UINT32(1UL, e);
    TEST_ASSERT_FALSE(parseHttpDateEpoch("garbage", e));
}

void test_eu_summer_time() {
    using namespace tzrules;
    // 2026: summer time 29 Mar 01:00 UTC .. 25 Oct 01:00 UTC
    TEST_ASSERT_EQUAL_UINT32(1774746000UL, lastSundayOneUtc(2026, 3));
    TEST_ASSERT_EQUAL_UINT32(1792890000UL, lastSundayOneUtc(2026, 10));
    TEST_ASSERT_EQUAL(7200, effectiveOffset(3600, 1791360754UL));          // 7 Oct 2026: CEST
    TEST_ASSERT_EQUAL(3600, effectiveOffset(3600, 1792890000UL));          // 25 Oct 01:00 UTC: CET
    TEST_ASSERT_EQUAL(7200, effectiveOffset(3600, 1792890000UL - 1));
    TEST_ASSERT_EQUAL(3600, effectiveOffset(3600, 1774746000UL - 1));
    TEST_ASSERT_EQUAL(32400, effectiveOffset(32400, 1791360754UL));        // Tokyo: no DST
    // 08:12:34 UTC on 7 Oct 2026 -> 10:12:34 in Rome
    TEST_ASSERT_EQUAL_UINT32(10 * 3600 + 12 * 60 + 34, localSecondsOfDay(3600, 1791360754UL));
    // 23:30 UTC 31 Dec -> 00:30 next day in Rome (winter)
    TEST_ASSERT_EQUAL_UINT32(30 * 60, localSecondsOfDay(3600, 1798759800UL));
}

// ---------------------------------------------------------------------------
// TimeStoreRing on a RAM fake that behaves like NOR flash (writes clear bits)
// ---------------------------------------------------------------------------
struct FakeFlash : timestore::FlashIo {
    enum { SECTORS = 3 };
    uint8_t mem[SECTORS * timestore::SECTOR_SIZE];
    unsigned erases[SECTORS];
    FakeFlash() { memset(mem, 0xFF, sizeof(mem)); memset(erases, 0, sizeof(erases)); }
    bool read(uint32_t off, void* d, size_t n) override { memcpy(d, mem + off, n); return true; }
    bool write(uint32_t off, const void* d, size_t n) override {
        for (size_t i = 0; i < n; i++) mem[off + i] &= ((const uint8_t*)d)[i];
        return true;
    }
    bool eraseSector(uint32_t s) override {
        memset(mem + s * timestore::SECTOR_SIZE, 0xFF, timestore::SECTOR_SIZE);
        erases[s]++;
        return true;
    }
};

void test_time_store_empty_then_restore() {
    FakeFlash f;
    timestore::Record r;
    {
        timestore::Ring ring(f, FakeFlash::SECTORS);
        TEST_ASSERT_FALSE(ring.begin(r));
        TEST_ASSERT_TRUE(ring.save(11, 35, 0));
        TEST_ASSERT_TRUE(ring.save(11, 35, 5));
    }
    timestore::Ring ring(f, FakeFlash::SECTORS);   // "reboot"
    TEST_ASSERT_TRUE(ring.begin(r));
    TEST_ASSERT_EQUAL(11, r.hour());
    TEST_ASSERT_EQUAL(35, r.minute());
    TEST_ASSERT_EQUAL(5, r.second());
    TEST_ASSERT_EQUAL_UINT32(2, ring.slot());       // continues after the newest record
    TEST_ASSERT_EQUAL_UINT32(1, f.erases[0]);
}

void test_time_store_wraps_and_levels_wear() {
    FakeFlash f;
    timestore::Ring ring(f, FakeFlash::SECTORS);
    timestore::Record r;
    ring.begin(r);
    const uint32_t total = 3 * timestore::SLOTS * 4 + 7;   // around the ring 4 times
    for (uint32_t i = 0; i < total; i++) {
        uint32_t t = i * 5 % 86400;
        ring.save(t / 3600, (t / 60) % 60, t % 60);
    }
    for (int s = 0; s < FakeFlash::SECTORS; s++) TEST_ASSERT_TRUE(f.erases[s] >= 4 && f.erases[s] <= 5);

    timestore::Ring again(f, FakeFlash::SECTORS);
    TEST_ASSERT_TRUE(again.begin(r));
    uint32_t t = (total - 1) * 5 % 86400;
    TEST_ASSERT_EQUAL_UINT32(total - 1, r.seq);
    TEST_ASSERT_EQUAL(t / 3600, r.hour());
    TEST_ASSERT_EQUAL((t / 60) % 60, r.minute());
    TEST_ASSERT_EQUAL(t % 60, r.second());
}

void test_time_store_skips_torn_record() {
    FakeFlash f;
    timestore::Record r;
    {
        timestore::Ring ring(f, FakeFlash::SECTORS);
        ring.begin(r);
        ring.save(8, 0, 0);
        ring.save(8, 0, 5);
    }
    // Power cut while writing the third record: only half of it reached flash
    uint8_t torn[4] = { 0x02, 0x00, 0x00, 0x00 };
    f.write(2 * timestore::RECORD_SIZE, torn, sizeof(torn));

    timestore::Ring ring(f, FakeFlash::SECTORS);
    TEST_ASSERT_TRUE(ring.begin(r));
    TEST_ASSERT_EQUAL(5, r.second());                 // last complete record
    TEST_ASSERT_EQUAL_UINT32(3, ring.slot());       // torn slot is not reused
    TEST_ASSERT_TRUE(ring.save(8, 0, 10));
    timestore::Ring again(f, FakeFlash::SECTORS);
    TEST_ASSERT_TRUE(again.begin(r));
    TEST_ASSERT_EQUAL(10, r.second());
}

static uint32_t dur(const char* t) {
    uint32_t s = 0;
    return CountdownTimer::parseDuration(t, s) ? s : 0;
}

void test_timer_parse_duration() {
    TEST_ASSERT_EQUAL_UINT32(90, dur("90"));
    TEST_ASSERT_EQUAL_UINT32(90, dur("90s"));
    TEST_ASSERT_EQUAL_UINT32(300, dur("5m"));
    TEST_ASSERT_EQUAL_UINT32(300, dur("5M"));
    TEST_ASSERT_EQUAL_UINT32(5400, dur("1h30m"));
    TEST_ASSERT_EQUAL_UINT32(5410, dur("1h 30m 10s"));
    TEST_ASSERT_EQUAL_UINT32(330, dur("5:30"));
    TEST_ASSERT_EQUAL_UINT32(3661, dur("1:01:01"));
    TEST_ASSERT_EQUAL_UINT32(86399, dur("23:59:59"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("0"));
    TEST_ASSERT_EQUAL_UINT32(0, dur(""));
    TEST_ASSERT_EQUAL_UINT32(0, dur("24h"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("5x"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("5m1h"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("5:60"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("1:2:3:4"));
    TEST_ASSERT_EQUAL_UINT32(0, dur("-5"));
}

void test_timer_counts_down_rings_and_wraps() {
    CountdownTimer t(30000);
    uint32_t start = 0xFFFFF000UL;   // millis() wraps during the countdown
    TEST_ASSERT_TRUE(t.start(10, start));
    TEST_ASSERT_EQUAL_UINT32(10, t.remainingSeconds(start));
    TEST_ASSERT_EQUAL_UINT32(8, t.remainingScaled(start, 8));
    TEST_ASSERT_EQUAL_UINT32(5, t.remainingSeconds(start + 5000));
    TEST_ASSERT_EQUAL_UINT32(1, t.remainingSeconds(start + 9001));
    TEST_ASSERT_FALSE(t.poll(start + 9999));
    TEST_ASSERT_TRUE(t.poll(start + 10000));
    TEST_ASSERT_FALSE(t.poll(start + 10001));       // fires once
    TEST_ASSERT_FALSE(t.isRunning());
    TEST_ASSERT_TRUE(t.isRinging(start + 20000));
    TEST_ASSERT_FALSE(t.isRinging(start + 40000));  // 30 s later it stops

    TEST_ASSERT_TRUE(t.start(5, 0));
    TEST_ASSERT_TRUE(t.poll(5000));
    t.cancel();                                     // cancel silences the alarm
    TEST_ASSERT_FALSE(t.isRinging(6000));
    TEST_ASSERT_FALSE(t.start(0, 0));
}

void test_timer_alarm_at_clock_time() {
    uint32_t t = 0;
    TEST_ASSERT_TRUE(CountdownTimer::parseClockTime("07:30", t));
    TEST_ASSERT_EQUAL_UINT32(27000, t);
    TEST_ASSERT_TRUE(CountdownTimer::parseClockTime("23:59:59", t));
    TEST_ASSERT_EQUAL_UINT32(86399, t);
    TEST_ASSERT_FALSE(CountdownTimer::parseClockTime("24:00", t));
    TEST_ASSERT_FALSE(CountdownTimer::parseClockTime("7", t));
    TEST_ASSERT_FALSE(CountdownTimer::parseClockTime("07:60", t));
    // later today, and tomorrow when the time has already passed
    TEST_ASSERT_EQUAL_UINT32(3600, CountdownTimer::secondsUntil(6 * 3600 + 1800, 27000));
    TEST_ASSERT_EQUAL_UINT32(86400 - 3600, CountdownTimer::secondsUntil(8 * 3600 + 1800, 27000));
    TEST_ASSERT_EQUAL_UINT32(0, CountdownTimer::secondsUntil(27000, 27000));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_portal_page_form_is_found_when_streamed);
    RUN_TEST(test_portal_page_body_after_fill);
    RUN_TEST(test_action_resolves_against_portal_url);
    RUN_TEST(test_stage2_form_keeps_accept_and_hidden_fields);
    RUN_TEST(test_portal_v2_terms_only);
    RUN_TEST(test_empty_password_keeps_served_value);
    RUN_TEST(test_largest_form_wins_and_entities_decode);
    RUN_TEST(test_probe_classification);
    RUN_TEST(test_http_date_parses_seconds_of_day);
    RUN_TEST(test_parse_url);
    RUN_TEST(test_http_date_epoch);
    RUN_TEST(test_eu_summer_time);
    RUN_TEST(test_time_store_empty_then_restore);
    RUN_TEST(test_time_store_wraps_and_levels_wear);
    RUN_TEST(test_time_store_skips_torn_record);
    RUN_TEST(test_timer_parse_duration);
    RUN_TEST(test_timer_counts_down_rings_and_wraps);
    RUN_TEST(test_timer_alarm_at_clock_time);
    return UNITY_END();
}
