import unittest

from PIL import Image, ImageDraw
from tivars.types.picture import RGBPalette

from stock_preview import palette_indices, preview_frame


class PreviewTest(unittest.TestCase):
    def test_dim_ink_survives_the_calculator_palette(self):
        paper = Image.new("RGB", (266, 165), (124, 124, 124))
        strokes = (100, 60, 103, 94)
        ImageDraw.Draw(paper).rectangle(strokes, fill=(111, 111, 111))
        frame = preview_frame(paper)
        pixels = palette_indices(frame, RGBPalette.palette)
        neutral = {3, 15, 14, 13, 12, 11}
        self.assertTrue(set(pixels) <= neutral)

        def mean_brightness(left, top, right, bottom):
            values = [RGBPalette.palette[pixels[y * frame.width + x]][0]
                      for y in range(top, bottom) for x in range(left, right)]
            return sum(values) / len(values)

        paper_level = mean_brightness(111, 62, 115, 92)
        ink_level = mean_brightness(100, 62, 104, 92)
        self.assertGreater(paper_level - ink_level, 30)

    def test_portrait_keeps_opaque_borders_and_saturated_color(self):
        frame = preview_frame(Image.new("RGB", (100, 180), (255, 0, 0)))
        self.assertEqual(frame.size, (266, 165))
        pixels = palette_indices(frame, RGBPalette.palette)
        self.assertEqual(pixels[0], 3)
        self.assertEqual(pixels[82 * frame.width + 133], 2)
        self.assertNotIn(0, pixels)


if __name__ == "__main__":
    unittest.main()
