import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from ape_cases import cases, samples

DRIVER = Path(sys.argv[1]).resolve()
FIXTURES = Path(sys.argv[2]).resolve()


def run(source, output, *args):
    return subprocess.run([str(DRIVER), str(source), str(output), *map(str, args)],
                          capture_output=True)


def reject(source, output, *args):
    if output.exists():
        output.unlink()
    result = run(source, output, *args)
    assert result.returncode != 0, source.name
    assert not output.exists() or output.stat().st_size == 0, source.name


with tempfile.TemporaryDirectory() as directory:
    output = Path(directory) / 'decoded'
    for name, bits, channels, level, frames, rate, mode in cases():
        source = FIXTURES / (name + '.ape')
        expected = b''.join(struct.pack('<i', value << (32 - bits))
                            for value in samples(bits, channels, frames, mode))
        result = run(source, output, 0, frames, 97)
        assert result.returncode == 0, (name, result.stderr)
        assert output.read_bytes() == expected, name
        starts = [0, frames // 2, frames - 17]
        result = run(source, output, ','.join(map(str, starts)), 17, 113)
        assert result.returncode == 0, (name, result.stderr)
        assert output.read_bytes() == b''.join(expected[s * channels * 4:(s + 17) * channels * 4]
                                             for s in starts), name

    source = FIXTURES / 'large_packet.ape'
    assert source.stat().st_size > 131072
    result = run(source, output, 0, 40000, 4096, 1000)
    assert result.returncode != 0
    assert output.read_bytes() == b''

    data = bytearray(source.read_bytes())
    descriptor, header, seek, wav = struct.unpack_from('<4I', data, 8)
    data[descriptor + header + seek + wav] ^= 1
    damaged = Path(directory) / 'damaged.ape'
    damaged.write_bytes(data)
    result = run(damaged, output)
    assert result.returncode != 0
    assert output.read_bytes() == b''

    original = source.read_bytes()
    descriptor, header, seek, wav = struct.unpack_from('<4I', original, 8)
    audio = descriptor + header + seek + wav
    mutations = {
        'magic': (0, b'BAD!'),
        'version': (4, struct.pack('<H', 3980)),
        'descriptor_overflow': (8, struct.pack('<I', 0xffffffff)),
        'header_overflow': (12, struct.pack('<I', 0xffffffff)),
        'seek_length': (16, struct.pack('<I', 0)),
        'audio_high': (28, struct.pack('<I', 1)),
        'compression': (descriptor, struct.pack('<H', 6000)),
        'channels': (descriptor + 18, struct.pack('<H', 3)),
        'bits': (descriptor + 16, struct.pack('<H', 32)),
        'rate': (descriptor + 20, struct.pack('<I', 0)),
        'blocks': (descriptor + 4, struct.pack('<I', 0)),
        'final_blocks': (descriptor + 8, struct.pack('<I', 0xffffffff)),
        'frames': (descriptor + 12, struct.pack('<I', 0xffffffff)),
        'seek_offset': (descriptor + header, struct.pack('<I', len(original))),
        'entropy': (audio + 8, b'\xff' * 32),
    }
    for name, (offset, replacement) in mutations.items():
        data = bytearray(original)
        data[offset:offset + len(replacement)] = replacement
        damaged.write_bytes(data)
        reject(damaged, output)
    for size in (0, 51, audio + 1, len(original) - 5):
        damaged.write_bytes(original[:size])
        reject(damaged, output)
    for name in ('boundary_24bit_1ch', 'boundary_24bit_2ch',
                 'interim_boundary_24bit_1ch', 'interim_boundary_24bit_2ch'):
        data = bytearray((FIXTURES / (name + '.ape')).read_bytes())
        descriptor, header = struct.unpack_from('<II', data, 8)
        second = struct.unpack_from('<I', data, descriptor + header + 4)[0]
        data[second + 24] ^= 0xff
        damaged.write_bytes(data)
        reject(damaged, output, 73728)
    data = bytearray((FIXTURES / 'frame_boundary.ape').read_bytes())
    descriptor, header = struct.unpack_from('<II', data, 8)
    first = struct.unpack_from('<I', data, descriptor + header)[0]
    struct.pack_into('<I', data, descriptor + header + 4, first)
    damaged.write_bytes(data)
    reject(damaged, output)
    reject(source, output, 40001)
    print('APE corpus, exact seeks, CRC rejection and malformed-input checks passed')
