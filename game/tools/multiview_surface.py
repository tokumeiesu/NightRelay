"""Conservative XYZ/normal fusion of already triangulated stereo samples.

Observations are in a common patch-local east/north/up frame in metres.
Rasters and building-height data are not observations. A raw point supported
by two cameras stays available without upgrading it to a multi-camera point.
"""
from itertools import product
import numpy as np

MAX_BATCHES = 8
MAX_POINTS = 30000
_BUCKET_MAX = 16
_CONE = tuple(product((-1, 0, 1), repeat=3))


def _empty():
    return dict(xyz=np.empty((0, 3), 'f8'), normals=np.empty((0, 3), 'f8'),
                camera_counts=np.empty(0, 'u1'), confirmed=np.empty(0, bool),
                used_pair_counts=np.empty(0, 'u1'), base_refs=np.empty((0, 2), 'i4'),
                normal_shift_m=np.empty(0, 'f8'), confidence=np.empty(0, 'u1'))


def _norm(x):
    return np.linalg.norm(x, axis=-1)


def _unit(v):
    norms = _norm(v)
    return v / np.maximum(.000001, norms)[..., None]


def _inputs(batches, max_points):
    # Different labels cannot upgrade two viewpoints into three when origins
    # are coincident. Conversely a repeated identifier must retain its pose.
    origins = {}
    physical = []
    out = []
    used = 0
    for batch_id, b in enumerate(batches):
        if not isinstance(b, dict):
            raise ValueError('stereo batch type')
        raw = np.asarray(b.get('xyz'))
        if raw.ndim != 2 or raw.shape[1] != 3:
            raise ValueError('stereo point shape')
        n = len(raw)
        used += n
        if used > max_points:
            raise ValueError('multi-view point budget')
        xyz = np.asarray(raw, 'f8')
        normals = np.asarray(b.get('normal'), 'f8')
        c = np.asarray(b.get('centres'), 'f8')
        ids = b.get('cameras')
        if (normals.shape != xyz.shape or c.shape != (2, 3) or not np.isfinite(c).all()
                or np.max(np.abs(c), initial=0.) > 1e7 or not isinstance(ids, (list, tuple))
                or len(ids) != 2 or ids[0] == ids[1] or any(not isinstance(i, (str, int)) for i in ids)):
            raise ValueError('stereo camera or normal input')
        cam = []
        for i, ctr in zip(ids, c):
            if i in origins:
                a, known = origins[i]
                if _norm(a - ctr) > .06:
                    raise ValueError('same camera identifier changed pose')
                cam.append(known)
            else:
                nearest = next((j for j, a in enumerate(physical) if _norm(a - ctr) < .25), None)
                if nearest is None:
                    nearest = len(physical)
                    physical.append(ctr.copy())
                cam.append(nearest)
                origins[i] = (ctr.copy(), nearest)
        u = np.asarray(b.get('uncertainty', .08), 'f8')
        if u.ndim == 0:
            u = np.full(n, float(u), 'f8')
        if u.shape != (n,):
            raise ValueError('uncertainty array')
        valid = np.asarray(b.get('valid', np.ones((n, 2), bool)))
        if valid.shape not in ((n,), (n, 2)) or valid.dtype != bool:
            raise ValueError('stereo validity array')
        # A normal must point toward the observed side. Two-only observations
        # may remain usable near grazing incidence, but cannot confirm others.
        ok = np.isfinite(xyz).all(axis=1) & np.all(abs(xyz) <= 10000., axis=1)
        ok &= np.isfinite(normals).all(axis=1) & (_norm(normals) > .02)
        ok &= np.isfinite(u) & (u > 0) & (u <= 3.)
        ok &= valid if valid.ndim == 1 else valid.all(axis=1)
        normals = _unit(normals)
        look = xyz[:, None, :] - c[None, :, :]
        dist = _norm(look)
        los = _unit(look)
        visibility = (-normals[:, None, :]*los).sum(axis=2)
        stereo_angle = np.sum(los[:, 0] * los[:, 1], axis=1)
        # Both directions and parallax must be real. Nearly identical physical
        # origins or a tiny angle do not establish metric stereo.
        base = ok & (cam[0] != cam[1]) & (dist.min(axis=1) > .25)
        base &= (stereo_angle < .99990) & (stereo_angle > -.15)
        base &= (visibility > -.005).all(axis=1)
        if 'rays' in b:
            rays = np.asarray(b['rays'], 'f8')
            if rays.shape != (n, 2, 3):
                raise ValueError('camera ray shape')
            ray_finite = np.isfinite(rays).all(axis=(1, 2)) & (_norm(rays) > .02).all(axis=1)
            rays = _unit(rays)
            depth = (rays * look).sum(axis=2)
            miss = _norm(look - rays * depth[..., None])
            # Distances are to real calibrated pixel rays, not line endpoints.
            base &= ray_finite & (depth > .25).all(axis=1)
            base &= (miss <= np.minimum(.18, np.maximum(.035, 1.5*u))[:, None]).all(axis=1)
        else:
            rays = los
        qualify = base & (visibility >= .055).all(axis=1)
        rows = np.nonzero(base)[0]
        if len(rows):
            out.append((batch_id, tuple(cam), xyz[rows], normals[rows], u[rows],
                        qualify[rows], rows, rays[rows]))
    return out, physical


def fuse_surface_batches(batches, *, match_m=.20, voxel_m=.25, max_points=24000):
    """Return bounded fused samples, two-only vs confirmed (≥3 unique centers).

    Individual batches provide xyz Nx3, signed world normal Nx3, cameras
    [idL,idR], centres 2x3, and optional accepted rays Nx2x3 (calibrated unit
    bearings), bool valid Nx2, and uncertainty meters (scalar or N).
    Camera names may be reused between stereo pairings only for the same pose.
    Missing rays mean the producer has already certified the stereo point by
    reciprocal correspondence; the helper checks LOS parallax/visibility but
    does not claim a pose verification.
    """
    if (not isinstance(batches, (list, tuple)) or len(batches) > MAX_BATCHES
            or not isinstance(max_points, int) or not 1 <= max_points <= MAX_POINTS
            or not .04 <= match_m <= .40 or not match_m <= voxel_m <= .65):
        raise ValueError('multi-view limits')
    rows, cameras = _inputs(batches, max_points)
    if not rows:
        return _empty()
    per_batch = np.concatenate([np.full(len(r[2]), r[0], 'i4') for r in rows])
    pair = np.concatenate([np.tile(r[1], (len(r[2]), 1)) for r in rows])
    xyz, normal, u, qualify, original, bearings = [
        np.concatenate([r[i] for r in rows], axis=0) for i in range(2, 8)]
    refs = np.stack([per_batch, original], axis=1)
    cell = np.floor(xyz/voxel_m).astype('i4')
    size = len(xyz)
    index = {}
    order = np.lexsort((original, per_batch, u))
    for i in order:
        if not qualify[i]:
            continue
        k = tuple(int(t) for t in cell[i])
        v = index.get(k)
        if v is None:
            index[k] = [i]
        elif len(v) < _BUCKET_MAX:
            v.append(i)

    alive = np.ones(size, bool)
    updated = xyz.copy()
    counts = np.full(size,2,'u1')
    pair_counts = np.ones(size,'u1')
    motions = np.zeros(size,'f8')
    origin = np.asarray(cameras, 'f8')
    for i in order:
        if not alive[i]:
            continue
        found = []
        camera_set = set(map(int,pair[i]))
        sign = normal[i]
        views = 1
        if qualify[i] and len(rows) > 1:
            k = cell[i]
            pool = [j for x, y, z in _CONE
                    for j in index.get((int(k[0]+x), int(k[1]+y), int(k[2]+z)), ())]
            if pool:
                p = np.asarray(pool, 'i4')
                p = p[alive[p] & (per_batch[p] != per_batch[i])]
                if len(p):
                    same = ((pair[p] == pair[i]).all(axis=1) | (pair[p][:, ::-1] == pair[i]).all(axis=1))
                    p = p[~same]
                if len(p):
                    delta = xyz[p] - xyz[i]
                    d2 = np.sum(delta*delta, axis=1)
                    off = delta@sign
                    # Strict signed normal test refuses opposite-facing walls,
                    # even when the two thin faces are in one quarter-metre cell.
                    nfit = normal[p]@sign
                    good = ((d2 <= match_m*match_m) & (nfit >= .94)
                            & (np.abs(off) <= np.minimum(match_m*.68, .025+1.1*(u[p]+u[i]))))
                    p = p[good]
                    if len(p):
                        d = xyz[p] - xyz[i]
                        # Both exact calibrated rays of every contributing
                        # stereo pair must individually support the anchor
                        # neighbourhood. Do not vote across a projected edge.
                        v = xyz[i][None, None, :] - origin[pair[p]]
                        depth = (v*bearings[p]).sum(axis=2)
                        ray_gap = _norm(v - bearings[p]*depth[..., None])
                        allowed = (depth > .25).all(axis=1) & ((ray_gap <= match_m).all(axis=1))
                        p, d = p[allowed], d[allowed]
                        if len(p):
                            score = _norm(d) + np.abs(d@sign)*.45 + .07*u[p]
                            for j in p[np.lexsort((original[p], per_batch[p], score))]:
                                cid = set(map(int,pair[j]))
                                known_dirs = _unit(origin[sorted(camera_set)] - xyz[i])
                                distinct = {a for a in cid-camera_set
                                    if np.max(known_dirs @ _unit(origin[a]-xyz[i])) < .99998}
                                if not distinct:
                                    continue
                                # Never vote in a broadly shifted secondary
                                # estimate in a direction inconsistent with
                                # the other stereo pairing touching this point.
                                nd = float((xyz[j]-xyz[i])@sign)
                                if any(abs(nd-v[1]) > .045+match_m*.25 for v in found):
                                    continue
                                found.append((int(j),nd))
                                camera_set.update(distinct)
                                views += 1
        move = 0.
        if len(camera_set) >= 3 and found:
            ll = [i]+[r[0] for r in found]
            offsets = np.array([0.]+[r[1] for r in found])
            # Don't imply pair errors are statistically independent when
            # the left camera was shared. This is a bounded surface correction,
            # never a full average of silhouettes or positions along the wall.
            weights = 1./np.maximum(.035, u[ll])**1.35
            if len(offsets) > 2:
                median = float(np.median(offsets))
                weights *= np.minimum(1., (.025+match_m*.12)/np.maximum(.001,np.abs(offsets-median)))
            move = float(np.clip(np.average(offsets, weights=weights), -.07, .07))
            updated[i] = xyz[i] + move*normal[i]
            motions[i] = move
            counts[i] = len(camera_set)
            pair_counts[i] = views
            for j, _ in found:
                # Preserve every accepted input row and the tangent-plane
                # coordinates used by its own original camera texture.
                shift = float(np.clip((updated[i]-xyz[j])@normal[j], -.07, .07))
                updated[j] = xyz[j] + shift*normal[j]
                motions[j] = shift
                counts[j] = len(camera_set)
                pair_counts[j] = views
                alive[j] = False
        alive[i]=False
    return dict(xyz=updated, normals=normal, camera_counts=counts,
                confirmed=counts>=3, used_pair_counts=pair_counts,
                base_refs=refs, normal_shift_m=motions,
                confidence=np.minimum(counts,4))
