"""Cross-date georeferenced ground appearance, never stereo or elevation.

The producer must first project checked RGB and categorical SCL into the same
fixed XYZ cell. This module does not infer the sensor pose, rescale raw frames,
shift correspondences, turn map pixels into walls or publish an elevation.
"""
from __future__ import annotations

import math
import numpy as np

SCHEMA = 'ground-temporal-consensus-v1'
_SCL_CLEAR = (4, 5, 6)  # vegetation, non-vegetated, water
_SCL_BAD = (0, 1, 3, 8, 9, 10)  # no data, saturated, shadow, cloud, cirrus
_SCL_CONTAMINATION = (0, 1, 3, 8, 9, 10, 11)


def _image(v, shape=None):
    a = np.asarray(v)
    if (a.ndim != 3 or a.shape[-1] != 3 or a.dtype != np.uint8 or min(a.shape[:2]) < 32
            or max(a.shape[:2]) > 512 or (shape is not None and a.shape != shape)):
        raise ValueError('ground RGB dimensions or format')
    return a


def _mask(v, shape):
    a = np.asarray(v)
    if a.shape != shape or a.dtype != np.uint8 or np.any(a > 11):
        raise ValueError('ground SCL dimensions or values')
    return a


def _dilate(mask, radius):
    h, w = mask.shape
    pad = np.pad(mask, radius, mode='constant', constant_values=False)
    return np.logical_or.reduce([
        pad[y:y + h, x:x + w]
        for y in range(2 * radius + 1) for x in range(2 * radius + 1)
        if (y - radius) ** 2 + (x - radius) ** 2 <= radius ** 2
    ])


def _box(values, r):
    a = np.pad(values, ((r, r), (r, r)) + ((0, 0),) * (values.ndim - 2), mode='edge')
    d = 2 * r + 1
    s = np.pad(a.cumsum(0, dtype=np.float64).cumsum(1, dtype=np.float64),
               ((1, 0), (1, 0)) + ((0, 0),) * (a.ndim - 2))
    return (s[d:, d:] - s[d:, :-d] - s[:-d, d:] + s[:-d, :-d]) / (d * d)


def _usable(rgb, scl):
    contamination = np.isin(scl, _SCL_CONTAMINATION)
    # Black or all-saturated cells with erroneous clear SCL are not accepted.
    invalid = (np.max(rgb, axis=2) <= 2) | (np.min(rgb, axis=2) >= 253)
    return np.isin(scl, _SCL_CLEAR) & ~_dilate(contamination | invalid, 1)


def _spread(mask):
    y, x = np.nonzero(mask)
    if len(x) == 0:
        return False
    h, w = mask.shape
    return np.ptp(x) >= w * .22 and np.ptp(y) >= h * .22


def _normalize(reference, old, anchors, min_samples, *, is_context=False):
    """A robust bounded per-channel exposure transform on shared clear ground."""
    if np.count_nonzero(anchors) < min_samples or not _spread(anchors):
        return None
    a, b = reference[anchors].astype(np.float32), old[anchors].astype(np.float32)
    a10, a90 = np.quantile(a, [.18, .82], axis=0)
    b10, b90 = np.quantile(b, [.18, .82], axis=0)
    gain = np.ones(3, np.float32)
    informative = (a90 - a10 >= 22) & (b90 - b10 >= 22)
    ratio = (a90 - a10) / np.maximum(1., b90 - b10)
    # Contrast changes or wavelength differences cannot authorize a correction.
    if np.any(informative & ((ratio < .66) | (ratio > 1.45))):
        return None
    gain[informative] = np.clip(ratio[informative], .85, 1.18)
    shift = np.median(a - b * gain, axis=0)
    if np.any(np.abs(shift) > (45 if is_context else 34)):
        return None
    mapped = np.clip(old.astype(np.float32) * gain + shift, 0., 255.)
    error = np.max(np.abs(mapped[anchors] - a), axis=1)
    threshold = 22 if is_context else 14
    if np.median(error) > (19 if is_context else 10) or np.mean(error <= threshold) < (.62 if is_context else .64):
        return None
    return mapped


def _incorrect_shift(cur, mapped, cross_clear, floor):
    """Reject locally detectable grid shifts; never warp a suspect input."""
    cs = cur.astype(np.float32).mean(axis=2)
    ms = mapped.mean(axis=2)
    cs -= _box(cs, 1)
    ms -= _box(ms, 1)
    h, w = cs.shape
    base = cross_clear[2:-2, 2:-2]
    sigma = _box(cs * cs, 1)[2:-2, 2:-2]
    base = base & (sigma > 6.)
    if np.count_nonzero(base) < floor:
        return False  # flat scenes do not justify a geometric realignment
    a = cs[2:-2, 2:-2]
    b = ms[2:-2, 2:-2]
    aligned = float(np.median(np.abs((a - b)[base])))
    if aligned < .75:
        return False
    for dy, dx in ((-2, 0), (2, 0), (0, -2), (0, 2), (-1, 0),
                   (1, 0), (0, -1), (0, 1), (-1, -1), (1, 1), (-1, 1), (1, -1)):
        shifted_mask = cross_clear[2 + dy:h - 2 + dy, 2 + dx:w - 2 + dx]
        shared = base & shifted_mask
        if np.count_nonzero(shared) < max(floor, int(np.count_nonzero(base) * .75)):
            continue
        compare = float(np.median(np.abs((a - b)[shared])))
        shifted = ms[2 + dy:h - 2 + dy, 2 + dx:w - 2 + dx]
        e = float(np.median(np.abs((a - shifted)[shared])))
        if e + .65 < compare * .70:
            return True
    return False


def _context_support(context, ref, clear, records, possible, min_samples):
    """Coarse external context may support only low-frequency dated colour.

    No context pixels are written. The history used is separately usable and
    demonstrably flat over the declared context scale. No fine boundaries or
    height can come from NASA/EOx.
    """
    h, w = clear.shape
    fill = np.zeros((h, w), bool)
    colors = np.zeros_like(ref)
    used = []
    if context is None or not records:
        return fill, colors, used
    sources = [context] if isinstance(context, dict) else list(context)[:2]
    for entry in sources:
        if not isinstance(entry, dict) or not entry.get('coarse') or not entry.get('independent'):
            continue
        source = entry.get('source', entry.get('name', ''))
        if not isinstance(source, str) or not source.strip():
            continue
        source_id = source.casefold()
        # NASA Blue Marble / GIBS is a worldwide contextual mosaic. It does
        # not establish a local dated observation or support single-year fill.
        if any(tag in source_id for tag in ('nasa', 'gibs', 'blue marble', 'bluemarble')):
            continue
        ratio = entry.get('pixelRatio', 0)
        if not isinstance(ratio, (int, float)) or not np.isfinite(ratio) or not 4 <= ratio <= 48:
            continue
        c = _image(entry['rgb'], ref.shape)
        valid = np.asarray(entry.get('valid'))
        if valid.shape != clear.shape or valid.dtype != np.bool_:
            raise ValueError('coarse ground context mask')
        radius = max(3, min(12, int(math.ceil(ratio / 2.))))
        # Use only samples well inside the known footprint of the context.
        cgood = _box(valid.astype(float), radius) >= .999999
        # Coarse NASA/EOx must only be compared with coarse Sentinel colour.
        lf_ref = _box(ref.astype(np.float32), radius)
        usable_anchor = (_box(clear.astype(float), radius) >= .999999) & cgood
        coarse = _normalize(lf_ref, c, usable_anchor, min_samples, is_context=True)
        if coarse is None:
            continue
        for r in records:
            mapped, valid_old, labels, (_, year, _) = r
            if entry.get('year') == year:
                continue
            # Require all surrounding old pixels to be usable and one expected
            # class; do not use coarse agreement to rebuild a shoreline or an
            # image edge (the refined grain never comes from the context).
            uniform = np.zeros((h, w), bool)
            for label in _SCL_CLEAR:
                regular = valid_old & (labels == label)
                uniform |= _box(regular.astype(float), radius) >= .999999
            s = _box(mapped, radius)
            variance = np.maximum(0., _box(mapped * mapped, radius) - s * s)
            flat = np.max(variance, axis=2) < 13.
            agree = np.max(np.abs(s - coarse), axis=2) <= 10.
            mask = possible & ~fill & cgood & uniform & flat & agree
            if np.any(mask):
                colors[mask] = np.uint8(np.rint(s[mask]))
                fill |= mask
                if source not in used:
                    used.append(source)
    return fill, colors, used


def fuse_ground(current_rgb, current_scl, history, context=None, *, current_year=None, coordinate_aligned=False):
    """Return (RGB uint8, diagnostics); only diagnosed fillMask pixels can change.

    A history item has rgb, scl, year (one aligned view per independent year),
    and optional source id and detector-derived color preference. Repeated observations of one year never vote twice.
    At least two agreeing distinct years are normally required. One older
    image may contribute *low-frequency* texture only when a separately
    identified coarse-context source corroborates a flat region. Other holes
    remain unchanged so the caller can retain their original alpha/fallback.
    The production COG reader may declare coordinate_aligned only after
    checking native grids and reprojecting to a common cell. Then the newest
    usable measurement is preserved; previous values are used only at missing
    coordinates and appearance changes are not a rejection criterion.
    No depth, derived roof or wall, building classification or pose is emitted.
    """
    c = _image(current_rgb)
    scl = _mask(current_scl, c.shape[:2])
    if current_year is not None and (
            not isinstance(current_year, (int, np.integer)) or not 2015 <= current_year <= 2100):
        raise ValueError('current ground acquisition year')
    if not isinstance(history, (list, tuple)) or len(history) > 4:
        raise ValueError('temporal history input bound')
    out = c.copy()
    clear = _usable(c, scl)
    explicit_holes = np.isin(scl, _SCL_BAD)
    weak_label = np.isin(scl, (2, 7))  # cast shadow / unclassified
    halo = np.isin(scl, _SCL_CLEAR) & ~clear
    extra_holes = weak_label | halo
    holes = explicit_holes | extra_holes
    h, w = scl.shape
    samples = max(120, int(h * w * .035))
    records = []
    years = set()
    sources = set()
    rejected = 0
    temporal_change = np.zeros((h, w), bool)
    stable = np.zeros_like(temporal_change)
    def newest(entry):
        y = entry.get('year') if isinstance(entry, dict) else None
        return int(y) if isinstance(y, (int, np.integer)) else 0
    ordered = sorted(history, key=newest, reverse=True) if coordinate_aligned else history
    for entry in ordered:
        if not isinstance(entry, dict):
            raise ValueError('history item')
        year = entry.get('year')
        source = entry.get('source', entry.get('id'))
        if (not isinstance(year, (int, np.integer)) or not 2015 <= year <= 2100
                or year in years or (current_year is not None and year >= current_year)
                or (source is not None and (not isinstance(source, str) or source in sources))):
            rejected += 1
            continue
        rgb = _image(entry['rgb'], c.shape)
        label = _mask(entry['scl'], scl.shape)
        if any(np.array_equal(rgb, t[3][0]) and np.array_equal(label, t[2]) for t in records):
            rejected += 1
            continue
        validity = _usable(rgb, label)
        same_class = (label == scl)
        prev_curr = validity & clear
        # An exposure match is not a necessary condition for a dated sample
        # at a vetted coordinate. In this mode keep the actual source RGB.
        if coordinate_aligned:
            mapped = rgb.astype(np.float32)
        else:
            mapped = _normalize(c, rgb, prev_curr & same_class, samples)
            if mapped is None or _incorrect_shift(c, mapped, prev_curr & same_class, samples // 2):
                rejected += 1
                continue
        change = np.max(np.abs(mapped - c), axis=2)
        temporal_change |= prev_curr & (~same_class | (change > 23.))
        stable |= prev_curr & same_class & (change <= 12.)
        years.add(int(year))
        if source is not None:
            sources.add(source)
        weight=entry.get('viewWeight',1.)
        if not isinstance(weight,(int,float)) or not np.isfinite(weight) or not .7 <= weight <= 1.:
            weight=1.
        records.append((mapped, validity, label, (rgb, year, weight)))

    changed = temporal_change.copy()
    n = len(records)
    multi = np.zeros_like(clear)
    context_fill = np.zeros_like(clear)
    context_sources = []
    if not coordinate_aligned:
        votes = np.zeros((h, w), np.uint8)
        sums = np.zeros(c.shape, dtype=np.float32)
        halo_agrees = np.ones((h, w), dtype=bool)
        for mapped, valid, labels, _ in records:
            votes += valid.astype(np.uint8)
            # Even a clear label beside a cloud is not a colour witness unless
            # the undilated newest pixel also agrees with every usable older vote.
            halo_agrees &= ~valid | ((labels == scl) & (np.max(np.abs(mapped - c), axis=2) <= 12.))
        for i in range(n):
            a, va, la, _ = records[i]
            for j in range(i + 1, n):
                b, vb, lb, _ = records[j]
                pair_valid = va & vb
                close = (la == lb) & (np.max(np.abs(a - b), axis=2) <= 14.)
                changed |= pair_valid & ~close
        # A neighbouring recent disagreement signals a probable moving boundary.
        # It cannot authorize transposing an old roof or water edge into the gap.
        stable_neighborhood = ~_dilate(changed, 2)
        eligibility = (explicit_holes | weak_label | (halo & halo_agrees)) & stable_neighborhood
        multi = eligibility & (votes >= 2)
        if np.any(multi):
            denom = np.zeros((h,w),dtype=np.float32)
            # Only color at previously admissible points is weighted. A grazing
            # direction does not create an observation or change a mask/depth.
            for mapped, valid, _, (_,_,weight) in records:
                sums += mapped * (valid*weight)[...,None]; denom += valid*weight
            out[multi] = np.uint8(np.rint(sums[multi] / denom[multi,None]))
            # A newly unmasked halo pixel keeps the newest measured color.
            out[multi & halo] = c[multi & halo]
        context_fill, context_colors, context_sources = _context_support(
            context, c, clear, records, explicit_holes & stable_neighborhood & (votes == 1), samples)
        out[context_fill] = context_colors[context_fill]
    coordinate_fill = np.zeros_like(clear)
    if coordinate_aligned:
        # Measurement availability, native georeference and quality masks
        # determine admission; disagreeing years never veto the latest usable
        # co-located RGB, nor is overlap treated as geometric evidence.
        for mapped, valid, labels, _ in records:
            take = (explicit_holes | extra_holes) & valid & ~coordinate_fill
            # At a contaminated boundary with a labelled land/water class,
            # only use a fallback of that class; never change that edge.
            take &= ~halo | (labels == scl)
            out[take] = np.uint8(mapped[take])
            # Keep a clean-looking recent halo color only if independently
            # corroborated by this observation's same-pixel color.
            keep_recent = take & halo & (np.max(np.abs(mapped - c), axis=2) <= 12.)
            out[keep_recent] = c[keep_recent]
            coordinate_fill |= take
    fill_mask = multi | context_fill | coordinate_fill
    stable_clear = stable & ~changed
    y = c.astype(np.float32).mean(axis=2)
    local_edge = np.abs(y - _box(y, 1)) > 5.
    return out, {
        'schema': SCHEMA, 'sourceYears': sorted(years), 'acceptedHistory': n,
        'rejectedHistory': rejected, 'currentClearPixels': int(np.count_nonzero(clear)),
        'groundConsensusPixels': int(np.count_nonzero(stable_clear)),
        'stableClear': int(np.count_nonzero(stable_clear)),
        'stableEdgePixels': int(np.count_nonzero(stable_clear & local_edge)),
        'changePixels': int(np.count_nonzero(changed)), 'candidateHolePixels': int(np.count_nonzero(holes)),
        'filledPixels': int(np.count_nonzero(fill_mask)), 'multiYearFillPixels': int(np.count_nonzero(multi)),
        'coarseContextFillPixels': int(np.count_nonzero(context_fill)),
        'residualMaskFillPixels': int(np.count_nonzero((multi | coordinate_fill) & extra_holes)),
        'coordinateFallbackPixels': int(np.count_nonzero(coordinate_fill)),
        'unsupportedHolePixels': int(np.count_nonzero(holes & ~fill_mask)),
        'depthSource': False, 'contextSourcesUsed': context_sources,
        'validMask': clear | fill_mask, 'fillMask': fill_mask,
    }
