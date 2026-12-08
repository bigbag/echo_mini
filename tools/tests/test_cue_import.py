import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import library_index
from test_library_index import write_silent_flac


class CueImportTest(unittest.TestCase):
    def test_native_fixture_distinguishes_manual_and_automatic_playlists(self):
        import library_fixture
        data = library_fixture.cue_fixture_bytes()
        offset = struct.unpack_from('<I', data, 8 + 7 * 12)[0]
        self.assertEqual((0, 1), (struct.unpack_from('<H', data, offset + 10)[0],
                                  struct.unpack_from('<H', data, offset + 12 + 10)[0]))
        tracks = struct.unpack_from('<I', data, 8)[0]
        self.assertEqual([(1, 76), (76, 151), (151, 0)],
                         [struct.unpack_from('<II', data, tracks + i * 36 + 24)
                          for i in range(3)])

    def test_logical_tracks_playlists_and_v4_records(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'Album').mkdir()
            write_silent_flac(root / 'Album' / 'image.flac', 10)
            os.utime(root / 'Album' / 'image.flac', (1767225600, 1767225600))
            (root / 'Album' / 'disc.cue').write_text(
                'PERFORMER "Band"\nTITLE "Record"\nREM GENRE Rock\nREM DATE 2020\n'
                'FILE "image.flac" WAVE\n TRACK 01 AUDIO\n TITLE "First"\n'
                ' PREGAP 00:03:00\n INDEX 01 00:00:00\n'
                ' TRACK 02 AUDIO\n INDEX 00 00:04:00\n INDEX 01 00:05:00\n postgap 00:02:00\n',
                encoding='utf-8')
            (root / 'Album' / 'list.m3u').write_text('image.flac\n', encoding='utf-8')
            tracks, playlists, failures = library_index.scan(root)
            self.assertEqual([], failures)
            self.assertEqual([0x5C210000, 0x5C210000], [track.modified for track in tracks])
            model = library_index.build_library(tracks, playlists)
            self.assertEqual([('First', 'Album/image.flac', 0, 375, 'Album/disc.cue'),
                              ('02', 'Album/image.flac', 375, 0, 'Album/disc.cue')],
                             [(t.title, t.path, t.start_cd_frame, t.end_cd_frame, t.cue_path)
                              for t in model.tracks])
            self.assertEqual([('disc', 1, [0, 1]), ('list', 0, [0, 1])],
                             [(p.name, p.flags, p.tracks) for p in model.playlists])
            for mode in ('title', 'newest'):
                ordered = library_index.build_library(tracks, playlists, folder_order=mode)
                self.assertEqual([('disc', ['First', '02']), ('list', ['First', '02'])],
                                 [(p.name, [ordered.tracks[i].title for i in p.tracks])
                                  for p in ordered.playlists])
            data = library_index.encode_library(model)
            self.assertEqual((b'EMDB', 4, 10), struct.unpack_from('<4sHH', data))
            offset, count, size, _ = struct.unpack_from('<IIHH', data, 8)
            self.assertEqual((2, 36), (count, size))
            self.assertEqual((0, 375), struct.unpack_from('<II', data, offset + 24))
            self.assertEqual((375, 0), struct.unpack_from('<II', data, offset + 36 + 24))
            group_offset = struct.unpack_from('<I', data, 8 + 7 * 12)[0]
            self.assertEqual(1, struct.unpack_from('<H', data, group_offset + 10)[0])

    def test_sync_build_keeps_cue_ranges_and_physical_cover_paths(self):
        import contextlib
        import io
        import echo_sync
        import cover_export
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_silent_flac(root / 'image.flac', 10)
            (root / 'album.cue').write_text(
                'FILE \"image.flac\" WAVE\nTRACK 01 AUDIO\nTITLE \"One\"\nINDEX 01 00:00:00\n'
                'TRACK 02 AUDIO\nTITLE \"Two\"\nINDEX 01 00:05:00\n')
            with contextlib.redirect_stdout(io.StringIO()):
                model, data = echo_sync.build_library(root)
            self.assertEqual([('One', 0, 375), ('Two', 375, 0)],
                             [(t.title, t.start_cd_frame, t.end_cd_frame) for t in model.tracks])
            self.assertEqual(['image.flac', 'image.flac'],
                             cover_export.album_sources_from_library(data)[0].paths)

    def test_cue_changes_affect_the_sync_fingerprint(self):
        import echo_sync
        self.assertTrue(echo_sync.fingerprint_counts(b'Album.CUE', False))

    def test_legacy_encoding_and_non_audio_rejection(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_silent_flac(root / 'image.flac', 10)
            (root / 'album.cue').write_bytes(
                'TITLE \"Café\"\nFILE \"image.flac\" WAVE\nTRACK 01 AUDIO\n'
                'TITLE \"Début\"\nINDEX 01 00:00:00\n'.encode('cp1252'))
            tracks, playlists, _ = library_index.scan(root)
            self.assertEqual([('Début', 'Café')], [(t.title, t.album) for t in tracks])
            (root / 'album.cue').write_text(
                'FILE \"image.flac\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00')
            tracks, playlists, _ = library_index.scan(root)
            self.assertEqual([('image.flac', '')], [(t.path, t.cue_path) for t in tracks])
            self.assertEqual([], playlists)

    def test_invalid_tracks_and_unadmitted_references_leave_the_image_visible(self):
        cases = [
            'FILE \"image.flac\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:03:00\n'
            'TRACK 02 AUDIO\nINDEX 01 00:02:00',
            'FILE \"image.flac\" WAVE\nTRACK 01 AUDIO\nINDEX 01 999999999:00:00',
            'FILE \"image.flac\" WAVE\nTRACK 02 AUDIO\nINDEX 01 00:00:00\n'
            'TRACK 01 AUDIO\nINDEX 01 00:01:00',
            'FILE \"../image.flac\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00',
            'FILE \".hidden/image.flac\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00',
            'FILE \"C:\\\\image.flac\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00',
        ]
        for sheet in cases:
            with self.subTest(sheet=sheet), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                (root / '.hidden').mkdir()
                write_silent_flac(root / 'image.flac', 10)
                write_silent_flac(root / '.hidden' / 'image.flac', 10)
                (root / 'bad.cue').write_text(sheet)
                tracks, playlists, _ = library_index.scan(root)
                self.assertEqual([('image.flac', '')], [(t.path, t.cue_path) for t in tracks])
                self.assertEqual([], playlists)

    def test_invalid_sheets_keep_the_original_and_do_not_claim_files(self):
        for body in ('INDEX 01 00:60:00', 'INDEX 01 00:10:00',
                     'INDEX 01 00:01:00\n INDEX 01 00:02:00', 'INDEX 00 00:00:00'):
            with self.subTest(body=body), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                write_silent_flac(root / 'image.flac', 10)
                (root / 'bad.cue').write_text('FILE "image.flac" WAVE\nTRACK 01 AUDIO\n' + body)
                tracks, playlists, failures = library_index.scan(root)
                self.assertEqual(['image.flac'], [t.path for t in tracks])
                self.assertEqual([], playlists)

    def test_cue_with_unreadable_source_does_not_abort_scan(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'bad.qoa').write_bytes(b'not a qoa file')
            write_silent_flac(root / 'good.flac', 10)
            (root / 'album.cue').write_text(
                'FILE "bad.qoa" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n')
            tracks, playlists, failures = library_index.scan(root)
            self.assertEqual([('good.flac', '')], [(t.path, t.cue_path) for t in tracks])
            self.assertEqual([], playlists)
            self.assertEqual(1, len(failures))

    def test_track_performer_keeps_album_artist_inference(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sheet = root / 'album.cue'
            source = library_index.track_from_tags('image.flac', {'artist': ['Embedded']}, 10)
            for album_performer, expected in (('', 'Band'), ('PERFORMER "Album Artist"\n',
                                                              'Album Artist')):
                with self.subTest(album_performer=album_performer):
                    sheet.write_text(album_performer + 'FILE "image.flac" WAVE\nTRACK 01 AUDIO\n'
                                     'PERFORMER "Band"\nINDEX 01 00:00:00\n')
                    tracks, _, _ = library_index.import_cue(
                        root, sheet, '', {'image.flac': source}, set())
                    model = library_index.build_library(tracks)
                    self.assertEqual(('Band', expected),
                                     (model.tracks[0].artist, model.tracks[0].album_artist))

    def test_excluded_and_internal_roots_cannot_be_referenced(self):
        with tempfile.TemporaryDirectory() as directory, tempfile.TemporaryDirectory() as inside:
            root, internal = Path(directory), Path(inside)
            (root / 'Hidden').mkdir()
            write_silent_flac(root / 'Hidden' / 'image.flac', 10)
            write_silent_flac(internal / 'image.flac', 10)
            (root / 'excluded.cue').write_text('FILE "Hidden/image.flac" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00')
            (root / 'internal.cue').write_text('FILE ":internal/image.flac" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00')
            excluded = {library_index.folder_key(b'Hidden')}
            tracks, playlists, _ = library_index.scan(root, internal, excluded)
            self.assertEqual([':internal/image.flac'], [t.path for t in tracks])
            self.assertEqual([], playlists)

    def test_multifile_utf16_and_first_sheet_ownership(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_silent_flac(root / 'one.flac', 10)
            write_silent_flac(root / 'two.flac', 10)
            sheet = ('TITLE "Album"\nFILE "one.flac" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:01:00\n'
                     'FILE "two.flac" MP3\nTRACK 02 AUDIO\nINDEX 01 00:02:00\n')
            (root / 'a.cue').write_bytes(sheet.encode('utf-16'))
            (root / 'b.cue').write_text(sheet, encoding='utf-8')
            tracks, playlists, _ = library_index.scan(root)
            self.assertEqual([('one.flac', 75, 0, 'a.cue'), ('two.flac', 150, 0, 'a.cue')],
                             [(t.path, t.start_cd_frame, t.end_cd_frame, t.cue_path) for t in tracks])
            model = library_index.build_library(tracks, playlists)
            self.assertEqual([('a', 1)], [(p.name, p.flags) for p in model.playlists])


if __name__ == '__main__':
    unittest.main()
