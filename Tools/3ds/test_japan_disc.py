#!/usr/bin/env python3
"""Experimental Japan disc preflight, with wholly synthetic payloads."""
import hashlib
from pathlib import Path
import tempfile
import unittest

import data_twilight
from test_twilight_pack import disc


class JapanDisc(unittest.TestCase):
    def test_explicit_opt_in_retains_region_and_contents(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / 'local.iso'
            raw = disc(b'GZ2J01\0\0')
            image.write_bytes(raw)
            with self.assertRaisesRegex(SystemExit, 'experimental'):
                data_twilight.open_disc(image, False)
            files, digest = data_twilight.open_disc(image, True)
            self.assertEqual(files, {'/A.bin': (0x2000, 4)})
            self.assertEqual(digest, hashlib.sha256(raw).hexdigest())
            self.assertEqual(image.read_bytes(), raw)

    def test_opt_in_does_not_admit_wrong_game_or_revision(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / 'local.iso'
            for ident in (b'GZ2J01\0\1', b'GZ2K01\0\0', b'GZ2J02\0\0', b'RZDJ01\0\0'):
                with self.subTest(ident=ident):
                    image.write_bytes(disc(ident))
                    with self.assertRaises(SystemExit):
                        data_twilight.open_disc(image, True)

    def test_truncated_disc_is_not_accepted(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / 'local.iso'
            image.write_bytes(disc(b'GZ2J01\0\0')[:0x2002])
            with self.assertRaisesRegex(SystemExit, 'cut short'):
                data_twilight.open_disc(image, True)


if __name__ == '__main__':
    unittest.main()
