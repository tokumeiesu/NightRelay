export function inferBalancedOpposing(total, forward, backward, verifiedTwoWay, hasSharedOrConditional) {
  // Inferred fallback: split evenly only with no observed directional evidence.
  if (
    verifiedTwoWay !== true ||
    hasSharedOrConditional !== false ||
    !Number.isInteger(total) ||
    total < 2 ||
    total > 8 ||
    total % 2 !== 0 ||
    forward !== 0 ||
    backward !== 0
  ) {
    return null;
  }

  return { forward: total / 2, backward: total / 2 };
}
