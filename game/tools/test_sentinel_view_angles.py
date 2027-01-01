import json
import math
import os
from pathlib import Path
import unittest
from sentinel_view_angles import parse_tile_metadata, sample_points, sample_projected

_DATE="2025-05-30T10:38:07.268225Z"
_ID="S2A_OPER_MSI_L2A_TL_2APS_20250530T142711_A051900_T32TLT_N05.11"


def _axis(tag, first, rest=None, step=5000):
    if rest is None:
        rest=first
    row="<VALUES>"+" ".join([str(first)]+[str(rest)]*22)+"</VALUES>"
    return f'<{tag}><COL_STEP unit="m">{step}</COL_STEP><ROW_STEP unit="m">{step}</ROW_STEP><Values_List>{row*23}</Values_List></{tag}>'


def _grid(band=3, detector=7, az0=359, az1=1, z0=10, z1=10, step=5000):
    return f'<Viewing_Incidence_Angles_Grids bandId="{band}" detectorId="{detector}">'+_axis("Zenith",z0,z1,step)+_axis("Azimuth",az0,az1,step)+'</Viewing_Incidence_Angles_Grids>'


def _xml(grids=None,quality=None):
    if grids is None:
        grids=_grid()
    if quality is None:
        quality='<MASK_FILENAME bandId="3" type="MSK_DETFOO">GRANULE/L2A_T32TLT_A051900_20250530T103202/QI_DATA/MSK_DETFOO_B04.jp2</MASK_FILENAME>'
    return f'''<n:Level-2A_Tile_ID xmlns:n="https://psd-15.sentinel2.eo.esa.int/PSD/S2_PDI_Level-2A_Tile_Metadata.xsd">
<n:General_Info><TILE_ID>{_ID}</TILE_ID><SENSING_TIME>{_DATE}</SENSING_TIME></n:General_Info>
<n:Geometric_Info><Tile_Geocoding>
<HORIZONTAL_CS_CODE>EPSG:32632</HORIZONTAL_CS_CODE>
<Size resolution="10"><NCOLS>10980</NCOLS><NROWS>10980</NROWS></Size>
<Geoposition resolution="10"><ULX>300000</ULX><ULY>5300040</ULY><XDIM>10</XDIM><YDIM>-10</YDIM></Geoposition>
</Tile_Geocoding><Tile_Angles>
<Sun_Angles_Grid>{_axis("Zenith",77)}{_axis("Azimuth",163)}</Sun_Angles_Grid>
{grids}
</Tile_Angles></n:Geometric_Info>
<n:Quality_Indicators_Info><Pixel_Level_QI>{quality}</Pixel_Level_QI></n:Quality_Indicators_Info>
</n:Level-2A_Tile_ID>'''.encode()


class ViewAnglesTest(unittest.TestCase):
    def test_azimuth_wrap_not_sun(self):
        tile=parse_tile_metadata(_xml(),expected_tile_id=_ID,expected_spacecraft="sentinel-2a",expected_mgrs="32TLT",expected_datetime="2025-05-30T10:38:07.268000Z")
        got=sample_projected(tile,302500,5297540,detector_id=7)
        self.assertEqual(tile.absolute_orbit,51900)
        self.assertEqual(tile.mask_bands,{3})
        self.assertAlmostEqual(got["zenith_deg"],10,delta=0.01)
        self.assertAlmostEqual(math.remainder(got["azimuth_deg"],360),0,delta=1e-6)
        self.assertAlmostEqual(math.hypot(*got["enu"]),1)
        self.assertAlmostEqual(got["enu"][0],0,delta=1e-6)

    def test_ambiguous_or_missing_detector(self):
        tile=parse_tile_metadata(_xml(_grid()+_grid(detector=8,az0=50,az1=51)))
        self.assertIsNone(sample_projected(tile,302500,5297540,require_detector=False))
        self.assertIsNone(sample_projected(tile,302500,5297540))
        for d in (0,9,13,255):
            self.assertIsNone(sample_projected(tile,302500,5297540,detector_id=d))
        self.assertEqual(sample_projected(tile,302500,5297540,detector_id=8)["detector_id"],8)
        self.assertIsNone(sample_projected(tile,302500,5297540,band_id=1,detector_id=7))

    def test_sample_grid_intersects_nans(self):
        tile=parse_tile_metadata(_xml(_grid(az1="NaN",z1="NaN")))
        self.assertIsNone(sample_projected(tile,302500,5297540,detector_id=7))
        self.assertIsNotNone(sample_projected(tile,300000,5300040,detector_id=7))
        self.assertIsNone(sample_projected(tile,409800,5300040,detector_id=7))
        self.assertIsNone(sample_projected(tile,299999,5300040,detector_id=7))

    def test_catalogue_identity_and_sun_only(self):
        for opts in ({"expected_datetime":"2025-05-30T10:38:07.270Z"},{"expected_spacecraft":"S2C"},
                     {"expected_mgrs":"32TLU"},{"expected_tile_id":"wrong"}):
            with self.subTest(opts=opts),self.assertRaises(ValueError):
                parse_tile_metadata(_xml(),**opts)
        with self.assertRaises(ValueError):
            parse_tile_metadata(_xml(""))

    def test_reject_xml_malformed_geometry_or_out_of_range_angles(self):
        for xml in (b'<!DOCTYPE root SYSTEM "file:///not-a-source">'+_xml(),
                    _xml().replace(b"https://psd-15.sentinel2.eo.esa.int",b"https://example.com"),
                    _xml().replace(b"EPSG:32632",b"EPSG:32631"),
                    _xml(_grid(az1="nan")),_xml(_grid(z1=40)),_xml(_grid(step=1000)),
                    _xml(_grid(detector=0)),_xml(_grid()+_grid()),_xml()[:-24]):
            with self.subTest(xml=xml[:80]),self.assertRaises(ValueError):
                parse_tile_metadata(xml)

    def test_same_band_mask_declaration(self):
        q = '<MASK_FILENAME bandId="3" type="MSK_DETFOO">GRANULE/L2A_T32TLT_A051900_20250530T103202/QI_DATA/MSK_DETFOO_B03.jp2</MASK_FILENAME>'
        t=parse_tile_metadata(_xml(quality=q))
        self.assertEqual(t.mask_bands,set())
        with self.assertRaisesRegex(ValueError,"same-band"):
            sample_points(t,[(7.43798,46.93841)],mask_path="not-opened.jp2")

    def test_wgs84_no_mask_fallback(self):
        tile=parse_tile_metadata(_xml())
        self.assertEqual(sample_points(tile,[(7.43798,46.93841)]),[None])
        v,out=sample_points(tile,[(7.43798,46.93841),(179.99,1)],require_detector=False)
        self.assertEqual(v["confidence"],"unique-grid")
        self.assertIsNone(out)
        self.assertTrue(math.isfinite(v["zenith_deg"]))

    @unittest.skipUnless(os.environ.get("SENTINEL_LIVE_FIXTURES"),"external live fixture opt-in")
    def test_official_metadata_and_detector_masks(self):
        path=Path(os.environ["SENTINEL_LIVE_FIXTURES"])
        for year,z,a in ((2024,8.480115,95.913150),(2025,8.502178,95.079258),(2026,8.444943,95.074965)):
            with self.subTest(year=year):
                props=json.loads((path/f"nagasaki_{year}.json").read_text())["properties"]
                tile=parse_tile_metadata((path/f"nagasaki_{year}.xml").read_bytes(),
                    expected_tile_id=props.get("s2:tile_id",props.get("s2:granule_id")),expected_datetime=props["datetime"],
                    expected_mgrs="52SEB",expected_spacecraft=props["platform"])
                got=sample_points(tile,[(129.83555,32.84280),(129.83530,32.84282),(0,0)],mask_path=path/f"nagasaki_{year}_b04.jp2")
                self.assertEqual(got[0]["detector_id"],2)
                self.assertEqual(got[1]["detector_id"],2)
                self.assertEqual(got[0]["confidence"],"detector-mask")
                self.assertAlmostEqual(got[0]["zenith_deg"],z,places=5)
                self.assertAlmostEqual(got[0]["azimuth_deg"],a,places=5)
                self.assertIsNone(got[2])


    @unittest.skipUnless(os.environ.get("SENTINEL_LIVE_FIXTURES"),"external live fixture opt-in")
    def test_official_opposite_orbit(self):
        path=Path(os.environ["SENTINEL_LIVE_FIXTURES"])
        first=parse_tile_metadata((path/"nagasaki_2026.xml").read_bytes())
        v=sample_points(first,[(129.83555,32.84280)],mask_path=path/"nagasaki_2026_b04.jp2")[0]["enu"]
        for name,difference in (("S2A_52SEB_20261002_1_L2A",18.488016),("S2B_52SEB_20261204_0_L2A",18.408634)):
            props=json.loads((path/(name+".json")).read_text())["properties"]
            t=parse_tile_metadata((path/(name+".xml")).read_bytes(),
                expected_tile_id=props.get("s2:tile_id",props.get("s2:granule_id")),expected_datetime=props["datetime"],
                expected_mgrs="52SEB",expected_spacecraft=props["platform"])
            points=[(129.83555+i*0.0004,32.84280+j*0.0004) for j in (-1,0,1) for i in (-1,0,1)]
            got=sample_points(t,points,mask_path=path/(name+".jp2"))
            self.assertIn("_R103_",props["s2:product_uri"])
            self.assertEqual([a["detector_id"] for a in got],[12]*9)
            sep=math.degrees(math.acos(sum(a*b for a,b in zip(v,got[4]["enu"]))))
            self.assertAlmostEqual(sep,difference,places=5)


if __name__=="__main__":
    unittest.main()

