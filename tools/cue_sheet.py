import re


COMMAND = re.compile(r'^\s*(\S+)(?:\s+(.*?))?\s*$')
FILE = re.compile(r'^(?:"([^"]+)"|(\S+))\s+(\S+)\s*$')
TIME = re.compile(r'^(\d+):(\d{2}):(\d{2})$')
MAX_FRAME = 0xFFFFFFFF


def text_value(value):
    value = value.strip()
    if value.startswith('"'):
        if len(value) < 2 or not value.endswith('"'):
            raise ValueError('unclosed quote')
        value = value[1:-1]
    if len(value.encode('utf-8')) > 255:
        raise ValueError('text too long')
    return value


def decode(data):
    if data.startswith((b'\xff\xfe', b'\xfe\xff')):
        return data.decode('utf-16')
    try:
        return data.decode('utf-8-sig')
    except UnicodeDecodeError:
        return data.decode('cp1252', errors='replace')


def parse(data):
    album, tracks = {}, []
    current_file = None
    current = None
    previous_number = 0
    file_serial = 0
    for line in decode(data).splitlines():
        if len(line.encode('utf-8')) > 1024:
            raise ValueError('line too long')
        match = COMMAND.match(line)
        if not match:
            continue
        command, value = match.group(1).upper(), match.group(2) or ''
        if command == 'FILE':
            if current_file is not None and current is None:
                raise ValueError('FILE has no tracks')
            match = FILE.fullmatch(value)
            if not match or match.group(3).upper() not in ('WAVE', 'MP3', 'AIFF'):
                raise ValueError('unsupported FILE')
            current_file = match.group(1) or match.group(2)
            if len(current_file.encode('utf-8')) > 255:
                raise ValueError('file path too long')
            file_serial += 1
            current = None
        elif command == 'TRACK':
            parts = value.split()
            if len(parts) != 2 or not parts[0].isascii() or not parts[0].isdigit() or parts[1].upper() != 'AUDIO':
                raise ValueError('unsupported TRACK')
            number = int(parts[0])
            if current_file is None or not previous_number < number <= 99:
                raise ValueError('invalid track number')
            current = {'file': current_file, 'file_serial': file_serial, 'number': number}
            tracks.append(current)
            previous_number = number
        elif command == 'INDEX':
            parts = value.split()
            if current is None or len(parts) != 2 or parts[0] not in ('00', '01'):
                raise ValueError('invalid INDEX')
            match = TIME.fullmatch(parts[1])
            if not match:
                raise ValueError('invalid time')
            minutes, seconds, frames = map(int, match.groups())
            frame = (minutes * 60 + seconds) * 75 + frames
            if seconds >= 60 or frames >= 75 or frame > MAX_FRAME or parts[0] in current:
                raise ValueError('invalid time')
            current[parts[0]] = frame
        elif command in ('TITLE', 'PERFORMER'):
            (current if current is not None else album)[command] = text_value(value)
        elif command == 'REM':
            parts = value.split(None, 1)
            if len(parts) == 2 and parts[0].upper() in ('GENRE', 'DATE', 'DISCNUMBER'):
                (current if current is not None else album)[parts[0].upper()] = text_value(parts[1])
    if current_file is not None and current is None:
        raise ValueError('FILE has no tracks')
    if not tracks or any('01' not in track for track in tracks):
        raise ValueError('missing track index')
    for index, track in enumerate(tracks):
        if '00' in track and track['00'] > track['01']:
            raise ValueError('invalid pregap')
        track['end'] = 0
        if index + 1 < len(tracks) and tracks[index + 1]['file_serial'] == track['file_serial']:
            next_track = tracks[index + 1]
            if next_track['01'] <= track['01'] or ('00' in next_track and next_track['00'] < track['01']):
                raise ValueError('descending index')
            track['end'] = next_track['01']
    return album, tracks
