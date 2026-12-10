import unittest

from PIL import Image, ImageDraw
from tivars.types.picture import RGBPalette

from stock_preview import add_controls, palette_indices, preview_frame, viewer_source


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

    def test_portrait_fills_picture_with_opaque_saturated_color(self):
        frame = preview_frame(Image.new("RGB", (100, 180), (255, 0, 0)))
        self.assertEqual(frame.size, (266, 165))
        pixels = palette_indices(frame, RGBPalette.palette)
        self.assertEqual(pixels[0], 2)
        self.assertEqual(pixels[82 * frame.width + 133], 2)
        self.assertNotIn(0, pixels)

    def test_footer_is_legible_on_white_and_black(self):
        for background in [3, 11]:
            size = (266, 165)
            pixels = add_controls(bytes([background]) * (266 * 165), size)
            self.assertEqual(pixels[146 * 266], background)
            self.assertEqual(pixels[147 * 266], 3)
            for x in (12, 40, 144, 172):
                self.assertEqual(pixels[149 * 266 + x], 11)
                self.assertEqual(pixels[162 * 266 + x], 11)

    def test_viewer_owns_deadline_and_returns_to_menu(self):
        source = viewer_source(2)
        self.assertLess(source.index('DispGraph'), source.index('{startTmr,0}'))
        self.assertIn('If checkTmr(Ans(1))>9', source)
        self.assertIn('If Ans(2)=45\nGoto EX', source)
        self.assertIn('Lbl EX\nClrHome\nprgmAI84', source)
        self.assertIn('If Ans(2)=105\nGoto OK', source)


if __name__ == "__main__":
    unittest.main()
