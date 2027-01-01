import unittest
import numpy as np
from temporal_ground import fuse_ground

H = W = 256


def real_looking():
    y, x = np.indices((H, W))
    a = np.array([80, 98, 113])[None, None, :] + (
        ((x // 8 * 11 + y // 9 * 23) % 45) + ((x * 3 + y * 7) % 13)
    )[..., None]
    return np.uint8(a)


def scene(rgb, year, scl=None):
    return {'rgb': rgb, 'year': year, 'scl': np.full(rgb.shape[:2], 5, np.uint8) if scl is None else scl}


def cloudy(rgb, y=slice(72, 122), x=slice(70, 152)):
    c = rgb.copy()
    c[y, x] = [233, 239, 250]
    scl = np.full((H, W), 5, np.uint8)
    scl[y, x] = 9
    return c, scl


class MultiYearGround(unittest.TestCase):
    def test_dated_consensus_removes_cloud_keeps_clear_and_edges(self):
        reference = real_looking()
        c, scl = cloudy(reference)
        rgb, d = fuse_ground(c, scl, [scene(reference + 9, 2022), scene(reference - 6, 2024)], current_year=2025)
        self.assertEqual(d['sourceYears'], [2022, 2024])
        self.assertEqual(d['multiYearFillPixels'], 50 * 82 + 2 * (50 + 82))
        self.assertEqual(d['residualMaskFillPixels'], 264)
        self.assertFalse(d['depthSource'])
        self.assertTrue(d['stableClear'] > 55_000)
        self.assertTrue(d['stableEdgePixels'] > 1_000)
        self.assertEqual(np.count_nonzero(d['fillMask']), 50 * 82 + 264)
        self.assertEqual(np.count_nonzero(d['fillMask'] & (scl == 5)), 264)
        self.assertTrue(np.array_equal(rgb, reference))
        self.assertTrue(np.array_equal(rgb[scl == 5], c[scl == 5]))

    def test_date_changes_and_shadows_do_not_fill(self):
        reference = real_looking()
        c, scl = cloudy(reference)
        a = reference.copy() + 7
        b = reference.copy() - 7
        b[86:100, 84:100] = [56, 71, 81]
        labels = np.full((H, W), 5, np.uint8)
        labels[105:115, 120:140] = 3  # independently flagged old shadow
        out, d = fuse_ground(c, scl, [scene(a, 2022), scene(b, 2024, labels)], current_year=2025)
        self.assertGreater(d['changePixels'], 200)
        self.assertGreater(d['filledPixels'], 3_000)
        self.assertFalse(d['fillMask'][86:100, 84:100].any())
        self.assertFalse(d['fillMask'][105:115, 120:140].any())
        self.assertTrue(np.array_equal(out[86:100, 84:100], c[86:100, 84:100]))
        self.assertFalse(d['validMask'][109, 123])

    def test_multi_year_rescues_shadows_unclassified_and_contamination_halos(self):
        ref = real_looking()
        cur, scl = cloudy(ref)
        scl[25:42, 30:55] = 2
        scl[45:58, 40:62] = 7
        scl[177:181, 180:189] = 11
        cur[25:42, 30:55] //= 2
        cur[45:58, 40:62] = [0, 0, 0]
        cur[177:181, 180:189] = [243, 244, 249]
        # Ground next to the cloud is a changed shoreline or other anomaly.
        cur[80:96, 69] = [28, 40, 65]
        cur[85:97, 152] += 6  # corroborated newer color must stay untouched
        a = scene(ref + 5, 2022)
        b = scene(ref - 5, 2024)
        out, d = fuse_ground(cur, scl, [a, b], current_year=2025)
        self.assertTrue(d['fillMask'][25:42, 30:55].all())
        self.assertTrue(d['fillMask'][45:58, 40:62].all())
        self.assertFalse(d['fillMask'][177:181, 180:189].any())
        self.assertFalse(d['fillMask'][80:96, 69].any())
        self.assertTrue(d['fillMask'][85:97, 152].all())
        self.assertTrue(np.array_equal(out[85:97, 152], cur[85:97, 152]))
        self.assertTrue(np.array_equal(out[25:42, 30:55], ref[25:42, 30:55]))
        self.assertFalse(fuse_ground(cur, scl, [a], current_year=2025)[1]['fillMask'][35, 35])

    def test_georeferenced_fallback_uses_latest_at_each_coordinate_not_color_agreement(self):
        ref = real_looking()
        new, new_scl = cloudy(ref)
        y, x = 95, 95
        new_scl[140:145, 140:145] = 2
        new_scl[145:150, 145:150] = 11
        newer = np.zeros_like(ref) + [65, 133, 42]
        older = np.zeros_like(ref) + [188, 162, 94]
        sl = np.full((H,W), 5, np.uint8)
        sl[y,x] = 9
        sl[y+25,x+20] = 9
        older_sl=np.full((H,W),5,np.uint8)
        older_sl[y,x]=8 # no valid sample anywhere at this second coordinate
        a,b=scene(older.astype('u1'),2022,older_sl),scene(newer.astype('u1'),2024,sl)
        out,d=fuse_ground(new,new_scl,[a,b],current_year=2025,coordinate_aligned=True)
        self.assertGreater(d['coordinateFallbackPixels'], 3990)
        self.assertFalse(d['depthSource'])
        self.assertEqual(out[y+15,x+15].tolist(), [65,133,42])
        self.assertEqual(out[y+25,x+20].tolist(), [188,162,94])
        self.assertFalse(d['validMask'][y,x])
        self.assertFalse(d['validMask'][147,147]) # snow is not obsolete summer land
        self.assertEqual(out[142,142].tolist(), [65,133,42])
        self.assertTrue(np.array_equal(out[30:60],new[30:60]))
        duplicate,d2=fuse_ground(new,new_scl,[a,dict(b,year=2022)],current_year=2025,
                                 coordinate_aligned=True)
        self.assertEqual(d2['sourceYears'],[2022])
        self.assertEqual(duplicate[y+15,x+15].tolist(),[188,162,94])

    def test_same_year_and_same_asset_cannot_vote_twice(self):
        ref = real_looking()
        c, scl = cloudy(ref)
        for history in (
            [scene(ref + 2, 2023), scene(ref + 3, 2023)],
            [scene(ref + 2, 2023), scene(ref + 2, 2024)],
            [dict(scene(ref + 2, 2023), id='repeat'), dict(scene(ref + 3, 2024), id='repeat')],
            [scene(ref + 2, 2023), scene(ref + 3, 2025)],
        ):
            out, d = fuse_ground(c, scl, history, current_year=2025)
            self.assertEqual(d['acceptedHistory'], 1)
            self.assertEqual(d['filledPixels'], 0)
            self.assertTrue(np.array_equal(out, c))

    def test_shifted_or_inconsistent_view_is_rejected(self):
        ref = real_looking()
        c, scl = cloudy(ref)
        shifted = np.roll(ref + 8, 1, axis=1)
        out, d = fuse_ground(c, scl, [scene(ref - 5, 2022), scene(shifted, 2024)], current_year=2025)
        self.assertEqual(d['sourceYears'], [2022])
        self.assertFalse(d['filledPixels'])
        self.assertTrue(np.array_equal(out, c))

    def test_nasa_never_is_a_temporal_witness_and_eox_is_coarse_only(self):
        reference = real_looking()
        reference[48:140, 52:162] = [106, 122, 130]  # flat across coarse pixels
        c, scl = cloudy(reference, slice(73, 118), slice(74, 143))
        v = np.full((H, W), True)
        old = scene(reference + 2, 2023)
        # Practically the clear current anchor includes large populated context
        # around this independent scene. All filled colors remain the old
        # scene's local average; the coarse image contributes no new detail.
        eox = dict(rgb=reference.copy(), valid=v, coarse=True, pixelRatio=4, independent=True,
                   source='EOxCloudless 2024', year=2024)
        _, d = fuse_ground(c, scl, [old], context=eox, current_year=2025)
        self.assertGreater(d['coarseContextFillPixels'], 2_000)
        self.assertEqual(d['multiYearFillPixels'], 0)
        self.assertFalse(d['depthSource'])
        self.assertEqual(d['contextSourcesUsed'], ['EOxCloudless 2024'])
        for bad in (dict(eox, source='NASA GIBS Blue Marble'), dict(eox, independent=False), dict(eox, year=2023)):
            out, d = fuse_ground(c, scl, [old], context=bad, current_year=2025)
            self.assertFalse(d['filledPixels'])
            self.assertTrue(np.array_equal(out, c))

    def test_view_preference_changes_only_already_qualified_color(self):
        ref=real_looking()
        cur,scl=cloudy(ref)
        sharp=ref.copy()
        inclined=ref.copy()
        sharp[72:122,70:152] += 7
        inclined[72:122,70:152] -= 7
        a,b=scene(sharp,2023),scene(inclined,2024)
        ordinary,d=fuse_ground(cur,scl,[a,b],current_year=2025)
        weighted,e=fuse_ground(cur,scl,[a,dict(b,viewWeight=.7)],current_year=2025)
        self.assertTrue(np.array_equal(d['fillMask'],e['fillMask']))
        self.assertTrue(np.array_equal(d['validMask'],e['validMask']))
        self.assertTrue(np.array_equal(weighted[scl==5],cur[scl==5]))
        self.assertEqual(int(weighted[100,100,0]),int(ordinary[100,100,0])+1)
        rejected,f=fuse_ground(cur,scl,[a,dict(b,viewWeight=.001)],current_year=2025)
        self.assertTrue(np.array_equal(ordinary,rejected))
        self.assertFalse(e['depthSource'])

    def test_excess_unreliable_overlap_is_rejected(self):
        ref = real_looking()
        c, scl = cloudy(ref, slice(0, 251), slice(0, W))
        out, d = fuse_ground(c, scl, [scene(ref + 4, 2023), scene(ref - 6, 2024)], current_year=2025)
        self.assertFalse(d['filledPixels'])
        self.assertTrue(np.array_equal(out, c))


if __name__ == '__main__':
    unittest.main()
