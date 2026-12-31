"""Real Rasterio/Pillow output stage with controlled native-grid parcel fixtures."""
import importlib.util
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

source = Path(__file__).with_name('temporal-ground-raster.py')
spec = importlib.util.spec_from_file_location('temporal_ground_raster', source)
ground = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ground)

request, folder, scenario = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
doc = json.loads(request.read_bytes())
# A 30% recent footprint and disjoint 48% historical footprint exercise the
# production partial-COG handling. Percentages are measured after SCL masking.
def read_fixture(url, transform, classification):
    assert transform.a > 0 and transform.e < 0 and transform == ground.from_bounds(*doc['bounds'],256,256)
    is_new = '2026' in url
    native_x = 500000 if scenario!='grid-mismatch' or not classification else 500010
    cover = np.zeros((256,256), dtype=bool)
    if is_new:
        cover[:, :77] = True
        clr=(124,165,92)
    else:
        cover[:, 81:204] = True
        clr=(84,99,177)
    img=np.zeros((256,256,1 if classification else 3), dtype='u1')
    img[cover] = (4,) if classification else clr
    return img, cover, (32648,native_x,3400000,109800,109800)

if scenario=='generate-context':
    rgb=np.zeros((256,256,3),dtype='u1')
    rgb[:,:]=(180,109,69);rgb[:,210:]=0
    Image.fromarray(rgb).save(folder/'eox.jpg',quality=96,subsampling=0)
    rgb[:,:]=(29,53,105)
    Image.fromarray(rgb).save(folder/'nasa.jpg',quality=96,subsampling=0)
else:
    ground.main(request,folder,read_fixture)
