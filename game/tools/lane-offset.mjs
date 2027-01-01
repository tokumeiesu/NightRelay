const MAX_COORD = 1e9;
const MAX_OFFSET = 1e6;
const MIN_SEGMENT_LENGTH = 1e-12;
const MIN_BISECTOR_LENGTH = 1e-12;
const MITER_LIMIT = 2;

function validatePoint(point, index) {
  if (!Array.isArray(point) || point.length !== 2) {
    throw new TypeError(`Point at index ${index} must be a [x, y] pair`);
  }
  const x = point[0];
  const y = point[1];
  if (typeof x !== 'number' || typeof y !== 'number') {
    throw new TypeError(`Point coordinates at index ${index} must be numbers`);
  }
  if (!Number.isFinite(x) || !Number.isFinite(y)) {
    throw new RangeError(`Point coordinates at index ${index} must be finite`);
  }
  if (Math.abs(x) > MAX_COORD || Math.abs(y) > MAX_COORD) {
    throw new RangeError(`Point coordinates at index ${index} exceed ±${MAX_COORD} m`);
  }
  return [x, y];
}

/**
 * Compute a parallel polyline offset in planar metres with one shared joined
 * vertex per internal corner using a miter bounded to 2 * abs(offset).
 *
 * Positive offsets shift left of segment direction (-dy/L, dx/L); negative
 * offsets shift right.
 *
 * @param {Array<[number, number]>} points - Open polyline vertices in metres.
 * @param {number} offset - Signed perpendicular offset in metres.
 * @returns {Array<[number, number]>} Offset polyline vertices.
 */
export function joinedOffsets(points, offset) {
  if (typeof offset !== 'number') {
    throw new TypeError('offset must be a number');
  }
  if (!Number.isFinite(offset)) {
    throw new RangeError('offset must be finite');
  }
  if (Math.abs(offset) > MAX_OFFSET) {
    throw new RangeError(`offset must be within ±${MAX_OFFSET} m`);
  }
  if (!Array.isArray(points)) {
    throw new TypeError('points must be an array of [x, y] pairs');
  }
  if (points.length < 2) {
    throw new RangeError('points must contain at least 2 vertices');
  }

  const validated = new Array(points.length);
  for (let i = 0; i < points.length; i++) {
    validated[i] = validatePoint(points[i], i);
  }

  if (offset === 0) {
    return validated;
  }

  // Collapse consecutive zero-length steps while mapping each input index back.
  const unique = [validated[0]];
  const groupIndex = new Array(validated.length);
  groupIndex[0] = 0;
  for (let i = 1; i < validated.length; i++) {
    const prev = unique[unique.length - 1];
    const curr = validated[i];
    if (Math.hypot(curr[0] - prev[0], curr[1] - prev[1]) > MIN_SEGMENT_LENGTH) {
      unique.push(curr);
    }
    groupIndex[i] = unique.length - 1;
  }

  if (unique.length < 2) {
    throw new RangeError('points must contain at least one non-zero-length segment');
  }

  const normals = new Array(unique.length - 1);
  for (let i = 0; i < unique.length - 1; i++) {
    const dx = unique[i + 1][0] - unique[i][0];
    const dy = unique[i + 1][1] - unique[i][1];
    const len = Math.hypot(dx, dy);
    normals[i] = [-dy / len, dx / len];
  }

  const maxMiter = MITER_LIMIT * Math.abs(offset);
  const uniqueOffsets = new Array(unique.length);

  for (let i = 0; i < unique.length; i++) {
    const px = unique[i][0];
    const py = unique[i][1];
    let mx;
    let my;

    if (i === 0) {
      mx = offset * normals[0][0];
      my = offset * normals[0][1];
    } else if (i === unique.length - 1) {
      const last = normals[normals.length - 1];
      mx = offset * last[0];
      my = offset * last[1];
    } else {
      const n0 = normals[i - 1];
      const n1 = normals[i];
      const bx = n0[0] + n1[0];
      const by = n0[1] + n1[1];
      const bLen = Math.hypot(bx, by);

      if (bLen <= MIN_BISECTOR_LENGTH) {
        // Exact (or near-exact) 180-degree reversal: keep offset perpendicular.
        mx = offset * n0[0];
        my = offset * n0[1];
      } else {
        // Unclamped miter length is 2 * |offset| / bLen, so bLen >= 1 stays within limit.
        const effectiveBLen = Math.max(bLen, 1);
        const scale = (2 * offset) / (bLen * effectiveBLen);
        mx = scale * bx;
        my = scale * by;
      }
    }

    const mLen = Math.hypot(mx, my);
    if (mLen > maxMiter) {
      const clamp = maxMiter / mLen;
      mx *= clamp;
      my *= clamp;
    }

    let ox = px + mx;
    let oy = py + my;
    if (!Number.isFinite(ox) || !Number.isFinite(oy)) {
      throw new RangeError('Computed offset coordinate is non-finite');
    }

    // Guard against 1-ULP overshoot after adding mx/my to px/py.
    for (let k = 0; k < 4; k++) {
      const actualDist = Math.hypot(ox - px, oy - py);
      if (actualDist <= maxMiter) break;
      const clamp = (maxMiter / actualDist) * (1 - Number.EPSILON);
      mx *= clamp;
      my *= clamp;
      ox = px + mx;
      oy = py + my;
    }
    uniqueOffsets[i] = [ox, oy];
  }

  const result = new Array(validated.length);
  for (let i = 0; i < validated.length; i++) {
    const p = uniqueOffsets[groupIndex[i]];
    result[i] = [p[0], p[1]];
  }
  return result;
}
