// Web/network helpers: names, JSON escaping, Host check, token, request bodies,
// retry timing, auto-release of web test keys
#include <string.h>
#include "unity.h"
#include "netutil.h"
#include "tests.h"

static void test_song_names(void)
{
    TEST_ASSERT_TRUE(nu_song_name_valid("ode_to_joy.abc", 40));
    TEST_ASSERT_TRUE(nu_song_name_valid("Song-2.MID", 40));
    static const char *bad[] = {"", ".abc", "a.ab", ".hidden.abc", "../x.abc", "a/b.abc", "a b.abc", "a;b.mid",
                                "x.abc.tmp", "x.txt", "\xd0\x90.abc", NULL};
    for (int i = 0; bad[i]; i++) TEST_ASSERT_FALSE_MESSAGE(nu_song_name_valid(bad[i], 40), bad[i]);
    char longname[64];
    memset(longname, 'a', 36);
    strcpy(longname + 36, ".abc");                       // 40 characters: one too many for 40
    TEST_ASSERT_FALSE(nu_song_name_valid(longname, 40));
    longname[35] = '\0';
    strcat(longname, ".abc");
    TEST_ASSERT_TRUE(nu_song_name_valid(longname, 40));
    TEST_ASSERT_FALSE(nu_song_name_valid(NULL, 40));
}

static void test_json_escaping(void)
{
    char out[64];
    nu_json_str(out, sizeof(out), "a\"b\\c\nd");
    TEST_ASSERT_EQUAL_STRING("a\\\"b\\\\c\\u000ad", out);
    nu_json_str(out, sizeof(out), "Für Elise");
    TEST_ASSERT_EQUAL_STRING("Für Elise", out);
    // Cut at the end: never half an escape or half a UTF-8 character
    char small[6];
    TEST_ASSERT_EQUAL_size_t(5, nu_json_str(small, sizeof(small), "abc\"d"));   // the escape fits whole
    TEST_ASSERT_EQUAL_STRING("abc\\\"", small);
    TEST_ASSERT_EQUAL_size_t(4, nu_json_str(small, sizeof(small), "abcd\""));  // it doesn't
    TEST_ASSERT_EQUAL_STRING("abcd", small);
    TEST_ASSERT_EQUAL_size_t(4, nu_json_str(small, sizeof(small), "abcdЖ"));
    TEST_ASSERT_EQUAL_STRING("abcd", small);
    nu_json_str(small, sizeof(small), "a\x01");
    TEST_ASSERT_EQUAL_STRING("a", small);
    nu_json_str(out, sizeof(out), NULL);
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_host_check(void)
{
    TEST_ASSERT_TRUE(nu_host_allowed("192.168.2.57", "192.168.2.57"));
    TEST_ASSERT_TRUE(nu_host_allowed("192.168.2.57:80", "192.168.2.57"));
    TEST_ASSERT_FALSE(nu_host_allowed("192.168.2.570", "192.168.2.57"));
    TEST_ASSERT_FALSE(nu_host_allowed("192.168.2.57:8080", "192.168.2.57"));
    TEST_ASSERT_FALSE(nu_host_allowed("evil.example", "192.168.2.57"));
    TEST_ASSERT_FALSE(nu_host_allowed("", "192.168.2.57"));
    TEST_ASSERT_FALSE(nu_host_allowed("192.168.2.57", ""));
    TEST_ASSERT_FALSE(nu_host_allowed(NULL, "1.2.3.4"));
}

static void test_token(void)
{
    TEST_ASSERT_TRUE(nu_token_equal("dd5447", "dd5447"));
    TEST_ASSERT_FALSE(nu_token_equal("dd5447", "dd5448"));
    TEST_ASSERT_FALSE(nu_token_equal("dd5447", "dd544"));
    TEST_ASSERT_FALSE(nu_token_equal("dd544", "dd5447"));
    TEST_ASSERT_FALSE(nu_token_equal("", ""));            // no token: never equal
    TEST_ASSERT_FALSE(nu_token_equal(NULL, "x"));
}

static void test_wifi_body(void)
{
    char ssid[33], pass[65];
    TEST_ASSERT_TRUE(nu_parse_wifi_body("Home\nsecret12", 13, ssid, pass));
    TEST_ASSERT_EQUAL_STRING("Home", ssid);
    TEST_ASSERT_EQUAL_STRING("secret12", pass);
    TEST_ASSERT_TRUE(nu_parse_wifi_body("Open\n", 5, ssid, pass));        // open network
    TEST_ASSERT_EQUAL_STRING("", pass);
    TEST_ASSERT_TRUE(nu_parse_wifi_body("Home\nsecret12\r", 14, ssid, pass));
    TEST_ASSERT_EQUAL_STRING("secret12", pass);
    // Full lengths: 32-byte SSID and 64-character (hex) key
    char body[100];
    memset(body, 'S', 32);
    body[32] = '\n';
    memset(body + 33, 'f', 64);
    TEST_ASSERT_TRUE(nu_parse_wifi_body(body, 97, ssid, pass));
    TEST_ASSERT_EQUAL_size_t(32, strlen(ssid));
    TEST_ASSERT_EQUAL_size_t(64, strlen(pass));
    TEST_ASSERT_FALSE(nu_parse_wifi_body(body, 98, ssid, pass));          // 65
    static const char *bad[] = {"nonewline", "\nsecret12", "Home\nshort", "Ho\x01me\nsecret12", NULL};
    for (int i = 0; bad[i]; i++) TEST_ASSERT_FALSE_MESSAGE(nu_parse_wifi_body(bad[i], strlen(bad[i]), ssid, pass), bad[i]);
}

static void test_name(void)
{
    TEST_ASSERT_TRUE(nu_name_valid("Anna", 4));
    TEST_ASSERT_TRUE(nu_name_valid("McKay-2", 7));
    TEST_ASSERT_FALSE(nu_name_valid("", 0));
    TEST_ASSERT_FALSE(nu_name_valid("a;b", 3));
    TEST_ASSERT_FALSE(nu_name_valid("\xd0\x90", 2));
    TEST_ASSERT_FALSE(nu_name_valid("12345678901234567", 17));
}

static void test_backoff(void)
{
    TEST_ASSERT_EQUAL_UINT32(1000, nu_backoff_ms(0));
    TEST_ASSERT_EQUAL_UINT32(2000, nu_backoff_ms(1));
    TEST_ASSERT_EQUAL_UINT32(32000, nu_backoff_ms(5));
    TEST_ASSERT_EQUAL_UINT32(60000, nu_backoff_ms(6));
    TEST_ASSERT_EQUAL_UINT32(60000, nu_backoff_ms(1000));
}

static void test_held_notes(void)
{
    static nu_held_t h;
    memset(&h, 0, sizeof(h));
    uint8_t out[128];
    nu_held_on(&h, 60, 1000);
    nu_held_on(&h, 64, 0);              // a clock at 0 still counts as down
    nu_held_off(&h, 60);
    TEST_ASSERT_EQUAL_INT(0, nu_held_expired(&h, 3000, 4000, out));
    TEST_ASSERT_EQUAL_INT(1, nu_held_expired(&h, 5000, 4000, out));
    TEST_ASSERT_EQUAL_UINT8(64, out[0]);
    TEST_ASSERT_EQUAL_INT(0, nu_held_expired(&h, 9000, 4000, out));   // released once
    // Clock wrap
    nu_held_on(&h, 70, 0xFFFFFF00u);
    TEST_ASSERT_EQUAL_INT(0, nu_held_expired(&h, 100, 4000, out));
    TEST_ASSERT_EQUAL_INT(1, nu_held_expired(&h, 5000, 4000, out));
}

// Why Wi-Fi failed and how strong it is, in words
static void test_wifi_words(void)
{
    TEST_ASSERT_EQUAL_INT(NU_WIFI_NOT_FOUND, nu_wifi_why(201));
    TEST_ASSERT_EQUAL_INT(NU_WIFI_NOT_FOUND, nu_wifi_why(210));
    TEST_ASSERT_EQUAL_INT(NU_WIFI_BAD_PASSWORD, nu_wifi_why(15));
    TEST_ASSERT_EQUAL_INT(NU_WIFI_BAD_PASSWORD, nu_wifi_why(202));
    TEST_ASSERT_EQUAL_INT(NU_WIFI_OTHER, nu_wifi_why(8));
    TEST_ASSERT_EQUAL_INT(NU_WIFI_OTHER, nu_wifi_why(0));
    TEST_ASSERT_EQUAL_INT(2, nu_wifi_signal(-50));
    TEST_ASSERT_EQUAL_INT(1, nu_wifi_signal(-65));
    TEST_ASSERT_EQUAL_INT(0, nu_wifi_signal(-80));
}

void run_netutil_tests(void)
{
    RUN_TEST(test_song_names);
    RUN_TEST(test_json_escaping);
    RUN_TEST(test_host_check);
    RUN_TEST(test_token);
    RUN_TEST(test_wifi_body);
    RUN_TEST(test_name);
    RUN_TEST(test_backoff);
    RUN_TEST(test_held_notes);
    RUN_TEST(test_wifi_words);
}
