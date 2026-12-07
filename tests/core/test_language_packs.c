#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/i18n.h"

enum {
    PACK_LIMIT = 0x2000
};

static void the_english_pack_matches_the_string_catalogue(void)
{
    static uint8_t pack[PACK_LIMIT + 1];
    FILE *file = fopen(ECHO_LANGUAGE_PACK_PATH, "rb");
    CHECK(file != NULL);
    if (file == NULL) {
        return;
    }
    size_t size = fread(pack, 1, sizeof pack, file);
    fclose(file);
    CHECK(size > 0 && size <= PACK_LIMIT);
    CHECK(i18n_attach(pack, size));
    for (int id = 0; id < STRING_COUNT; id++) {
        CHECK_EQUAL(0, strcmp(i18n_english((StringId)id), i18n_text((StringId)id)));
    }
    i18n_detach();
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_english_pack_matches_the_string_catalogue),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
