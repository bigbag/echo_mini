#include "check.h"
#include "playback/spoken.h"

static void folders_named_audiobooks_or_podcasts_hold_spoken_word(void)
{
    CHECK_EQUAL(SPOKEN_AUDIOBOOK, spoken_kind_of("/Audiobooks/Book/01.mp3"));
    CHECK_EQUAL(SPOKEN_AUDIOBOOK, spoken_kind_of("AUDIOBOOK/Book.m4a"));
    CHECK_EQUAL(SPOKEN_PODCAST, spoken_kind_of("/podcasts/Show/Episode.mp3"));
    CHECK_EQUAL(SPOKEN_PODCAST, spoken_kind_of("Podcast/Episode.mp3"));
}

static void other_paths_are_music(void)
{
    CHECK_EQUAL(SPOKEN_NONE, spoken_kind_of("/Music/Audiobooks/x.mp3"));
    CHECK_EQUAL(SPOKEN_NONE, spoken_kind_of("/Audiobooks.mp3"));
    CHECK_EQUAL(SPOKEN_NONE, spoken_kind_of("/Audiobookshelf/x.mp3"));
    CHECK_EQUAL(SPOKEN_NONE, spoken_kind_of(""));
}

static void chapters_of_one_book_share_a_bookmark(void)
{
    uint32_t first = spoken_bookmark_key("/Audiobooks/Book/01.mp3");
    CHECK_EQUAL(first, spoken_bookmark_key("Audiobooks/Book/02.mp3"));
    CHECK(first != spoken_bookmark_key("/Audiobooks/Other/01.mp3"));
}

static void loose_books_and_episodes_have_their_own_bookmark(void)
{
    CHECK(spoken_bookmark_key("/Audiobooks/One.mp3") != spoken_bookmark_key("/Audiobooks/Two.mp3"));
    CHECK(spoken_bookmark_key("/Podcasts/Show/A.mp3") !=
          spoken_bookmark_key("/Podcasts/Show/B.mp3"));
    CHECK_EQUAL(spoken_track_key("/Podcasts/Show/A.mp3"),
                spoken_bookmark_key("Podcasts/Show/A.mp3"));
}

static void the_end_of_a_track_is_its_last_tenth_up_to_30_seconds(void)
{
    CHECK(!spoken_near_end(0, 0));
    CHECK(!spoken_near_end(500000, 600000));
    CHECK(spoken_near_end(570000, 600000));
    CHECK(!spoken_near_end(80000, 100000));
    CHECK(spoken_near_end(90000, 100000));
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(folders_named_audiobooks_or_podcasts_hold_spoken_word),
        TEST_CASE(other_paths_are_music),
        TEST_CASE(chapters_of_one_book_share_a_bookmark),
        TEST_CASE(loose_books_and_episodes_have_their_own_bookmark),
        TEST_CASE(the_end_of_a_track_is_its_last_tenth_up_to_30_seconds),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
