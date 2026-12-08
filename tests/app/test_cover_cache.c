#include <string.h>

#include "check.h"
#include "engine/cover_cache.h"
#include "fake_hal.h"
#include "image/cover_image.h"
#include "memory_source.h"
#include "playback/media_memory.h"
#include "playback/play_queue.h"

static const uint8_t JPEG[] = {
    0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01,
    0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43, 0x00, 0x03, 0x02, 0x02, 0x03, 0x02, 0x02, 0x03,
    0x03, 0x03, 0x03, 0x04, 0x03, 0x03, 0x04, 0x05, 0x08, 0x05, 0x05, 0x04, 0x04, 0x05, 0x0a, 0x07,
    0x07, 0x06, 0x08, 0x0c, 0x0a, 0x0c, 0x0c, 0x0b, 0x0a, 0x0b, 0x0b, 0x0d, 0x0e, 0x12, 0x10, 0x0d,
    0x0e, 0x11, 0x0e, 0x0b, 0x0b, 0x10, 0x16, 0x10, 0x11, 0x13, 0x14, 0x15, 0x15, 0x15, 0x0c, 0x0f,
    0x17, 0x18, 0x16, 0x14, 0x18, 0x12, 0x14, 0x15, 0x14, 0xff, 0xdb, 0x00, 0x43, 0x01, 0x03, 0x04,
    0x04, 0x05, 0x04, 0x05, 0x09, 0x05, 0x05, 0x09, 0x14, 0x0d, 0x0b, 0x0d, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x10, 0x00, 0x10, 0x03, 0x01, 0x11, 0x00, 0x02,
    0x11, 0x01, 0x03, 0x11, 0x01, 0xff, 0xc4, 0x00, 0x15, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0xff, 0xc4, 0x00, 0x14,
    0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xff, 0xc4, 0x00, 0x16, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x09, 0xff, 0xc4, 0x00, 0x14, 0x11, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xda, 0x00, 0x0c, 0x03, 0x01, 0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3f, 0x00, 0x9d, 0x10,
    0xc6, 0xa9, 0x80, 0x00, 0x0f, 0xff, 0xd9};

static const uint8_t PNG[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
    0x44, 0x52, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x08, 0x02, 0x00, 0x00,
    0x00, 0x90, 0x91, 0x68, 0x36, 0x00, 0x00, 0x00, 0x18, 0x49, 0x44, 0x41, 0x54, 0x28,
    0xcf, 0x63, 0x64, 0xf8, 0xcf, 0x40, 0x12, 0x60, 0x22, 0x4d, 0xf9, 0xa8, 0x86, 0x51,
    0x0d, 0x43, 0x49, 0x03, 0x00, 0x3f, 0x2f, 0x01, 0x1f, 0x58, 0xe7, 0x35, 0x02, 0x00,
    0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

static const uint8_t PNG_FILTERS[] = "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44"
                                     "\x52\x00\x00\x00\x10\x00\x00\x00\x10"
                                     "\x08\x06\x00\x00\x00\x1f\xf3\xff\x61\x00\x00\x00\xeb\x49\x44"
                                     "\x41\x54\x78\xda\xc5\xd0\x91\x7a\x03"
                                     "\x41\x14\x40\xe1\xdb\x76\x61\xa0\xb0\x5f\xbf\xc0\x40\x60\x21"
                                     "\x70\x61\x61\x20\x30\xb0\x30\x10\x18"
                                     "\x08\x5c\x08\x0c\x04\x16\x02\x0b\x81\x85\xc2\xc5\xbe\xf9\x69"
                                     "\xda\x47\x48\x60\xe1\xe8\x81\x5f\x44"
                                     "\x84\x20\x1d\xbd\x04\xa2\x7c\x32\x48\x8f\xca\x8e\x24\x91\x2c"
                                     "\x7b\x8a\x0c\x54\x39\x60\xa2\x34\x19"
                                     "\x99\x25\xb1\xc8\x91\x55\x32\x2e\x13\x6f\x12\xba\xbf\x81\x3c"
                                     "\xdb\xfb\x63\x20\xaf\xf4\x21\x7d\xf8"
                                     "\xe9\xba\x4e\x9e\xee\xff\x24\xaf\xa4\x3b\x82\x46\x7a\xdd\x13"
                                     "\x75\x60\xd0\x03\xaa\x4a\xd2\x91\xac"
                                     "\x89\xa2\x47\xaa\x66\x4c\x27\x9a\x16\x66\x3d\xb1\x68\x65\xd5"
                                     "\x33\xae\xf6\x40\x4c\x71\x6b\xc4\xc3"
                                     "\xd7\xd6\x88\xa6\x04\x1b\xe9\x2d\x11\xed\xc8\x60\x19\xb5\x89"
                                     "\x64\x85\x6c\x27\x8a\x55\xaa\x9d\x31"
                                     "\x33\x9a\x5d\x98\xad\xb1\xd8\x95\xd5\x66\xdc\x6e\x0f\xc4\x36"
                                     "\x6e\x8d\x98\xf7\x5b\x23\xfa\x44\xf0"
                                     "\x42\xef\x27\xa2\x57\x06\x3f\xa3\x6e\x24\xbf\x90\xbd\x51\xfc"
                                     "\x4a\xf5\x19\xf3\x1b\xcd\x17\x66\xbf"
                                     "\xb3\xf8\xca\xea\xdf\xb8\x3b\xbf\x8b\xec\x7a\x26\x6f\x43\x80"
                                     "\x79\x00\x00\x00\x00\x49\x45\x4e\x44"
                                     "\xae\x42\x60\x82";

static const uint8_t PNG_ADAM7_16[] = "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44"
                                      "\x52\x00\x00\x00\x10\x00\x00\x00\x10"
                                      "\x10\x06\x00\x00\x01\x38\x64\x13\xb4\x00\x00\x01\xe5\x49\x44"
                                      "\x41\x54\x78\xda\xe5\x53\x2d\x53\x25"
                                      "\x31\x10\x9c\x3b\xb6\xa8\x11\x4f\x4c\x51\x88\x08\x44\xc4\x13"
                                      "\x11\x88\x08\x44\x04\x62\x05\x22\x02"
                                      "\x31\x02\x31\x02\x11\x81\x58\xf9\xe4\x4a\xfe\xf9\xdc\xeb\xe4"
                                      "\x16\xb8\xba\xba\xe2\x5e\x71\x05\xe2"
                                      "\x46\x6c\xa7\xb2\xc9\x7c\x74\xba\x89\x7a\xb8\xcf\x33\x51\x8c"
                                      "\xee\xdf\x88\xe6\x19\x8b\xb1\x41\xe3"
                                      "\x23\xe2\xde\x1a\x51\xce\xc7\x13\x31\xce\x33\x16\x2f\x27\x00"
                                      "\x38\x11\x7b\xe0\x47\x8c\x38\xd0\x1a"
                                      "\x8e\xf6\x9c\xad\x61\x63\xa4\xda\x52\xbe\x62\xff\x30\xbb\xe7"
                                      "\x4c\x14\x82\xbb\x2a\x51\x4a\xee\x87"
                                      "\x03\x51\x29\xc7\x0c\x22\x31\xe2\xc7\x9f\x32\x7c\x1f\x3d\x6c"
                                      "\xbd\xfc\x8e\x67\xcc\xf3\xbc\xdf\x3f"
                                      "\x3f\x4b\x0f\xdc\xfa\x15\x7b\x17\xe8\x61\x6c\xa0\x94\x08\x4a"
                                      "\xe6\x8c\xe2\x98\x4a\x04\x3d\xa9\x8a"
                                      "\x8c\xe9\x44\xd0\xdb\xe1\x20\xf2\x73\xca\x9c\x71\x61\x0c\xb3"
                                      "\x0d\xf5\xf7\xf8\xee\x0c\xef\xce\x48"
                                      "\x54\x2b\x66\x64\x16\xd9\xed\x90\xf5\x34\xec\x6d\x4c\x93\x7b"
                                      "\x08\x44\xbb\x9d\x7b\x4a\x44\x97\x97"
                                      "\xee\xa5\x10\x5d\x5d\xb9\xd7\x4a\xb4\xdf\xbb\x9b\x11\x5d\x5f"
                                      "\xbb\x2f\x0b\xd1\xcd\x8d\xfb\xba\x12"
                                      "\xdd\xde\x1e\x39\x18\x99\x3e\xc4\x01\x5e\x61\x7b\x8d\xd3\xf1"
                                      "\x6c\x9a\x62\xbc\xb8\x00\x07\x08\x64"
                                      "\x3d\x0d\xa7\xd7\x8c\xa3\xa5\x93\x91\x59\x15\xe4\x84\xa0\x0a"
                                      "\x72\x52\x52\x05\x39\xa5\xa8\xde\xdd"
                                      "\x81\x44\xd5\xfb\x7b\x90\xa8\xfa\xf0\x00\x12\x55\x1f\x1f\x41"
                                      "\xa2\xea\xd3\x53\x27\xb1\x35\x5c\xfc"
                                      "\x32\x12\xfb\x10\xd0\xc1\x20\x05\x9d\x30\xe3\x59\x43\xc0\x03"
                                      "\xc3\x1b\xcc\xd0\x45\x4a\xcc\xc3\x23"
                                      "\xcc\xd0\x47\x29\xcc\xc3\x2b\xcc\xd0\x49\xad\xcc\xc3\x33\xcc"
                                      "\xa0\xc4\x8c\x79\x78\x87\x19\x13\x2e"
                                      "\x0b\xf3\xf0\x10\x33\x28\x5a\x57\xd8\xb4\x7b\x29\x04\x14\x1c"
                                      "\x82\xdc\x84\xf9\x79\xf8\x0f\x28\xfc"
                                      "\xa0\x8e\x61\x34\xe8\x78\x9a\x98\xcf\xcf\xd1\xd5\x27\xe3\x5b"
                                      "\x1f\x80\x92\x2f\x40\x33\x88\x86\xd9"
                                      "\x0c\xa2\x11\x31\x83\x68\x42\x30\x83\x68\x62\x34\x83\x68\x52"
                                      "\x32\x83\x68\x72\x36\x83\xbf\x4a\x31"
                                      "\xab\x15\x22\x34\x83\xcf\x6a\x85\xd3\x20\x42\x33\xf8\xcd\x7a"
                                      "\x40\x84\x66\xf0\xdd\xb2\x98\xb5\x06"
                                      "\x11\x9a\xc1\x7f\xeb\x6a\xb6\x2c\x5d\x84\xcb\x82\x82\xff\xad"
                                      "\x08\x7f\x00\x8c\x85\x12\xd3\x05\x52"
                                      "\xf1\x46\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82";

static const uint8_t PNG_PACKED[] = "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44"
                                    "\x52\x00\x00\x00\x10\x00\x00\x00\x10"
                                    "\x02\x00\x00\x00\x01\x07\x2f\x88\x8a\x00\x00\x00\x57\x49\x44"
                                    "\x41\x54\x78\xda\x35\xcb\xa1\x11\xc0"
                                    "\x20\x10\x44\xd1\x7f\x77\xb4\x83\x4a\x0b\x69\x21\x26\x05\xa0"
                                    "\xf0\xb4\x80\x8c\x46\x22\x10\x14\x42"
                                    "\x17\xf4\x92\x8b\xc8\x9b\x59\xb1\xb3\xb3\x20\xf0\x67\xca\x54"
                                    "\xec\xa2\x56\xa9\x28\xd8\x09\xa5\xc8"
                                    "\x46\x5b\xb3\x7e\x84\x06\x7b\x4b\x41\x53\x22\x3b\x59\xfe\xd3"
                                    "\xe1\xec\x89\x31\x86\xe1\x95\xe5\x24"
                                    "\x7f\xc3\xed\x5e\x8f\xd0\x16\xd1\x4b\x53\x28\x43\x00\x00\x00"
                                    "\x00\x49\x45\x4e\x44\xae\x42\x60\x82";

static const uint8_t PNG_WIDE[] =
    "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52"
    "\x00\x00\x36\xb0\x00\x00\x00\x02\x08\x00\x00\x00\x00\x1d\x01\x88"
    "\xa3\x00\x00\x00\x37\x49\x44\x41\x54\x78\xda\xed\xc1\x41\x11\x00"
    "\x00\x08\x03\x20\xcf\x64\x46\x5b\x74\x4b\xec\x09\xcc\x01\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x40\xc1\x06\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x0a\x1e\x37\x40\x06\x6a"
    "\x3a\xc5\x2c\x3f\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82";

static const uint8_t PNG_BAD_FILTER[] =
    "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x01\x00\x00\x00"
    "\x01"
    "\x08\x00\x00\x00\x00\x3a\x7e\x9b\x55\x00\x00\x00\x0a\x49\x44\x41\x54\x78\x9c\x63\x65\x00\x00"
    "\x00"
    "\x0c\x00\x06\x8e\x6d\x33\x7f\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82";

static CoverCache cache;
static uint8_t ogg[512];
static union {
    uint64_t alignment;
    uint8_t bytes[21760];
} scratch;
static union {
    uint64_t alignment;
    uint8_t bytes[75264];
} pixels;

static ImageSource image_source(MemorySource *memory)
{
    ByteSource source = memory_source(memory);
    return (ImageSource){source.read, source.context, 0, memory->size};
}

static void split_workspace_decodes_jpeg_and_png(void)
{
    CoverImageMemory memory = {pixels.bytes, sizeof pixels.bytes, scratch.bytes,
                               sizeof scratch.bytes};
    ImageSource jpeg = image_source(&(MemorySource){.bytes = JPEG, .size = sizeof JPEG});
    CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(jpeg, memory, NULL));
    const uint16_t *output = (const uint16_t *)pixels.bytes;
    CHECK((output[56 * 112 + 56] & 0xf800) >= 0xe800);

    ImageSource png = image_source(&(MemorySource){.bytes = PNG, .size = sizeof PNG});
    CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(png, memory, NULL));
    CHECK_EQUAL(0x07e0, output[56 * 112 + 56]);
}

static void png_uses_both_arena_spans(void)
{
    static union {
        uint64_t alignment;
        uint8_t bytes[12000];
    } spill;
    CoverImageMemory memory = {pixels.bytes, 25088 + 40000, spill.bytes, sizeof spill.bytes};
    ImageSource png = image_source(&(MemorySource){.bytes = PNG, .size = sizeof PNG});
    CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(png, memory, NULL));
    CHECK_EQUAL(0x07e0, ((const uint16_t *)pixels.bytes)[56 * 112 + 56]);
    memory.scratch_size = 0;
    CHECK_EQUAL(COVER_IMAGE_NO_MEMORY, cover_image_decode_full(png, memory, NULL));
}

static void split_workspace_rejects_insufficient_memory(void)
{
    CoverImageMemory memory = {pixels.bytes, sizeof pixels.bytes - 1, scratch.bytes,
                               sizeof scratch.bytes};
    ImageSource jpeg = image_source(&(MemorySource){.bytes = JPEG, .size = sizeof JPEG});
    CHECK_EQUAL(COVER_IMAGE_NO_MEMORY, cover_image_decode_full(jpeg, memory, NULL));
    memory.pixels_size = sizeof pixels.bytes;
    memory.scratch_size = 0;
    CHECK_EQUAL(COVER_IMAGE_NO_MEMORY, cover_image_decode_full(jpeg, memory, NULL));
    ImageSource png = image_source(&(MemorySource){.bytes = PNG, .size = sizeof PNG});
    memory.pixels_size = 25087;
    CHECK_EQUAL(COVER_IMAGE_NO_MEMORY, cover_image_decode_full(png, memory, NULL));
}

static void png_filters_and_adam7_preserve_pixels(void)
{
    const uint8_t *fixtures[] = {PNG_FILTERS, PNG_ADAM7_16};
    const uint32_t lengths[] = {sizeof PNG_FILTERS - 1, sizeof PNG_ADAM7_16 - 1};
    CoverImageMemory memory = {pixels.bytes, sizeof pixels.bytes, scratch.bytes,
                               sizeof scratch.bytes};
    for (uint32_t fixture = 0; fixture < 2; fixture++) {
        ImageSource source =
            image_source(&(MemorySource){.bytes = fixtures[fixture], .size = lengths[fixture]});
        CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(source, memory, NULL));
        const uint16_t *output = (const uint16_t *)pixels.bytes;
        for (uint32_t y = 0; y < 16; y++) {
            for (uint32_t x = 0; x < 16; x++) {
                uint16_t expected = (uint16_t)((x << 11) | (y << 6) | ((x + y) / 2));
                CHECK_EQUAL(expected, output[(y * 7 + 3) * 112 + x * 7 + 3]);
            }
        }
    }
    ImageSource packed =
        image_source(&(MemorySource){.bytes = PNG_PACKED, .size = sizeof PNG_PACKED - 1});
    CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(packed, memory, NULL));
    const uint16_t *output = (const uint16_t *)pixels.bytes;
    CHECK_EQUAL(0xffff, output[59 * 112 + 52]);
    CHECK_EQUAL(0, output[59 * 112 + 59]);
}

static void wide_png_rows_decode_across_inflate_flushes(void)
{
    CoverImageMemory memory = {pixels.bytes, sizeof pixels.bytes, scratch.bytes,
                               sizeof scratch.bytes};
    ImageSource source =
        image_source(&(MemorySource){.bytes = PNG_WIDE, .size = sizeof PNG_WIDE - 1});
    CHECK_EQUAL(COVER_IMAGE_OK, cover_image_decode_full(source, memory, NULL));
    const uint16_t *output = (const uint16_t *)pixels.bytes;
    CHECK_EQUAL(0x4208, output[20 * 112 + 56]);
    CHECK_EQUAL(0xc618, output[80 * 112 + 56]);
    ImageSource bad =
        image_source(&(MemorySource){.bytes = PNG_BAD_FILTER, .size = sizeof PNG_BAD_FILTER - 1});
    CHECK_EQUAL(COVER_IMAGE_CORRUPT, cover_image_decode_full(bad, memory, NULL));
}

static void arena_spill_preserves_allocations_and_rejects_overflow(void)
{
    union {
        uint64_t alignment;
        uint8_t bytes[16];
    } first, second;
    ImageArena arena = image_arena_make(first.bytes, sizeof first.bytes);
    image_arena_set_spill(&arena, second.bytes, sizeof second.bytes);
    uint8_t *one = image_arena_take(&arena, 16);
    uint8_t *two = image_arena_take(&arena, 8);
    CHECK(one != NULL && two != NULL);
    if (one == NULL || two == NULL) {
        return;
    }
    memset(one, 0x5a, 16);
    memset(two, 0xa5, 8);
    CHECK(image_arena_take(&arena, UINT32_MAX) == NULL);
    CHECK_EQUAL(0x5a, one[0]);
    CHECK_EQUAL(0x5a, one[15]);
    CHECK_EQUAL(0xa5, two[0]);
    CHECK_EQUAL(0xa5, two[7]);
}

static FileTrack track(const char *path)
{
    FileTrack file = {0};
    strcpy(file.path, path);
    return file;
}

static void setup(void)
{
    fake_hal_reset();
    cover_cache_open(&cache, scratch.bytes, sizeof scratch.bytes);
}

static uint16_t center(const FileTrack *file)
{
    Image image = {0};
    CHECK_EQUAL(COVER_LOADED, cover_cache_full(&cache, file, &image));
    CHECK_EQUAL(112, image.width);
    CHECK_EQUAL(112, image.height);
    return image.pixels != NULL ? image.pixels[56 * 112 + 56] : 0;
}

static void embedded_jpeg_precedes_sibling_png(void)
{
    setup();
    FileTrack file = track("/one/song.flac");
    file.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .offset = 0, .length = sizeof JPEG};
    fake_hal_add_file(file.path, JPEG, sizeof JPEG);
    CHECK(hal_audio_play(file.path, 0, 1, (AudioRange){0}));
    fake_hal_add_file("/one/cover.png", PNG, sizeof PNG);
    fake_hal_add_directory_entry("/one", "cover.png", false, false);
    CHECK(cover_cache_load_full(&cache, &file));
    CHECK((center(&file) & 0xf800) >= 0xe800);
    CHECK((center(&file) & 0x07e0) < 0x0100);
    CHECK(fake_hal_audio_owns_memory());
    CHECK(fake_hal_audio_service_count() > 0);
}

static void sibling_names_keep_existing_priority(void)
{
    setup();
    FileTrack file = track("/one/song.flac");
    fake_hal_add_file("/one/Folder.JPG", JPEG, sizeof JPEG);
    fake_hal_add_file("/one/COVER.PNG", PNG, sizeof PNG);
    fake_hal_add_directory_entry("/one", "Folder.JPG", false, false);
    fake_hal_add_directory_entry("/one", "COVER.PNG", false, false);
    CHECK(cover_cache_load_full(&cache, &file));
    CHECK_EQUAL(0x07e0, center(&file));
}

static void put32(uint8_t *p, uint32_t n)
{
    p[0] = (uint8_t)(n >> 24);
    p[1] = (uint8_t)(n >> 16);
    p[2] = (uint8_t)(n >> 8);
    p[3] = (uint8_t)n;
}

static void base64_flac_picture_decodes_across_ogg_page(void)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t block[128] = {0};
    put32(block, 3);
    put32(block + 28, sizeof PNG);
    memcpy(block + 32, PNG, sizeof PNG);
    size_t count = 32 + sizeof PNG;
    memset(ogg, 0, sizeof ogg);
    memcpy(ogg, "OggS", 4);
    ogg[26] = 1;
    ogg[27] = 1;
    memcpy(ogg + 29, "OggS", 4);
    ogg[55] = 1;
    size_t encoded = (count + 2) / 3 * 4;
    uint8_t text[192];
    for (size_t i = 0, j = 0; i < count; i += 3, j += 4) {
        uint32_t value = (uint32_t)block[i] << 16;
        if (i + 1 < count) {
            value |= (uint32_t)block[i + 1] << 8;
        }
        if (i + 2 < count) {
            value |= block[i + 2];
        }
        text[j] = (uint8_t)alphabet[value >> 18];
        text[j + 1] = (uint8_t)alphabet[(value >> 12) & 63];
        text[j + 2] = (uint8_t)(i + 1 < count ? alphabet[(value >> 6) & 63] : '=');
        text[j + 3] = (uint8_t)(i + 2 < count ? alphabet[value & 63] : '=');
    }
    ogg[56] = 80;
    memcpy(ogg + 57, text, 80);
    memcpy(ogg + 137, "OggS", 4);
    ogg[163] = 1;
    ogg[164] = (uint8_t)(encoded - 80);
    memcpy(ogg + 165, text + 80, encoded - 80);
    setup();
    FileTrack file = track("/one/song.ogg");
    file.picture = (TagPicture){.kind = TAG_PICTURE_BASE64_FLAC_BLOCK, .length = (uint32_t)encoded};
    fake_hal_add_file(file.path, ogg, (uint32_t)(85 + encoded));
    CHECK(cover_cache_load_full(&cache, &file));
    CHECK_EQUAL(0x07e0, center(&file));
    static uint8_t flac[196];
    memcpy(flac, "fLaC", 4);
    memcpy(flac + 4, text, encoded);
    setup();
    file = track("/one/song.flac");
    file.picture = (TagPicture){
        .kind = TAG_PICTURE_BASE64_FLAC_BLOCK, .offset = 4, .length = (uint32_t)encoded};
    fake_hal_add_file(file.path, flac, (uint32_t)(4 + encoded));
    CHECK(cover_cache_load_full(&cache, &file));
    CHECK_EQUAL(0x07e0, center(&file));
}

static void switching_paths_cannot_display_stale_art(void)
{
    setup();
    FileTrack first = track("/one/song.flac");
    FileTrack second = track("/two/song.flac");
    first.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .length = sizeof JPEG};
    fake_hal_add_file(first.path, JPEG, sizeof JPEG);
    CHECK(cover_cache_load_full(&cache, &first));
    Image image = {0};
    CHECK_EQUAL(COVER_EMPTY, cover_cache_full(&cache, &second, &image));
    CHECK(cover_cache_load_full(&cache, &second));
    CHECK_EQUAL(COVER_MISSING, cover_cache_full(&cache, &second, &image));
    CHECK_EQUAL(COVER_EMPTY, cover_cache_full(&cache, &first, &image));
}

static void corrupt_embedded_art_keeps_playback_and_does_not_use_lower_priority_art(void)
{
    setup();
    FileTrack file = track("/one/song.flac");
    static const uint8_t bad[] = {0xff, 0xd8, 0x00};
    file.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .length = sizeof bad};
    fake_hal_add_file(file.path, bad, sizeof bad);
    fake_hal_add_file("/one/cover.png", PNG, sizeof PNG);
    fake_hal_add_directory_entry("/one", "cover.png", false, false);
    CHECK(hal_audio_play(file.path, 0, 1, (AudioRange){0}));
    CHECK(cover_cache_load_full(&cache, &file));
    Image image = {0};
    CHECK_EQUAL(COVER_MISSING, cover_cache_full(&cache, &file, &image));
    CHECK(strcmp(file.path, fake_hal_audio_playing_path()) == 0);
    CHECK(fake_hal_audio_owns_memory());
}

static void changed_picture_on_same_path_invalidates_old_art(void)
{
    setup();
    FileTrack file = track("/one/song.flac");
    file.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .length = sizeof JPEG};
    fake_hal_add_file(file.path, JPEG, sizeof JPEG);
    CHECK(cover_cache_load_full(&cache, &file));
    CHECK((center(&file) & 0xf800) >= 0xe800);
    file.modified++;
    Image image = {0};
    CHECK_EQUAL(COVER_EMPTY, cover_cache_full(&cache, &file, &image));
}

static void queue_caches_survive_cover_decode_eviction(void)
{
    static const uint8_t audio[] = {0};
    static const uint8_t cue[] = "FILE \"1.mp3\" MP3\n"
                                 " TRACK 01 AUDIO\n TITLE \"First\"\n INDEX 01 00:00:00\n"
                                 " TRACK 02 AUDIO\n TITLE \"Second\"\n INDEX 01 00:01:00\n"
                                 " TRACK 03 AUDIO\n TITLE \"Third\"\n INDEX 01 00:02:00\n";
    static const uint8_t list[] = "1.mp3\n2.mp3\n3.mp3\n";
    static uint16_t saved[COVER_FULL_PIXELS];
    setup();
    fake_hal_add_file("/Album/1.mp3", audio, sizeof audio);
    fake_hal_add_file("/Album/2.mp3", audio, sizeof audio);
    fake_hal_add_file("/Album/3.mp3", audio, sizeof audio);
    fake_hal_add_directory_entry("/Album", "1.mp3", false, false);
    fake_hal_add_directory_entry("/Album", "2.mp3", false, false);
    fake_hal_add_directory_entry("/Album", "3.mp3", false, false);
    fake_hal_add_file("/Album/good.cue", cue, sizeof cue - 1);
    fake_hal_add_file("/Album/list.m3u", list, sizeof list - 1);
    fake_hal_add_file("/cover.jpg", JPEG, sizeof JPEG);
    FileTrack art = track("/cover.jpg");
    art.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .length = sizeof JPEG};
    PlayQueue queue;
    FileTrack selected;
    Image image;

    CHECK(play_queue_open(&queue, "/Album/good.cue", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
    CHECK(strcmp(selected.title, "Second") == 0);
    CHECK(cover_cache_load_full(&cache, &art));
    CHECK_EQUAL(COVER_LOADED, cover_cache_full(&cache, &art, &image));
    memcpy(saved, image.pixels, sizeof saved);
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){2}, &selected));
    CHECK(strcmp(selected.title, "Third") == 0);
    CHECK_EQUAL(150, selected.range.start_cd_frame);
    CHECK(memcmp(saved, image.pixels, sizeof saved) == 0);

    CHECK(play_queue_browse(&queue, "/Album/list.m3u"));
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
    art.modified++;
    CHECK(cover_cache_load_full(&cache, &art));
    CHECK_EQUAL(COVER_LOADED, cover_cache_full(&cache, &art, &image));
    memcpy(saved, image.pixels, sizeof saved);
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){2}, &selected));
    CHECK(strcmp(selected.path, "/Album/3.mp3") == 0);
    CHECK(memcmp(saved, image.pixels, sizeof saved) == 0);

    CHECK(play_queue_open(&queue, "/Album/1.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
    art.modified++;
    CHECK(cover_cache_load_full(&cache, &art));
    CHECK_EQUAL(COVER_LOADED, cover_cache_full(&cache, &art, &image));
    memcpy(saved, image.pixels, sizeof saved);
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){2}, &selected));
    CHECK(strcmp(selected.path, "/Album/3.mp3") == 0);
    CHECK(memcmp(saved, image.pixels, sizeof saved) == 0);

    const FolderOrder orders[] = {FOLDER_ORDER_TAGS, FOLDER_ORDER_TITLE};
    for (unsigned i = 0; i < sizeof orders / sizeof orders[0]; i++) {
        CHECK(play_queue_open(&queue, "/Album/1.mp3", 0, orders[i], SHUFFLE_OFF, 0));
        CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
        art.modified++;
        CHECK(cover_cache_load_full(&cache, &art));
        CHECK_EQUAL(COVER_LOADED, cover_cache_full(&cache, &art, &image));
        memcpy(saved, image.pixels, sizeof saved);
        int opens = fake_hal_file_open_count();
        CHECK(play_queue_track_at(&queue, (PlayQueueCursor){2}, &selected));
        CHECK(strcmp(selected.path, "/Album/3.mp3") == 0);
        CHECK_EQUAL(opens + 1, fake_hal_file_open_count());
        CHECK(memcmp(saved, image.pixels, sizeof saved) == 0);
    }

    MediaDecodeState state;
    CHECK(media_memory_decode_begin(&state) != NULL);
    CHECK(media_memory_decode_begin(&state) == NULL);
    CHECK(!play_queue_open(&queue, "/Album/1.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(!play_queue_browse(&queue, "/Album/list.m3u"));
    CHECK(!play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
    media_memory_decode_end(&state);
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &selected));
    CHECK(strcmp(selected.path, "/Album/2.mp3") == 0);
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/1.mp3") == 0);
    CHECK(memcmp(saved, image.pixels, sizeof saved) == 0);

    static const uint8_t bad_jpeg[] = {0xff, 0xd8, 0x00};
    fake_hal_add_file("/bad.jpg", bad_jpeg, sizeof bad_jpeg);
    FileTrack bad = track("/bad.jpg");
    bad.picture = (TagPicture){.kind = TAG_PICTURE_RAW, .length = sizeof bad_jpeg};
    CHECK(cover_cache_load_full(&cache, &bad));
    CHECK_EQUAL(COVER_MISSING, cover_cache_full(&cache, &bad, &image));
    int opens = fake_hal_file_open_count();
    CHECK(play_queue_track_at(&queue, (PlayQueueCursor){2}, &selected));
    CHECK(strcmp(selected.path, "/Album/3.mp3") == 0);
    CHECK_EQUAL(opens + 1, fake_hal_file_open_count());
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(split_workspace_decodes_jpeg_and_png),
        TEST_CASE(png_uses_both_arena_spans),
        TEST_CASE(split_workspace_rejects_insufficient_memory),
        TEST_CASE(arena_spill_preserves_allocations_and_rejects_overflow),
        TEST_CASE(queue_caches_survive_cover_decode_eviction),
        TEST_CASE(png_filters_and_adam7_preserve_pixels),
        TEST_CASE(wide_png_rows_decode_across_inflate_flushes),
        TEST_CASE(embedded_jpeg_precedes_sibling_png),
        TEST_CASE(sibling_names_keep_existing_priority),
        TEST_CASE(base64_flac_picture_decodes_across_ogg_page),
        TEST_CASE(switching_paths_cannot_display_stale_art),
        TEST_CASE(corrupt_embedded_art_keeps_playback_and_does_not_use_lower_priority_art),
        TEST_CASE(changed_picture_on_same_path_invalidates_old_art),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
