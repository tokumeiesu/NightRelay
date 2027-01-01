export function reservedSpan(lead, devices) {
  if (typeof lead !== 'number' || !Number.isFinite(lead) || !Array.isArray(devices)) {
    return null;
  }

  let farthest = -Infinity;
  for (let i = 0; i < devices.length; i += 1) {
    const distance = devices[i];
    if (typeof distance !== 'number' || !Number.isFinite(distance) || distance < 0 || distance > 60) {
      return null;
    }
    if (distance > farthest) {
      farthest = distance;
    }
  }

  const near = Math.max(8, farthest + 1.5);
  const far = Math.min(lead - 2, near + 26, 55);
  if (far - near < 8) {
    return null;
  }

  return { near, far };
}

