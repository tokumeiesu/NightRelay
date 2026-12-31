"""Offline optical fixtures. Synthetic pixels, not a satellite accuracy claim."""
from pathlib import Path
import json, sys, tempfile
import numpy as np
import rasterio
from rasterio.features import rasterize
from shapely import Polygon, box, affinity

from aerial_roofs import roof_hypotheses
from scene_features import inferred_pigment, wall_atlas


def scene(folder=None):
    pix=np.full((512,512,3),(88,111,77),'u1')
    def paint(poly,rgb):
        m=rasterize([(poly, 1)],out_shape=(512,512),dtype='uint8').astype(bool)
        pix[m]=rgb
    unknown=affinity.rotate(box(118,132,151,156),22)
    valid=box(174,132,203,158)
    mapped=box(230,130,260,153)
    onroad=box(310,199,342,220)
    water=box(367,128,398,155)
    occupied=box(86,135,108,159)
    field=box(50,44,150,88)
    paint(field,(116,140,86))
    paint(box(0,198,512,218),(140,142,140))
    for i,p in enumerate([unknown,valid,mapped,onroad,water,occupied]):
        paint(affinity.translate(p,4,6),(47,51,46))
        paint(p,(174-i*9,135+i*5,104+i*3))
    ring=lambda p:[[round(u/512,8),round(v/512,8)] for u,v in p.exterior.coords[:-1]]
    payload=dict(span=245,roads=[[[0,207/512],[1,207/512],8]],
                 masks=[ring(mapped),ring(occupied)],water=[[ring(box(353,122,422,169))]],
                 footprints=[ring(mapped)],streetContext=True)
    if folder:
        folder=Path(folder);folder.mkdir(parents=True,exist_ok=True)
        for j in range(4):
            y,x=divmod(j,2)
            with rasterio.open(folder/(str(j)+'.jpg'),'w',driver='JPEG',height=256,width=256,count=3,dtype='uint8',quality=99) as file:
                file.write(pix[y*256:(y+1)*256,x*256:(x+1)*256].transpose(2,0,1))
        (folder/'fixture.json').write_text(json.dumps(payload),encoding='utf8')
    return pix,payload


if __name__=='__main__':
    if len(sys.argv)>1:
        scene(sys.argv[1])
        raise SystemExit(0)
    pix,req=scene()
    found=roof_hypotheses(req,pix)
    assert len(found)==3,(len(found),found)
    assert sum(x['evidence']=='mapped-footprint-optical-roof' for x in found)==1
    for expected in [(135,144),(189,145),(245,141)]:
        assert any(Polygon(a['ring']).distance(box((expected[0]-1)/512,(expected[1]-1)/512,(expected[0]+1)/512,(expected[1]+1)/512))<.001 for a in found),(expected,found)
    assert roof_hypotheses({**req,'maskOverflow':True},pix)==[]
    assert len(roof_hypotheses({**req,'roads':[]},pix))==1
    assert len(roof_hypotheses({**req,'geometryProtected':True},pix))==1
    assert roof_hypotheses(req,np.full_like(pix,132))==[]
    assert roof_hypotheses({**req,'span':600},pix)==[]
    coast=[[[0.,0.],[1.,0.],[1.,1.],[0.,1.]]]
    assert not roof_hypotheses({**req,'water':[coast]},pix)
    # Very light roofs preserve hue but do not synthesize white walls.
    assert inferred_pigment(np.array([245.,245.,245.])).max()<=180
    assert inferred_pigment(np.array([204.,139.,89.]))[0]>inferred_pigment(np.array([204.,139.,89.]))[2]+40.
    with tempfile.TemporaryDirectory() as work:
        rows=[dict(ring=req['footprints'][0],registered=[1])]
        result=[dict(tone='#f5f5f5')]
        assert wall_atlas(Path(work),dict(req,x=100,y=100,rows=rows),result)
        assert result[0]['finishSlots'][1] is None
        with rasterio.open(Path(work)/'finish.jpg') as aid:
            region=aid.read([1,2,3])[:,2:14,2:30]
            assert region.mean()<170. and region.std()>10.
    print('PASS 2 independent optical outlines and 1 mapped roof; road, water, measured footprint and field not extruded; generated finish not white and registered edge untouched')
