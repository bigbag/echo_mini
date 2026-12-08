#include "codec/ape_file.h"

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8);
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool read_exact(const ApeFile *file, uint32_t offset, uint8_t *out, uint32_t bytes)
{
    if (offset > file->size || bytes > file->size - offset) {
        return false;
    }
    while (bytes != 0) {
        if (file->input.cancelled && file->input.cancelled(file->input.context)) {
            return false;
        }
        size_t got = file->input.read(file->input.context, offset, out, bytes);
        if (file->input.cancelled && file->input.cancelled(file->input.context)) {
            return false;
        }
        if (got == 0 || got > bytes) {
            return false;
        }
        offset += (uint32_t)got;
        out += got;
        bytes -= (uint32_t)got;
    }
    return true;
}

static bool seek_entry(const ApeFile *file, uint32_t index, uint32_t *offset)
{
    uint8_t bytes[4];
    if (index >= file->frames || !read_exact(file, file->seek_offset + index * 4, bytes, 4)) {
        return false;
    }
    *offset = le32(bytes);
    return *offset >= file->audio_start && *offset < file->audio_end;
}

bool ape_file_open(ApeFile *file, ApeInput input, uint32_t size)
{
    *file = (ApeFile){.input = input, .size = size};
    uint8_t descriptor[52];
    uint8_t header[24];
    if (input.read == NULL || !read_exact(file, 0, descriptor, sizeof descriptor) ||
        descriptor[0] != 'M' || descriptor[1] != 'A' || descriptor[2] != 'C' ||
        descriptor[3] != ' ' || le16(descriptor + 4) != 3990) {
        return false;
    }
    uint32_t descriptor_bytes = le32(descriptor + 8);
    uint32_t header_bytes = le32(descriptor + 12);
    uint32_t seek_bytes = le32(descriptor + 16);
    uint32_t wav_bytes = le32(descriptor + 20);
    uint64_t audio_bytes = (uint64_t)le32(descriptor + 28) << 32 | le32(descriptor + 24);
    uint32_t tail_bytes = le32(descriptor + 32);
    uint64_t seek_offset = (uint64_t)descriptor_bytes + header_bytes;
    uint64_t audio_start = seek_offset + seek_bytes + wav_bytes;
    if (descriptor_bytes < sizeof descriptor || header_bytes < sizeof header ||
        audio_start > size || audio_bytes < 4 || audio_bytes > size - audio_start ||
        tail_bytes > size - audio_start - audio_bytes ||
        !read_exact(file, descriptor_bytes, header, sizeof header)) {
        return false;
    }
    file->config = (ApeConfig){.version = 3990,
                               .compression = le16(header),
                               .bits = le16(header + 16),
                               .channels = le16(header + 18)};
    file->blocks = le32(header + 4);
    file->final_blocks = le32(header + 8);
    file->frames = le32(header + 12);
    file->rate = le32(header + 20);
    if ((le16(header + 2) & ~32u) != 0 || file->config.compression < 1000 ||
        file->config.compression > 5000 || file->config.compression % 1000 != 0 ||
        (file->config.bits != 8 && file->config.bits != 16 && file->config.bits != 24) ||
        (file->config.channels != 1 && file->config.channels != 2) || file->rate == 0 ||
        file->blocks == 0 || file->blocks > 1179648 || file->frames == 0 ||
        file->final_blocks == 0 || file->final_blocks > file->blocks ||
        (uint64_t)file->frames * 4 > seek_bytes || seek_bytes % 4 != 0) {
        return false;
    }
    file->seek_offset = (uint32_t)seek_offset;
    file->audio_start = (uint32_t)audio_start;
    file->audio_end = (uint32_t)(audio_start + audio_bytes);
    file->samples = (uint64_t)(file->frames - 1) * file->blocks + file->final_blocks;
    uint32_t first;
    return seek_entry(file, 0, &first) && first == file->audio_start;
}

bool ape_file_frame(const ApeFile *file, uint32_t index, ApeFrame *frame)
{
    uint32_t first;
    uint32_t next = file->audio_end;
    if (!seek_entry(file, index, &first) ||
        (index + 1 < file->frames && !seek_entry(file, index + 1, &next)) || next <= first) {
        return false;
    }
    if (index != 0) {
        uint32_t previous;
        if (!seek_entry(file, index - 1, &previous) || previous >= first) {
            return false;
        }
    }
    uint32_t skip = (first - file->audio_start) & 3u;
    uint32_t offset = first - skip;
    uint64_t bytes = ((uint64_t)next - offset + 3) & ~UINT64_C(3);
    if (bytes > file->audio_end - offset) {
        return false;
    }
    *frame = (ApeFrame){.offset = offset,
                        .bytes = (uint32_t)bytes,
                        .skip = skip,
                        .samples = index + 1 == file->frames ? file->final_blocks : file->blocks};
    return true;
}
