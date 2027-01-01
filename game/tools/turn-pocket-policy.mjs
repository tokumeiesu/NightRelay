const MIN_WIDTH_PER_LANE = 2.75;
const MIN_INFERRED_INBOUND = 3;
const MIN_INFERRED_OPPOSITE = 2;
const MIN_INFERRED_LEAD = 38;
const MIN_EXPLICIT_LEAD = 20;

const TURN_TOKENS = new Set([
  'left',
  'slight_left',
  'sharp_left',
  'through',
  'right',
  'slight_right',
  'sharp_right',
  'reverse',
  'merge_to_left',
  'merge_to_right',
  'none',
]);

function isValidLaneEntry(rawEntry) {
  const entry = rawEntry.trim().toLowerCase();
  if (entry === '') return true;
  const tokens = entry.split(';');
  for (const rawToken of tokens) {
    const token = rawToken.trim();
    if (!TURN_TOKENS.has(token)) return false;
  }
  return true;
}

function matchesExplicitExclusiveTurn(explicit, inbound, innermostIndex, preferredDirection) {
  const lanes = explicit.split('|');
  if (lanes.length !== inbound) return false;

  for (let i = 0; i < lanes.length; i += 1) {
    if (i === innermostIndex) {
      if (lanes[i].trim().toLowerCase() !== preferredDirection) return false;
    } else if (!isValidLaneEntry(lanes[i])) {
      return false;
    }
  }
  return true;
}

export function turnPocket(input) {
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    return null;
  }

  const {
    trafficSide,
    inbound,
    opposite,
    width,
    lead,
    explicit,
    topologyVerified,
    preferredBranch,
    prohibited,
  } = input;

  if (trafficSide !== 'left' && trafficSide !== 'right') {
    return null;
  }

  if (!Number.isSafeInteger(inbound) || inbound < 1) {
    return null;
  }

  if (!Number.isSafeInteger(opposite) || opposite < 0) {
    return null;
  }

  if (typeof width !== 'number' || !Number.isFinite(width) || width <= 0) {
    return null;
  }

  if (typeof lead !== 'number' || !Number.isFinite(lead) || lead < 0) {
    return null;
  }

  if (topologyVerified !== true || preferredBranch !== true || prohibited !== false) {
    return null;
  }

  if (explicit !== null && typeof explicit !== 'string') {
    return null;
  }

  const direction = trafficSide === 'left' ? 'right' : 'left';
  const laneIndex = trafficSide === 'left' ? inbound - 1 : 0;

  if (explicit !== null) {
    if (lead < MIN_EXPLICIT_LEAD) {
      return null;
    }
    if (!matchesExplicitExclusiveTurn(explicit, inbound, laneIndex, direction)) {
      return null;
    }
    return { direction, laneIndex, mode: 'explicit' };
  }

  const totalLanes = inbound + opposite;
  if (
    inbound < MIN_INFERRED_INBOUND ||
    opposite < MIN_INFERRED_OPPOSITE ||
    inbound <= opposite ||
    width < MIN_WIDTH_PER_LANE * totalLanes ||
    lead < MIN_INFERRED_LEAD
  ) {
    return null;
  }

  return { direction, laneIndex, mode: 'inferred' };
}
