"""Generate the tileable surface masks and unit stencils for the Humvee material."""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def create_finish_maps(folder):
    size = 1024
    rng = np.random.default_rng(19)
    pixel = rng.random((size, size))

    def field(cols, rows):
        # Periodic guard pixels keep the interpolated edges seamless.
        grid = np.pad(rng.integers(0, 256, (rows, cols), dtype="uint8"), 1, mode="wrap")
        return (
            np.asarray(
                Image.fromarray(grid).resize(
                    (size, size), Image.Resampling.BICUBIC, box=(1, 1, cols + 1, rows + 1)
                ),
                dtype=float,
            )
            / 255
        )

    grain = (
        0.25 * field(5, 5)
        + 0.22 * field(17, 17)
        + 0.20 * field(65, 65)
        + 0.18 * field(256, 256)
        + 0.15 * pixel
    )
    runoff = 0.38 * field(96, 7) + 0.37 * field(19, 3) + 0.25 * field(320, 44)
    pits = 0.22 * field(12, 12) + 0.34 * field(85, 85) + 0.24 * field(330, 330) + 0.20 * pixel
    chips = np.clip((pits - 0.67) * 8, 0, 1)
    scratches = Image.new("L", (size, size))
    pen = ImageDraw.Draw(scratches)
    for _ in range(720):
        x, y = rng.integers(size, size=2)
        length = rng.uniform(2, 33)
        dy = length * rng.uniform(-0.70, 0.70)
        for ox, oy in ((0, 0), (-size, 0), (0, -size), (0, size)):
            pen.line((x + ox, y + oy, x + ox + length, y + oy + dy), fill=int(rng.integers(50, 212)))
    masks = np.dstack([grain, runoff, np.maximum(chips, np.asarray(scratches) / 255)])
    Image.fromarray(np.uint8(255 * np.clip(masks, 0, 1))).save(folder / "T_HumveeWear.png")

    sheet = Image.new("L", (1024, 512))
    pen = ImageDraw.Draw(sheet)
    # Each strip is fitted separately to its metal panel or to the tire sidewall.
    for i, (label, size_pt) in enumerate(
        (("J-01", 108), ("RIVERFRONT   /   01", 80), ("ALL TERRAIN     M/T", 87), ("LIFT   HERE", 86))
    ):
        font = ImageFont.load_default(size=size_pt)
        rect = pen.textbbox((0, 0), label, font=font)
        w, h = rect[2] - rect[0], rect[3] - rect[1]
        pen.text(
            ((1024 - w) / 2 - rect[0], i * 128 + (128 - h) / 2 - rect[1]),
            label,
            font=font,
            fill=235,
            stroke_width=1,
            stroke_fill=235,
        )
    sheet.save(folder / "T_HumveeMarkings.png")


if __name__ == "__main__":
    output = Path(__file__).resolve().parents[1] / "Intermediate/RiverfrontSources/Humvee"
    output.mkdir(parents=True, exist_ok=True)
    create_finish_maps(output)
