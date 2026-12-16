#include "../../src/osax/pattern_search.h"

TEST_FUNC(osax_pattern_parse,
{
    uint8_t bytes[PATTERN_MAX_LENGTH];
    uint8_t mask[PATTERN_MAX_LENGTH];

    int n = pattern_parse("7F 23 03 D5 ?? e1", bytes, mask);
    TEST_CHECK(n, 6);
    TEST_CHECK(bytes[0], 0x7F);
    TEST_CHECK(bytes[3], 0xD5);
    TEST_CHECK(bytes[5], 0xE1);
    TEST_CHECK(mask[0], 1);
    TEST_CHECK(mask[3], 1);
    TEST_CHECK(mask[4], 0);
    TEST_CHECK(mask[5], 1);

    int m = pattern_parse("AA BB ", bytes, mask);
    TEST_CHECK(m, 2);
})

TEST_FUNC(osax_pattern_unique,
{
    int count;

    uint8_t one[4] = { 0 }; one[1] = 0xAA; one[2] = 0xBB;
    int64_t a = pattern_find_unique(one, sizeof(one), "AA BB", &count);
    TEST_CHECK((int) a, 1);
    TEST_CHECK(count, 1);

    uint8_t two[5] = { 0 }; two[0] = 0xAA; two[1] = 0xBB; two[3] = 0xAA; two[4] = 0xBB;
    int64_t b = pattern_find_unique(two, sizeof(two), "AA BB", &count);
    TEST_CHECK((int) b, -1);
    TEST_CHECK(count, 2);

    uint8_t none[4] = { 0 }; none[1] = 0xAA; none[3] = 0xBB;
    int64_t c = pattern_find_unique(none, sizeof(none), "AA BB", &count);
    TEST_CHECK((int) c, -1);
    TEST_CHECK(count, 0);

    int64_t d = pattern_find_unique(one, sizeof(one), "?? ??", &count);
    TEST_CHECK((int) d, -1);
})
