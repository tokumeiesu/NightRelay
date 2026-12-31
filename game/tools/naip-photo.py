"""Loss-bounded split of one authorized EPSG:3857 NAIP PNG, no resampling.

Output order NW, NE, SW, SE follows the existing XYZ/frame pixel convention.
Full source alpha must be opaque; incomplete coverage and empty panes must
not become black textures. Uses the Manager's existing Rasterio/NumPy Geo SDK.
"""
from pathlib import Path
import sys
import warnings
import numpy as np
import rasterio
from rasterio.enums import ColorInterp
from rasterio.errors import NotGeoreferencedWarning


def split(src, out):
    # The server georeferences the payload via the explicit Web Mercator bbox.
    # Remote access/sidecar probing are not needed by this local-only process.
    with warnings.catch_warnings(), rasterio.Env(
        GDAL_PAM_ENABLED="NO", GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR", GDAL_NUM_THREADS="1"
    ):
        warnings.simplefilter("ignore", NotGeoreferencedWarning)
        with rasterio.open(src, driver="PNG") as im:
            if (
                im.driver != "PNG"
                or (im.width, im.height, im.count) != (512, 512, 4)
                or im.dtypes != ("uint8",) * 4
                or im.colorinterp != (
                    ColorInterp.red, ColorInterp.green, ColorInterp.blue, ColorInterp.alpha
                )
            ):
                raise ValueError("NAIP PNG shape")
            rgba = im.read()
        if not np.all(rgba[3] == 255):
            raise ValueError("NAIP no complete data")
        parts = []
        for i in range(4):
            x, y = (i % 2) * 256, (i // 2) * 256
            part = rgba[:3, y:y + 256, x:x + 256]
            if max(np.std(part, axis=(1, 2))) < 0.5:
                raise ValueError("NAIP blank child")
            parts.append(part)
        for i, part in enumerate(parts):
            with rasterio.open(
                out / (str(i) + ".jpg"), "w", driver="JPEG", width=256, height=256, count=3,
                dtype="uint8", quality=93, photometric="RGB"
            ) as jpeg:
                jpeg.write(part)


if __name__ == "__main__":
    split(Path(sys.argv[1]), Path(sys.argv[2]))
