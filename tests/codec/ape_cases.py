import random

def cases():
    for bits in (8, 16, 24):
        for channels in (1, 2):
            for level in (1000, 2000, 3000, 4000, 5000):
                yield f'matrix_{bits}bit_{channels}ch_{level}', bits, channels, level, 4096, 44100, 'mixed'
    yield 'silence', 16, 2, 2000, 4096, 44100, 'silence'
    yield 'one_sided_silence', 16, 2, 2000, 4096, 44100, 'one_sided'
    yield 'pseudo_stereo', 16, 2, 2000, 4096, 44100, 'pseudo'
    yield 'large_packet', 24, 2, 2000, 40000, 44100, 'noise'
    yield 'frame_boundary', 16, 2, 2000, 74000, 44100, 'noise'
    yield 'high_rate', 24, 2, 2000, 4096, 192000, 'mixed'
    for channels in (1, 2):
        yield f'wrap_24bit_{channels}ch', 24, channels, 2000, 8192, 44100, 'noise'
        yield f'boundary_24bit_{channels}ch', 24, channels, 2000, 74000, 44100, 'late_noise'
        yield f'silence_24bit_{channels}ch', 24, channels, 2000, 4096, 44100, 'silence'
    yield 'pseudo_24bit', 24, 2, 2000, 8192, 44100, 'pseudo'
    yield 'one_sided_24bit', 24, 2, 2000, 4096, 44100, 'one_sided'
    for level in (2000, 4000, 5000):
        for channels, mode in ((1, 'noise'), (2, 'noise'), (2, 'pseudo')):
            yield f'interim_24bit_{channels}ch_{mode}_{level}', 24, channels, level, 8192, 44100, mode
    for channels in (1, 2):
        yield f'interim_boundary_24bit_{channels}ch', 24, channels, 2000, 74000, 44100, 'late_noise'


def samples(bits, channels, frames, mode):
    rng = random.Random(0x415045 + bits * 31 + channels)
    limit = 1 << (bits - 1)
    for i in range(frames):
        values = []
        for channel in range(channels):
            if mode == 'silence' or (mode == 'one_sided' and channel == 1) or (mode == 'late_noise' and i < 73728):
                value = 0
            elif mode == 'pseudo' and channel == 1:
                value = values[0]
            elif mode in ('noise', 'late_noise') or i % 8 >= 4:
                value = rng.randrange(-limit, limit)
            else:
                value = (0, limit - 1, -limit, ((i * 7919 + channel * 3571) % (2 * limit)) - limit)[i % 8]
            values.append(value)
            yield value


