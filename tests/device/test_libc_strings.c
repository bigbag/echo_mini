#include <string.h>

#include "check.h"

static void memory_search_respects_the_bound_and_unsigned_byte(void)
{
    const unsigned char bytes[] = {'x', 0, 'y', 0xFF};
    CHECK(memchr(bytes, 'y', 2) == NULL);
    CHECK(memchr(bytes, 0, sizeof bytes) == bytes + 1);
    CHECK(memchr(bytes, -1, sizeof bytes) == bytes + 3);
    CHECK(memchr(bytes, 'x', 0) == NULL);
}

static void string_comparison_uses_unsigned_bytes_and_stops_at_the_bound(void)
{
    const char high[] = {(char)0x80, 0};
    const char low[] = {0x7F, 0};
    CHECK(strcmp(high, low) > 0);
    CHECK(strcmp(low, high) < 0);
    CHECK_EQUAL(0, strcmp("same", "same"));
    CHECK(strcmp("ab", "abc") < 0);
    CHECK_EQUAL(0, strncmp("abx", "aby", 2));
    CHECK(strncmp("abx", "aby", 3) < 0);
    CHECK_EQUAL(0, strncmp("", "x", 0));
    CHECK(strncmp("ab", "aba", 3) < 0);
    CHECK(strncmp(high, low, 1) > 0);
}

static void reverse_search_includes_the_terminator(void)
{
    const char text[] = "abaca";
    const char empty[] = "";
    CHECK(strrchr(text, 'a') == text + 4);
    CHECK(strrchr(text, 'b') == text + 1);
    CHECK(strrchr(text, 'z') == NULL);
    CHECK(strrchr(text, 0) == text + 5);
    CHECK(strrchr(empty, 0) == empty);
    CHECK_EQUAL(5, strlen(text));
    CHECK_EQUAL(0, strlen(empty));
}

static void copy_writes_the_terminator_but_not_the_next_byte(void)
{
    char target[] = {'x', 'x', 'x', 'x', 'x'};
    CHECK(strcpy(target, "hi") == target);
    CHECK_EQUAL('h', target[0]);
    CHECK_EQUAL('i', target[1]);
    CHECK_EQUAL(0, target[2]);
    CHECK_EQUAL('x', target[3]);
    CHECK(strcpy(target, "") == target);
    CHECK_EQUAL(0, target[0]);
    CHECK_EQUAL('i', target[1]);
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(memory_search_respects_the_bound_and_unsigned_byte),
        TEST_CASE(string_comparison_uses_unsigned_bytes_and_stops_at_the_bound),
        TEST_CASE(reverse_search_includes_the_terminator),
        TEST_CASE(copy_writes_the_terminator_but_not_the_next_byte),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
