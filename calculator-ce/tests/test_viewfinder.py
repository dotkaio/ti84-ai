"""Check the optimized renderer against the original on real JPEG bitstreams.

Run with the project venv: .venv/bin/python -m unittest discover -s calculator-ce/tests
Pillow is already included in requirements-dev.txt; a host C compiler is required.
These tests do not connect to a calculator or camera.
"""

import ctypes
import io
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from PIL import Image


class ViewfinderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("cc")
        if not compiler:
            raise unittest.SkipTest("host C compiler unavailable")
        cls.temporary = tempfile.TemporaryDirectory(prefix="ti84-viewfinder-test-")
        work = Path(cls.temporary.name)
        source = Path(__file__).resolve().parents[1] / "src"
        wrapper = work / "read.c"
        wrapper.write_text(r'''
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "viewfinder.h"
extern bool view_decode_original(uint8_t *, pjpeg_need_bytes_callback_t, void *);
struct input { const uint8_t *data; size_t size, offset; };
static unsigned char read_bytes(unsigned char *out, unsigned char wanted,
                                unsigned char *actual, void *context) {
    struct input *in = context;
    size_t remaining = in->size - in->offset;
    *actual = remaining < wanted ? remaining : wanted;
    memcpy(out, in->data + in->offset, *actual);
    in->offset += *actual;
    return *actual ? 0 : PJPG_STREAM_READ_ERROR;
}
int decode_test(int reference, const uint8_t *data, size_t size, uint8_t *out) {
    struct input in = {data, size, 0};
    return reference ? view_decode_original(out, read_bytes, &in)
                     : view_decode(out, read_bytes, &in);
}
''')
        library = work / "decoder.so"
        subprocess.run([
            compiler, "-std=c99", "-O2", "-fPIC", "-shared", "-I", str(source),
            str(wrapper), str(Path(__file__).with_name("viewfinder_reference.c")),
            str(source / "viewfinder.c"), str(source / "picojpeg/picojpeg.c"),
            "-o", str(library),
        ], check=True, capture_output=True, text=True)
        cls.decoder = ctypes.CDLL(str(library)).decode_test
        cls.decoder.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_size_t,
                                ctypes.c_void_p]
        cls.decoder.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    @staticmethod
    def jpeg(size, grayscale=False, subsampling=2, progressive=False):
        width, height = size
        data = bytes(((i * 37) ^ (i >> 7)) & 255 for i in range(width * height * 3))
        image = Image.frombytes("RGB", size, data)
        if grayscale:
            image = image.convert("L")
        stream = io.BytesIO()
        image.save(stream, "JPEG", quality=82, subsampling=subsampling,
                   progressive=progressive)
        return stream.getvalue()

    def decode(self, reference, jpeg):
        # Guard both sides of the exact 160x120 destination allocation.
        guard, size = 32, 160 * 120
        buffer = (ctypes.c_uint8 * (size + guard * 2))(*([0xA5] * (size + guard * 2)))
        source = ctypes.create_string_buffer(jpeg)
        ok = self.decoder(reference, source, len(jpeg), ctypes.byref(buffer, guard))
        self.assertEqual(bytes(buffer[:guard]), b"\xA5" * guard)
        self.assertEqual(bytes(buffer[-guard:]), b"\xA5" * guard)
        return ok, bytes(buffer[guard:-guard])

    def assert_equivalent(self, jpeg, expected_ok):
        reference = self.decode(1, jpeg)
        actual = self.decode(0, jpeg)
        self.assertEqual(actual, reference)
        self.assertEqual(bool(actual[0]), expected_ok)

    def test_crop_rounding_color_and_grayscale(self):
        sizes = [(1, 1), (7, 9), (16, 16), (17, 15), (159, 121), (160, 120),
                 (319, 241), (640, 480), (1280, 1024), (1600, 1200),
                 (33, 2049), (2049, 33), (4096, 8), (8, 4096)]
        for size in sizes:
            for sampling in range(3):
                with self.subTest(size=size, sampling=sampling):
                    self.assert_equivalent(self.jpeg(size, subsampling=sampling), True)
            with self.subTest(size=size, grayscale=True):
                self.assert_equivalent(self.jpeg(size, grayscale=True, subsampling=0), True)

    def test_truncated_and_invalid_input(self):
        jpeg = self.jpeg((319, 241))
        for length in (0, 1, 2, 10, len(jpeg) // 2):
            with self.subTest(length=length):
                self.assert_equivalent(jpeg[:length], False)
        self.assert_equivalent(b"not a JPEG", False)
        self.assert_equivalent(self.jpeg((160, 120), progressive=True), False)
        self.assert_equivalent(self.jpeg((4100, 16)), False)


if __name__ == "__main__":
    unittest.main()
