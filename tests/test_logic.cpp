// Unit tests for the pure presentation logic in src/layout.h.
// No ADLX / HIP / Windows SDK needed — builds and runs anywhere.
#include "../src/layout.h"

#include <cstdio>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { \
    ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
} } while (0)

#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { \
    ++g_failures; \
    std::printf("FAIL %s:%d: %s != %s (%s vs %s)\n", __FILE__, __LINE__, #a, #b, \
        std::string(a).c_str(), std::string(b).c_str()); \
} } while (0)

static void testJsonEscape() {
    CHECK_EQ(layout::jsonEscape("plain"), std::string("plain"));
    CHECK_EQ(layout::jsonEscape("say \"hi\""), std::string("say \\\"hi\\\""));
    CHECK_EQ(layout::jsonEscape("back\\slash"), std::string("back\\\\slash"));
    CHECK_EQ(layout::jsonEscape("tab\there"), std::string("tab\\there"));
    CHECK_EQ(layout::jsonEscape("nl\nhere"), std::string("nl\\nhere"));
    CHECK_EQ(layout::jsonEscape("cr\rhere"), std::string("cr\\rhere"));
    CHECK_EQ(layout::jsonEscape("bell\x07"), std::string("bell\\u0007"));
    // UTF-8 passes through untouched
    CHECK_EQ(layout::jsonEscape("显卡"), std::string("显卡"));
    // mixed
    CHECK_EQ(layout::jsonEscape("a\"b\\c\nd"), std::string("a\\\"b\\\\c\\nd"));
}

static void testDropCount() {
    // full layout at 78+
    CHECK(layout::dropCountForWidth(78) == 0);
    CHECK(layout::dropCountForWidth(120) == 0);
    // progressive drops (thresholds inclusive)
    CHECK(layout::dropCountForWidth(77) == 1);
    CHECK(layout::dropCountForWidth(71) == 1);
    CHECK(layout::dropCountForWidth(70) == 2);
    CHECK(layout::dropCountForWidth(63) == 2);
    CHECK(layout::dropCountForWidth(62) == 3);
    CHECK(layout::dropCountForWidth(55) == 3);
    CHECK(layout::dropCountForWidth(54) == 4);
    CHECK(layout::dropCountForWidth(47) == 4);
    CHECK(layout::dropCountForWidth(46) == 5);
    CHECK(layout::dropCountForWidth(30) == 5);
    // monotonic: wider never drops more (drops decrease or stay as width grows)
    int prev = 5;
    for (int w = 30; w <= 100; ++w) {
        int d = layout::dropCountForWidth(w);
        CHECK(d <= prev);
        prev = d;
    }
}

static void testColumnVisible() {
    // 0 drops: everything visible
    for (int g = 0; g < layout::COL_COUNT; ++g)
        CHECK(layout::columnVisible(0, g));
    // 2 drops: first two groups hidden, rest visible
    CHECK(!layout::columnVisible(2, layout::COL_MIG));
    CHECK(!layout::columnVisible(2, layout::COL_COMPUTE));
    CHECK(layout::columnVisible(2, layout::COL_ECC));
    CHECK(layout::columnVisible(2, layout::COL_DISP));
    CHECK(layout::columnVisible(2, layout::COL_BUSID));
    // 5 drops: nothing visible
    for (int g = 0; g < layout::COL_COUNT; ++g)
        CHECK(!layout::columnVisible(5, g));
}

static void testFormatters() {
    CHECK_EQ(layout::fmtPct(12.7), std::string("12%"));
    CHECK_EQ(layout::fmtTemp(41.2), std::string("41C"));
    CHECK_EQ(layout::fmtPower(35.9), std::string("35W"));
    CHECK_EQ(layout::fmtProcMem(2902, 19), std::string("2902+19M"));
    CHECK_EQ(layout::fmtProcMem(123, 0), std::string("123MiB"));
    CHECK_EQ(layout::fmtMoreRow(25, 1020), std::string("... + 25 more (1020MiB)"));
    CHECK_EQ(layout::fmtMoreRow(1, 5), std::string("... + 1 more (5MiB)"));
}

int main() {
    testJsonEscape();
    testDropCount();
    testColumnVisible();
    testFormatters();
    if (g_failures == 0) {
        std::printf("OK: %d checks passed\n", g_checks);
        return 0;
    }
    std::printf("%d / %d checks FAILED\n", g_failures, g_checks);
    return 1;
}