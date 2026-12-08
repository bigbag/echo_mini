#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "hal/storage.h"
#include "library/library.h"
#include "library/library_browse.h"
#include "library/library_scan.h"
#include "library/music_folders.h"
#include "library_compare.h"
#include "sim_storage.h"

enum {
    MEMORY_SIZE = 384 * 1024,
    OUTPUT_CAPACITY = 1024 * 1024,
    SCRATCH_SIZE = 16 * 1024 * 1024
};

typedef struct HostFiles {
    HalDir dir;
    HalFile file;
    HalDirEntry entry;
    const char *folder;
} HostFiles;

static const MusicFolders *host_skip;

typedef struct Output {
    uint8_t bytes[OUTPUT_CAPACITY];
    uint32_t length;
} Output;

static bool open_dir(void *context, const char *path)
{
    HostFiles *files = context;
    files->folder = path;
    return hal_dir_open(&files->dir, path);
}

static bool next_entry(void *context, ScanEntry *entry)
{
    HostFiles *files = context;
    do {
        if (!hal_dir_next(&files->dir, &files->entry)) {
            return false;
        }
    } while (files->entry.directory &&
             music_folders_skips(host_skip, files->folder, files->entry.name));
    entry->directory = files->entry.directory;
    entry->modified = files->entry.modified;
    memcpy(entry->name, files->entry.name, sizeof entry->name);
    return true;
}

static void close_dir(void *context)
{
    HostFiles *files = context;
    hal_dir_close(&files->dir);
}

static bool read_host(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    HostFiles *files = context;
    return hal_file_read(files->file, offset, buffer, length);
}

static bool open_file(void *context, const char *path, ByteSource *source, uint32_t *size)
{
    HostFiles *files = context;
    if (!hal_file_open(&files->file, path)) {
        return false;
    }
    *source = (ByteSource){.read = read_host, .context = files};
    *size = files->file.size;
    return true;
}

static void close_file(void *context)
{
    HostFiles *files = context;
    hal_file_close(&files->file);
}

static bool write_output(void *context, uint32_t offset, const void *bytes, uint32_t length)
{
    Output *output = context;
    if (offset + length > OUTPUT_CAPACITY) {
        return false;
    }
    memcpy(output->bytes + offset, bytes, length);
    output->length = offset + length > output->length ? offset + length : output->length;
    return true;
}

static uint8_t *scratch_bytes(void)
{
    static uint8_t *bytes;
    if (bytes == NULL) {
        bytes = calloc(SCRATCH_SIZE, 1);
    }
    return bytes;
}

static bool scratch_read(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    (void)context;
    if (offset > SCRATCH_SIZE || length > SCRATCH_SIZE - offset) {
        return false;
    }
    memcpy(buffer, scratch_bytes() + offset, length);
    return true;
}

static bool scratch_write(void *context, uint32_t offset, const void *bytes, uint32_t length)
{
    (void)context;
    if (offset > SCRATCH_SIZE || length > SCRATCH_SIZE - offset) {
        return false;
    }
    memcpy(scratch_bytes() + offset, bytes, length);
    return true;
}

static const BuilderScratch SCRATCH = {scratch_read, scratch_write, NULL, SCRATCH_SIZE};

typedef struct Progress {
    uint32_t calls;
    uint32_t last_files;
    uint32_t last_tracks;
} Progress;

static void report(void *context, uint32_t files, uint32_t tracks)
{
    Progress *progress = context;
    progress->calls++;
    progress->last_files = files;
    progress->last_tracks = tracks;
}

static uint8_t *read_fixture(const char *name, uint32_t *size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", ECHO_FIXTURE_DIR, name);
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    fseek(file, 0, SEEK_END);
    *size = (uint32_t)ftell(file);
    fseek(file, 0, SEEK_SET);
    uint8_t *bytes = malloc(*size);
    CHECK(fread(bytes, 1, *size, file) == *size);
    fclose(file);
    return bytes;
}

static ScanResult scan_folder(const char *folder, Output *output, Progress *progress,
                              ScanStats *stats)
{
    static uint8_t memory[MEMORY_SIZE];
    static HostFiles files;
    sim_storage_configure(folder, NULL);
    output->length = 0;
    ScanJob job = {
        .files = {open_dir, next_entry, close_dir, open_file, close_file, &files},
        .memory = memory,
        .size = sizeof memory,
        .scratch = SCRATCH,
        .sink = {write_output, output},
        .progress = {report, progress},
    };
    return library_scan(&job, stats);
}

static void scanning_the_tag_fixtures_matches_the_pc_indexer(void)
{
    static Output output;
    Progress progress = {.calls = 0};
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_folder(ECHO_FIXTURE_DIR "/tags", &output, &progress, &stats));
    CHECK_EQUAL(15u, stats.tracks);
    CHECK_EQUAL(15u, progress.last_tracks);
    CHECK_EQUAL(0u, progress.last_files);
    CHECK(progress.calls >= 15);
    uint32_t expected_size = 0;
    uint8_t *expected = read_fixture("tags_library.db", &expected_size);
    CHECK_EQUAL(stats.length, output.length);
    CHECK(library_compare(expected, expected_size, output.bytes, output.length));
    free(expected);
}

static void scanning_folders_and_playlists_matches_the_pc_indexer(void)
{
    static Output output;
    Progress progress = {.calls = 0};
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_folder(ECHO_FIXTURE_DIR "/scan_music", &output, &progress, &stats));
    CHECK_EQUAL(8u, stats.tracks);
    uint32_t expected_size = 0;
    uint8_t *expected = read_fixture("scan_music.db", &expected_size);
    CHECK(library_compare(expected, expected_size, output.bytes, stats.length));
    free(expected);
}

static void internal_storage_scans_as_one_more_root_folder_like_the_pc_indexer(void)
{
    static uint8_t memory[MEMORY_SIZE];
    static HostFiles files;
    static Output output;
    sim_storage_configure(ECHO_FIXTURE_DIR "/scan_music", NULL);
    sim_storage_configure_internal(ECHO_FIXTURE_DIR "/tags");
    output.length = 0;
    ScanJob job = {
        .files = {open_dir, next_entry, close_dir, open_file, close_file, &files},
        .memory = memory,
        .size = sizeof memory,
        .scratch = SCRATCH,
        .sink = {write_output, &output},
    };
    ScanStats stats;
    ScanResult result = library_scan(&job, &stats);
    CHECK_EQUAL(SCAN_OK, result);
    CHECK_EQUAL(23u, stats.tracks);
    uint32_t expected_size = 0;
    uint8_t *expected = read_fixture("two_drives.db", &expected_size);
    CHECK(library_compare(expected, expected_size, output.bytes, stats.length));
    free(expected);
}

static MusicFolders fixture_folders(void)
{
    uint32_t size = 0;
    uint8_t *bytes = read_fixture("scan_music_folders.bin", &size);
    MusicFolders folders = {.count = 0};
    CHECK(music_folders_decode(bytes, size, &folders));
    free(bytes);
    return folders;
}

static void left_out_folders_match_the_pc_indexer(void)
{
    static Output output;
    Progress progress = {.calls = 0};
    ScanStats stats;
    MusicFolders folders = fixture_folders();
    CHECK_EQUAL(2u, folders.count);
    host_skip = &folders;
    ScanResult result = scan_folder(ECHO_FIXTURE_DIR "/scan_music", &output, &progress, &stats);
    host_skip = NULL;
    CHECK_EQUAL(SCAN_OK, result);
    CHECK_EQUAL(3u, stats.tracks);
    uint32_t expected_size = 0;
    uint8_t *expected = read_fixture("scan_music_folders.db", &expected_size);
    CHECK(library_compare(expected, expected_size, output.bytes, stats.length));
    free(expected);
}

static void a_separate_listing_leaves_the_memory_to_the_builder(void)
{
    static uint8_t memory[128 * 1024];
    static _Alignas(8) uint8_t listing[16 * 1024];
    static HostFiles files;
    static Output output;
    sim_storage_configure(ECHO_FIXTURE_DIR "/scan_music", NULL);
    output.length = 0;
    ScanJob job = {
        .files = {open_dir, next_entry, close_dir, open_file, close_file, &files},
        .memory = memory,
        .size = sizeof memory,
        .listing = listing,
        .listing_size = sizeof listing,
        .scratch = SCRATCH,
        .sink = {write_output, &output},
    };
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, library_scan(&job, &stats));
    uint32_t expected_size = 0;
    uint8_t *expected = read_fixture("scan_music.db", &expected_size);
    CHECK(library_compare(expected, expected_size, output.bytes, stats.length));
    free(expected);
}

static void a_missing_music_root_says_so(void)
{
    static Output output;
    Progress progress = {.calls = 0};
    ScanStats stats;
    CHECK_EQUAL(SCAN_NO_MUSIC_ROOT,
                scan_folder(ECHO_FIXTURE_DIR "/no such folder", &output, &progress, &stats));
}

enum {
    TREE_CAPACITY = 4096,
    TREE_PATH = 320,
    FRAME_BYTES = 417,
    FRAMES = 3
};

typedef struct TreeEntry {
    char name[TREE_PATH];
    bool directory;
    uint32_t modified;
} TreeEntry;

typedef struct Tree {
    char paths[TREE_CAPACITY][TREE_PATH];
    uint32_t count;
    TreeEntry listing[TREE_CAPACITY];
    uint32_t listed;
    uint32_t cursor;
    uint32_t opens;
    const char *refused;
    uint8_t blob[FRAMES * FRAME_BYTES];
    const char *cue;
    const uint8_t *active;
    uint32_t active_size;
    uint32_t audio_opens;
    uint32_t fail_audio_at;
    FolderOrder order;
} Tree;

static Tree tree;

static void tree_add(const char *path)
{
    snprintf(tree.paths[tree.count++], TREE_PATH, "%s", path);
}

static bool tree_open_dir(void *context, const char *path)
{
    (void)context;
    size_t prefix = strlen(path);
    tree.listed = 0;
    tree.cursor = 0;
    tree.opens++;
    if (tree.refused != NULL && strcmp(path, tree.refused) == 0) {
        return false;
    }
    for (uint32_t index = 0; index < tree.count; index++) {
        const char *file = tree.paths[index];
        if (strncmp(file, path, prefix) != 0) {
            continue;
        }
        const char *rest = file + prefix;
        const char *slash = strchr(rest, '/');
        size_t length = slash == NULL ? strlen(rest) : (size_t)(slash - rest);
        bool seen = false;
        for (uint32_t other = 0; other < tree.listed && !seen; other++) {
            seen = strlen(tree.listing[other].name) == length &&
                   strncmp(tree.listing[other].name, rest, length) == 0;
        }
        if (!seen) {
            TreeEntry *entry = &tree.listing[tree.listed++];
            snprintf(entry->name, TREE_PATH, "%.*s", (int)length, rest);
            entry->directory = slash != NULL;
            entry->modified = strcmp(entry->name, "image.mp3") == 0   ? UINT32_C(0x80000000)
                              : strcmp(entry->name, "other.mp3") == 0 ? 1
                                                                      : 0;
        }
    }
    return tree.listed > 0;
}

static bool tree_next_entry(void *context, ScanEntry *entry)
{
    (void)context;
    if (tree.cursor >= tree.listed) {
        return false;
    }
    const TreeEntry *next = &tree.listing[tree.listed - 1 - tree.cursor++];
    entry->directory = next->directory;
    entry->modified = next->modified;
    snprintf(entry->name, sizeof entry->name, "%s", next->name);
    return true;
}

static void tree_close_dir(void *context)
{
    (void)context;
}

static bool tree_read(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    (void)context;
    if (offset > tree.active_size || length > tree.active_size - offset) {
        return false;
    }
    memcpy(buffer, tree.active + offset, length);
    return true;
}

static bool tree_open_file(void *context, const char *path, ByteSource *source, uint32_t *size)
{
    (void)context;
    bool is_cue = tree.cue != NULL && strstr(path, ".cue") != NULL;
    if (!is_cue && ++tree.audio_opens == tree.fail_audio_at) {
        return false;
    }
    tree.active = is_cue ? (const uint8_t *)tree.cue : tree.blob;
    tree.active_size = is_cue ? (uint32_t)strlen(tree.cue) : sizeof tree.blob;
    *source = (ByteSource){.read = tree_read, .context = NULL};
    *size = tree.active_size;
    return true;
}

static void tree_close_file(void *context)
{
    (void)context;
}

static void start_tree(void)
{
    tree.count = 0;
    tree.opens = 0;
    tree.refused = NULL;
    tree.cue = NULL;
    tree.audio_opens = 0;
    tree.fail_audio_at = 0;
    tree.order = FOLDER_ORDER_AUTO;
    memset(tree.blob, 0, sizeof tree.blob);
    for (uint32_t frame = 0; frame < FRAMES; frame++) {
        uint8_t *header = tree.blob + frame * FRAME_BYTES;
        header[0] = 0xFF;
        header[1] = 0xFB;
        header[2] = 0x90;
        header[3] = 0xC0;
    }
}

static ScanResult scan_tree_at(uint32_t listing_skip, uint32_t listing_size, Output *output,
                               ScanStats *stats)
{
    static uint8_t memory[MEMORY_SIZE];
    static _Alignas(8) uint8_t listing[96 * 1024 + 8];
    output->length = 0;
    ScanJob job = {
        .files = {tree_open_dir, tree_next_entry, tree_close_dir, tree_open_file, tree_close_file,
                  NULL},
        .memory = memory,
        .size = sizeof memory,
        .listing = listing + listing_skip,
        .listing_size = listing_size,
        .scratch = SCRATCH,
        .sink = {write_output, output},
        .folder_order = tree.order,
    };
    return library_scan(&job, stats);
}

static ScanResult scan_tree(uint32_t listing_size, Output *output, ScanStats *stats)
{
    return scan_tree_at(0, listing_size, output, stats);
}

static bool output_read(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    const Output *output = context;
    if (offset > output->length || length > output->length - offset) {
        return false;
    }
    memcpy(buffer, output->bytes + offset, length);
    return true;
}

static bool library_holds_every_path(Output *output)
{
    Library library;
    if (library_open(&library, (ByteSource){output_read, output}, output->length) != LIBRARY_OK ||
        library_count(&library, LIBRARY_TRACKS) != tree.count) {
        return false;
    }
    static bool found[TREE_CAPACITY];
    memset(found, 0, sizeof found);
    for (uint32_t index = 0; index < tree.count; index++) {
        LibraryTrack track;
        char path[TREE_PATH + 1];
        path[0] = '/';
        if (!library_read_track(&library, index, &track) ||
            !library_read_string(&library, track.path, path + 1, sizeof path - 1)) {
            return false;
        }
        for (uint32_t file = 0; file < tree.count; file++) {
            if (!found[file] && strcmp(tree.paths[file], path) == 0) {
                found[file] = true;
                break;
            }
        }
    }
    for (uint32_t file = 0; file < tree.count; file++) {
        if (!found[file]) {
            return false;
        }
    }
    return true;
}

static void a_folder_bigger_than_the_listing_is_read_in_batches(void)
{
    static Output output;
    start_tree();
    char path[TREE_PATH];
    for (uint32_t index = 0; index < 3000; index++) {
        snprintf(path, sizeof path, "/Big/%04u - %s %04u.mp3", index, index % 3 ? "song" : "Song",
                 index * 7919 % 3000);
        tree_add(path);
    }
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(3000u, stats.tracks);
    CHECK(library_holds_every_path(&output));
    CHECK(tree.opens > 2);
}

static void many_sibling_folders_fit_a_small_listing(void)
{
    static Output output;
    start_tree();
    char path[TREE_PATH];
    for (uint32_t index = 0; index < 700; index++) {
        snprintf(path, sizeof path, "/Music/Artist %03u/Album/01 - One.mp3", index);
        tree_add(path);
        snprintf(path, sizeof path, "/Music/Artist %03u/Album/02 - Two.mp3", index);
        tree_add(path);
    }
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(1400u, stats.tracks);
    CHECK(library_holds_every_path(&output));
}

static void a_big_folder_nested_in_big_folders_is_read_in_batches(void)
{
    static Output output;
    start_tree();
    char path[TREE_PATH];
    for (uint32_t outer = 0; outer < 700; outer++) {
        for (uint32_t inner = 0; inner < 5; inner++) {
            snprintf(path, sizeof path, "/Outer folder %03u/Inner %u.mp3", outer, inner);
            tree_add(path);
        }
    }
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(3500u, stats.tracks);
    CHECK(library_holds_every_path(&output));
}

static void a_folder_that_cannot_be_opened_leaves_the_next_ones_scanned(void)
{
    static Output output;
    start_tree();
    tree_add("/A Locked/01 - One.mp3");
    tree_add("/B Open/01 - Two.mp3");
    tree_add("/C Open/Inner/01 - Three.mp3");
    tree.refused = "/A Locked/";
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(96 * 1024, &output, &stats));
    CHECK_EQUAL(2u, stats.tracks);
}

static void batches_build_the_same_library_as_one_whole_read(void)
{
    static Output whole;
    static Output batched;
    start_tree();
    char path[TREE_PATH];
    for (uint32_t outer = 0; outer < 700; outer++) {
        for (uint32_t inner = 0; inner < 5; inner++) {
            snprintf(path, sizeof path, "/Outer folder %03u/Inner %u.mp3", (outer * 37) % 700,
                     inner);
            tree_add(path);
        }
    }
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(96 * 1024, &whole, &stats));
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &batched, &stats));
    CHECK(library_compare(whole.bytes, whole.length, batched.bytes, batched.length));
}

static void a_listing_at_an_odd_address_builds_the_same_library(void)
{
    static Output aligned;
    static Output odd;
    start_tree();
    char path[TREE_PATH];
    for (uint32_t outer = 0; outer < 700; outer++) {
        for (uint32_t inner = 0; inner < 5; inner++) {
            snprintf(path, sizeof path, "/Outer folder %03u/Inner %u.mp3", outer, inner);
            tree_add(path);
        }
    }
    ScanStats stats;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &aligned, &stats));
    CHECK_EQUAL(SCAN_OK, scan_tree_at(1, 16 * 1024 + 7, &odd, &stats));
    CHECK(library_compare(aligned.bytes, aligned.length, odd.bytes, odd.length));
}

static void paths_must_fit_playback_on_both_volumes(void)
{
    static const char *const PREFIXES[] = {"/Book/", "/:internal/Book/"};
    static Output output;
    char path[TREE_PATH];
    for (size_t volume = 0; volume < 2; volume++) {
        for (size_t wide = 0; wide < 2; wide++) {
            for (size_t length = 259; length <= 260; length++) {
                start_tree();
                memset(path, 'a', length);
                size_t prefix = strlen(PREFIXES[volume]);
                memcpy(path, PREFIXES[volume], prefix);
                for (size_t byte = prefix; wide != 0 && byte + 1 < length - 4; byte += 2) {
                    path[byte] = (char)0xD0;
                    path[byte + 1] = (char)0xB0;
                }
                memcpy(path + length - 4, ".mp3", 5);
                tree_add(path);
                output.bytes[0] = 0xA5;
                ScanStats stats;
                ScanResult result = scan_tree(16 * 1024, &output, &stats);
                if (length == 259) {
                    CHECK_EQUAL(SCAN_OK, result);
                    CHECK_EQUAL(1u, stats.tracks);
                    CHECK(library_holds_every_path(&output));
                } else {
                    CHECK_EQUAL(SCAN_PATH_TOO_LONG, result);
                    CHECK_EQUAL(0u, output.length);
                    CHECK_EQUAL(0xA5, output.bytes[0]);
                }
            }
        }
    }
}

static void title_scan_uses_the_filename_when_tags_have_no_title(void)
{
    static Output output;
    ScanStats stats;
    Library library;
    start_tree();
    tree_add("/01 - Zebra.mp3");
    tree_add("/02 - Alpha.mp3");
    tree.order = FOLDER_ORDER_TITLE;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    BrowseItem item;
    LibraryTrack track;
    char path[64];
    CHECK(browse_item(&library, browse_root_query(BROWSE_FOLDER), 0, &item));
    CHECK(library_read_track(&library, item.index, &track));
    CHECK(library_read_string(&library, track.path, path, sizeof path));
    CHECK_EQUAL(0, strcmp("02 - Alpha.mp3", path));
}

static void newest_scan_preserves_dates_in_batched_listings(void)
{
    static Output output;
    ScanStats stats;
    Library library;
    start_tree();
    char path[64];
    for (uint32_t index = 0; index < 1000; index++) {
        snprintf(path, sizeof path, "/song %04u long filename.mp3", index);
        tree_add(path);
    }
    tree_add("/image.mp3");
    tree_add("/other.mp3");
    tree.order = FOLDER_ORDER_NEWEST;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK(tree.opens > 1);
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    BrowseQuery root = browse_root_query(BROWSE_FOLDER);
    for (uint32_t index = 0; index < 2; index++) {
        BrowseItem item;
        LibraryTrack track;
        CHECK(browse_item(&library, root, index, &item));
        CHECK(library_read_track(&library, item.index, &track));
        CHECK(library_read_string(&library, track.path, path, sizeof path));
        CHECK_EQUAL(0, strcmp(index == 0 ? "image.mp3" : "other.mp3", path));
    }
}

static void newest_scan_keeps_the_source_date_for_cue_tracks(void)
{
    static Output output;
    ScanStats stats;
    Library library;
    start_tree();
    tree_add("/image.mp3");
    tree_add("/other.mp3");
    tree_add("/album.cue");
    tree.cue = "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nTITLE \"First\"\n"
               "INDEX 01 00:00:00\nTRACK 02 AUDIO\nTITLE \"Second\"\nINDEX 01 00:00:01\n";
    tree.order = FOLDER_ORDER_NEWEST;
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    BrowseQuery root = browse_root_query(BROWSE_FOLDER);
    for (uint32_t index = 0; index < 3; index++) {
        BrowseItem item;
        LibraryTrack track;
        char path[64];
        CHECK(browse_item(&library, root, index, &item));
        CHECK(library_read_track(&library, item.index, &track));
        CHECK(library_read_string(&library, track.path, path, sizeof path));
        CHECK_EQUAL(0, strcmp(index < 2 ? "image.mp3" : "other.mp3", path));
    }
}

static void a_valid_cue_replaces_the_image_and_an_invalid_one_does_not(void)
{
    static Output output;
    ScanStats stats;
    Library library;
    LibraryTrack first, second;
    start_tree();
    tree_add("/image.mp3");
    tree_add("/album.cue");
    tree.cue = "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nTITLE \"First\"\n"
               "PREGAP 00:00:02\nINDEX 01 00:00:00\n"
               "TRACK 02 AUDIO\nTITLE \"Second\"\nINDEX 01 00:00:01\nPOSTGAP 00:00:02\n";
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    LibraryGroup group;
    CHECK_EQUAL(1u, library_count(&library, LIBRARY_PLAYLISTS));
    CHECK(library_read_group(&library, LIBRARY_PLAYLISTS, 0, &group));
    CHECK_EQUAL(LIBRARY_GROUP_CUE, group.flags);
    CHECK_EQUAL(2u, group.link_count);
    CHECK_EQUAL(2u, library_count(&library, LIBRARY_TRACKS));
    CHECK(library_read_track(&library, 0, &first));
    CHECK(library_read_track(&library, 1, &second));
    CHECK_EQUAL(0u, first.range.start_cd_frame);
    CHECK_EQUAL(1u, first.range.end_cd_frame);
    CHECK_EQUAL(1u, second.range.start_cd_frame);
    CHECK(first.cue_path != 0 && second.cue_path == first.cue_path);
    tree.cue = "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n"
               "TRACK 02 AUDIO\nINDEX 01 00:60:00\n";
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    CHECK_EQUAL(1u, library_count(&library, LIBRARY_TRACKS));
    CHECK(library_read_track(&library, 0, &first));
    CHECK_EQUAL(0u, first.cue_path);
}

static void overlapping_sheets_do_not_duplicate_tracks(void)
{
    static Output output;
    ScanStats stats;
    Library library;
    LibraryTrack track;
    char path[64];
    start_tree();
    tree_add("/image.mp3");
    tree_add("/a.cue");
    tree_add("/b.cue");
    tree.cue = "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n";
    CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(LIBRARY_OK,
                library_open(&library, (ByteSource){output_read, &output}, output.length));
    CHECK_EQUAL(1u, library_count(&library, LIBRARY_TRACKS));
    CHECK_EQUAL(1u, library_count(&library, LIBRARY_PLAYLISTS));
    CHECK(library_read_track(&library, 0, &track));
    CHECK(library_read_string(&library, track.cue_path, path, sizeof path));
    CHECK(strcmp(path, "a.cue") == 0);
}

static void unadmitted_and_cross_volume_references_keep_the_original(void)
{
    static const char *const SHEETS[] = {
        "FILE \"../image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \".hidden/image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \":internal/image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \"C:\\\\image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \"missing.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \"image.mp3\" BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:01:00\n",
    };
    static Output output;
    for (uint32_t index = 0; index < sizeof SHEETS / sizeof SHEETS[0]; index++) {
        ScanStats stats;
        Library library;
        LibraryTrack track;
        start_tree();
        tree_add("/image.mp3");
        tree_add("/.hidden/image.mp3");
        tree_add("/album.cue");
        tree.cue = SHEETS[index];
        CHECK_EQUAL(SCAN_OK, scan_tree(16 * 1024, &output, &stats));
        CHECK_EQUAL(LIBRARY_OK,
                    library_open(&library, (ByteSource){output_read, &output}, output.length));
        CHECK_EQUAL(1u, library_count(&library, LIBRARY_TRACKS));
        CHECK_EQUAL(0u, library_count(&library, LIBRARY_PLAYLISTS));
        CHECK(library_read_track(&library, 0, &track));
        CHECK_EQUAL(0u, track.cue_path);
    }
}

static void source_failure_after_claim_does_not_publish_a_partial_library(void)
{
    static Output output;
    ScanStats stats;
    start_tree();
    tree_add("/image.mp3");
    tree_add("/album.cue");
    tree.cue = "FILE \"image.mp3\" MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n";
    tree.fail_audio_at = 3;
    output.bytes[0] = 0xa5;
    CHECK_EQUAL(SCAN_CARD_UNREADABLE, scan_tree(16 * 1024, &output, &stats));
    CHECK_EQUAL(0u, output.length);
    CHECK_EQUAL(0xa5, output.bytes[0]);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(scanning_the_tag_fixtures_matches_the_pc_indexer),
        TEST_CASE(scanning_folders_and_playlists_matches_the_pc_indexer),
        TEST_CASE(left_out_folders_match_the_pc_indexer),
        TEST_CASE(a_folder_that_cannot_be_opened_leaves_the_next_ones_scanned),
        TEST_CASE(a_missing_music_root_says_so),
        TEST_CASE(internal_storage_scans_as_one_more_root_folder_like_the_pc_indexer),
        TEST_CASE(a_separate_listing_leaves_the_memory_to_the_builder),
        TEST_CASE(a_folder_bigger_than_the_listing_is_read_in_batches),
        TEST_CASE(many_sibling_folders_fit_a_small_listing),
        TEST_CASE(a_big_folder_nested_in_big_folders_is_read_in_batches),
        TEST_CASE(batches_build_the_same_library_as_one_whole_read),
        TEST_CASE(a_listing_at_an_odd_address_builds_the_same_library),
        TEST_CASE(title_scan_uses_the_filename_when_tags_have_no_title),
        TEST_CASE(newest_scan_keeps_the_source_date_for_cue_tracks),
        TEST_CASE(newest_scan_preserves_dates_in_batched_listings),
        TEST_CASE(a_valid_cue_replaces_the_image_and_an_invalid_one_does_not),
        TEST_CASE(overlapping_sheets_do_not_duplicate_tracks),
        TEST_CASE(unadmitted_and_cross_volume_references_keep_the_original),
        TEST_CASE(source_failure_after_claim_does_not_publish_a_partial_library),
        TEST_CASE(paths_must_fit_playback_on_both_volumes),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
