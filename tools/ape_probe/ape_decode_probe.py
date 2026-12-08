import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/codec'))
from ape_cases import cases, samples

MAGIC = 0x31444341
NAMES = [f'matrix_24bit_2ch_{level}' for level in (1000, 2000, 3000, 4000, 5000)] + [
    'matrix_8bit_1ch_2000', 'matrix_16bit_2ch_2000', 'interim_24bit_2ch_noise_2000',
    'large_packet', 'corrupt_24bit']
OPERATIONS = [(i, 0, 0) for i in range(9)] + [
    (4, 0, 1537), (7, 0, 1537), (8, 0, 33001), (9, 0, 0), (8, 1, 0),
    (7, 2, 0), (1, 0, 0)]
FIELDS = ('status', 'config', 'rate', 'samples', 'hash', 'first_us', 'total_us',
          'cancel_us', 'hifi_jobs', 'interim_polls', 'mode_mask', 'backend_result', 'stop_result')


def checksum(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def expectations():
    metadata = {item[0]: item for item in cases()}
    result = []
    for fixture, cancel, seek in OPERATIONS:
        name = NAMES[fixture]
        _, bits, channels, level, frames, rate, mode = metadata[
            'matrix_24bit_2ch_2000' if fixture == 9 else name]
        pcm = b''.join(struct.pack('<i', value << (32 - bits))
                       for value in samples(bits, channels, frames, mode))
        pcm = pcm[seek * channels * 4:]
        result.append(dict(name=name, cancel=cancel, seek=seek, bits=bits, channels=channels,
                           compression=level, rate=rate, samples=frames - seek,
                           hash=checksum(pcm), pcm_sha256=hashlib.sha256(pcm).hexdigest()))
    return result


def prepare(directory):
    directory.mkdir(parents=True, exist_ok=True)
    for index, name in enumerate(NAMES):
        source = 'matrix_24bit_2ch_2000' if index == 9 else name
        data = bytearray((ROOT / 'tests/fixtures/ape' / (source + '.ape')).read_bytes())
        if index == 9:
            descriptor, header, seek, wav = struct.unpack_from('<4I', data, 8)
            data[descriptor + header + seek + wav] ^= 1
        (directory / f'T{index:02d}.APE').write_bytes(data)
    return {'cases': expectations(), 'files': {
        path.name: hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted(directory.glob('T??.APE'))}}


def parse(data):
    if len(data) != 1024:
        raise ValueError('report must contain 1024 bytes')
    if checksum(data[:-4]) != struct.unpack_from('<I', data, 1020)[0]:
        raise ValueError('report checksum differs')
    magic, version, state, clock, core1, count, completed, workspace = struct.unpack_from('<8I', data)
    if (magic, version, state, count, completed) != (MAGIC, 1, 2, 16, 16):
        raise ValueError('report is not a completed full-decoder run')
    if clock != 200 or core1 != 200 or not 4096 < workspace <= 57344:
        raise ValueError('clock or workspace differs from the diagnostic contract')
    results = []
    problems = []
    for index, expected in enumerate(expectations()):
        item = dict(zip(FIELDS, struct.unpack_from('<13I', data, 32 + index * 52)))
        item.update(index=index, name=expected['name'], seek=expected['seek'])
        desired_status = 4 if expected['cancel'] else 3 if index == 12 else 2
        config = expected['compression'] | (expected['bits'] << 16) | (expected['channels'] << 24)
        valid = (item['status'] == desired_status and item['config'] == config and
                 item['rate'] == expected['rate'] and item['backend_result'] == 0 and
                 item['stop_result'] == 0 and item['total_us'] > 0)
        if desired_status == 2:
            valid &= (item['samples'] == expected['samples'] and item['hash'] == expected['hash'] and
                      0 < item['first_us'] <= item['total_us'] and item['cancel_us'] == 0 and
                      item['mode_mask'] == (2 if expected['name'].startswith('interim_') else 1))
            valid &= item['hifi_jobs'] > 0 if expected['compression'] != 1000 else item['hifi_jobs'] == 0
            item['audio_us'] = expected['samples'] * 1000000 / expected['rate']
            item['realtime_including_crc_io_hash'] = item['total_us'] <= item['audio_us']
        else:
            valid &= item['samples'] == 0 and item['first_us'] == 0
            if expected['cancel']:
                valid &= 0 < item['cancel_us'] <= 250000
                valid &= item['hifi_jobs'] > 0 if expected['cancel'] == 1 else item['interim_polls'] >= 4
            else:
                valid &= item['cancel_us'] == 0
        item['verified'] = bool(valid)
        if not valid:
            problems.append(index)
        results.append(item)
    return dict(hardware_verified=not problems, failed_cases=problems, clock_mhz=clock,
                core1_mhz=core1, workspace_bytes=workspace, cases=results)


def main():
    parser = argparse.ArgumentParser()
    command = parser.add_subparsers(dest='command', required=True)
    command.add_parser('prepare').add_argument('directory', type=Path)
    command.add_parser('read').add_argument('report', type=Path)
    args = parser.parse_args()
    if args.command == 'prepare':
        result = prepare(args.directory)
    else:
        result = parse(args.report.read_bytes())
    print(json.dumps(result, indent=2))
    return 0 if result.get('hardware_verified', True) else 1


if __name__ == '__main__':
    raise SystemExit(main())
