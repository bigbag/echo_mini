import argparse
import sys
from pathlib import Path

from library_index import RawPlaylist, TrackInfo, build_library, encode_library

FIXTURE_DURATION_MS = 60000


def make_track(path, title, artist, album_artist, album, genre, year, disc, number):
    return TrackInfo(path=path, title=title, artist=artist, album_artist=album_artist,
                     album=album, genre=genre, year=year, disc=disc, number=number,
                     duration_ms=FIXTURE_DURATION_MS)


FIXTURE_TRACKS = [
    make_track("AC DC/Back In Black/1-02 - Shoot to Thrill.flac", "Shoot to Thrill", "AC/DC",
               "AC/DC", "Back In Black", "Metal", 1980, 1, 2),
    make_track("AC DC/Back In Black/1-01 - Hells Bells.flac", "Hells Bells", "AC/DC", "AC/DC",
               "Back In Black", "Metal", 1980, 1, 1),
    make_track("AC DC/High Voltage/1-01 - Long Way.flac", "It's a Long Way to the Top", "AC/DC",
               "AC/DC", "High Voltage", "Metal", 1976, 1, 1),
    make_track("Björk/Homogenic/02 - Jóga.flac", "Jóga", "Björk", "Björk", "Homogenic",
               "Electronic", 1997, 1, 2),
    make_track("Björk/Homogenic/01 - Hunter.flac", "Hunter", "Björk", "Björk", "Homogenic",
               "Electronic", 1997, 1, 1),
    make_track("Various Artists/The Best of Something/01 - Help!.flac", "Help!", "The Beatles",
               "Various Artists", "The Best of Something", "Pop", 2001, 1, 1),
    make_track("Various Artists/The Best of Something/02 - Army of Me.flac", "Army of Me",
               "Björk", "Various Artists", "The Best of Something", "Pop", 2001, 1, 2),
    make_track("acloudyskye/This Won't Be The Last Time/01 - Shoots.flac", "Shoots",
               "acloudyskye", "acloudyskye", "This Won't Be The Last Time", "Unknown Genre",
               2025, 1, 1),
]


FIXTURE_PLAYLISTS = [
    RawPlaylist("Road Trip", "Playlists", [
        "../acloudyskye/This Won't Be The Last Time/01 - Shoots.flac",
        "../AC DC/Back In Black/1-01 - Hells Bells.flac",
        "../Missing/Gone.flac",
        "../Björk/Homogenic/02 - Jóga.flac",
    ]),
    RawPlaylist("Weekend", "Playlists", [
        "../AC DC/Back In Black/1-01 - Hells Bells.flac",
        "../AC DC/Back In Black/1-02 - Shoot to Thrill.flac",
        "../Björk/Homogenic/01 - Hunter.flac",
        "../Björk/Homogenic/02 - Jóga.flac",
        "../AC DC/Back In Black/1-02 - Shoot to Thrill.flac",
    ]),
]


def fixture_bytes():
    return encode_library(build_library(FIXTURE_TRACKS, FIXTURE_PLAYLISTS))


def tracks_only_bytes():
    return encode_library(build_library(FIXTURE_TRACKS))


def cue_fixture_bytes():
    tracks = [
        TrackInfo(path="CUE/album.wav", title=title, artist="Artist", album_artist="Artist",
                  album="CUE album", genre="Test", year=0, disc=1, number=number,
                  duration_ms=1000, start_cd_frame=start, end_cd_frame=end,
                  cue_path="CUE/album.cue")
        for title, number, start, end in (("First", 1, 1, 76), ("Second", 2, 76, 151),
                                          ("Last", 3, 151, 0))
    ]
    tracks.append(TrackInfo(path="Other/song.wav", title="Ordinary", artist="Artist",
                            album_artist="Artist", album="Other album", genre="Test", year=0,
                            disc=1, number=1, duration_ms=5000))
    playlists = [RawPlaylist("A manual mix", "", ["CUE/album.wav"]),
                 RawPlaylist("album", "", [], "CUE/album.cue")]
    return encode_library(build_library(tracks, playlists))


def parse_arguments():
    parser = argparse.ArgumentParser(description="Write the small library used by the C tests")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--tracks-only-output", type=Path, required=True)
    parser.add_argument("--cue-output", type=Path)
    parser.add_argument("--check", action="store_true",
                        help="fail if the committed fixture differs from a fresh build")
    return parser.parse_args()


def main():
    arguments = parse_arguments()
    outputs = {arguments.output: fixture_bytes(),
               arguments.tracks_only_output: tracks_only_bytes()}
    if arguments.cue_output is not None:
        outputs[arguments.cue_output] = cue_fixture_bytes()
    if arguments.check:
        stale = [path for path, data in outputs.items()
                 if not path.exists() or path.read_bytes() != data]
        for path in stale:
            print(f"out of date: {path}")
        return 1 if stale else 0
    for path, data in outputs.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        print(f"wrote {len(data):,} bytes to {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
