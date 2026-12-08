import json
import struct
import wave
from pathlib import Path


def text_frame(name, text):
    body = b"\x03" + text.encode("utf-8")
    return name.encode("ascii") + struct.pack(">I", len(body)) + b"\0\0" + body


def make_wav(path, title, seconds):
    with wave.open(str(path), "wb") as audio:
        audio.setnchannels(1)
        audio.setsampwidth(1)
        audio.setframerate(8000)
        audio.writeframes(b"\x80" * (8000 * seconds))
    frames = b"".join(text_frame(name, text) for name, text in (
        ("TIT2", title), ("TPE1", "Echo Artist"), ("TALB", "Echo Album")))
    length = len(frames)
    size = bytes((length >> 21 & 127, length >> 14 & 127, length >> 7 & 127, length & 127))
    tag = b"ID3\x03\0\0" + size + frames
    chunk = b"id3 " + struct.pack("<I", len(tag)) + tag + b"\0" * (len(tag) & 1)
    with path.open("r+b") as audio:
        audio.seek(0, 2)
        audio.write(chunk)
        length = audio.tell()
        audio.seek(4)
        audio.write(struct.pack("<I", length - 8))


def build(output):
    files = []
    for folder, title, seconds in (
        ("A", "A usual song", 30),
        ("B", "A song with lyrics", 40),
        ("C", "A very long title for the preview without a cover", 50),
    ):
        name = f"demo_{folder}.wav"
        make_wav(output / name, title, seconds)
        files.append({"path": f"/{folder}/song.wav", "file": name})
    fixture = (Path(__file__).resolve().parents[1] / "tests/fixtures/tags/tagged.flac").read_bytes()
    start = fixture.index(b"\xff\xd8\xff")
    end = fixture.index(b"\xff\xd9", start) + 2
    (output / "demo_cover.jpg").write_bytes(fixture[start:end])
    files.append({"path": "/A/cover.jpg", "file": "demo_cover.jpg"})
    (output / "demo_lyrics.lrc").write_text(
        "[00:00.00]A song for the preview\n[00:10.00]A second line\n", encoding="utf-8")
    files.append({"path": "/B/song.lrc", "file": "demo_lyrics.lrc"})
    (output / "demo_files.json").write_text(json.dumps(files, indent=1) + "\n", encoding="utf-8")
