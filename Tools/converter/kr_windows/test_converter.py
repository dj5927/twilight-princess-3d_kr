import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest import mock

P=Path(__file__).resolve().with_name("converter.py")
SPEC=importlib.util.spec_from_file_location("kr_converter",P)
M=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)

class TestConverter(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.folder=Path(self.tmp.name)
        self.source=self.folder/"game.iso"
        self.output=self.folder/"data.twilight"
        self.engine=M.Converter(lambda *a: None)
    def tearDown(self):
        self.tmp.cleanup()
    def header(self,region=b"GZ2J01",rev=0):
        data=bytearray(0x440);data[:6]=region;data[7]=rev
        data[0x1c:0x20]=bytes.fromhex("c2339f3d")
        self.source.write_bytes(data)
    def test_bad_magic(self):
        self.source.write_bytes(b"broken")
        with self.assertRaises(ValueError):self.engine.run(self.source,self.folder)
    def test_wrong_region(self):
        self.header(b"GZ2E01")
        with self.assertRaises(ValueError):self.engine.run(self.source,self.folder)
    def test_wrong_revision(self):
        self.header(rev=1)
        with self.assertRaises(ValueError):self.engine.run(self.source,self.folder)
    def test_existing_output(self):
        self.header();self.output.write_bytes(b"existing")
        with self.assertRaises(FileExistsError):self.engine.run(self.source,self.folder)
        self.assertEqual(self.output.read_bytes(),b"existing")
    def test_low_space(self):
        self.header()
        with mock.patch.object(M.shutil,"disk_usage",return_value=type("Usage",(),{"free":1})()):
            with self.assertRaises(ValueError):self.engine.run(self.source,self.folder)
    def test_preflight_only(self):
        self.header()
        with mock.patch.object(M.shutil,"disk_usage",return_value=type("Usage",(),{"free":12*M.GB})()):
            self.assertIsNone(self.engine.run(self.source,self.folder,inspect_only=True))
        self.assertFalse(self.output.exists())
    def test_cancel_before_launch(self):
        self.header();self.engine.cancel()
        with mock.patch.object(M.shutil,"disk_usage",return_value=type("Usage",(),{"free":12*M.GB})()):
            with self.assertRaises(M.Cancelled):self.engine.run(self.source,self.folder)
        self.assertFalse(self.output.exists())
        self.assertFalse(list(self.folder.glob(".tp-kr-*")))

if __name__=="__main__":
    unittest.main()
