const MIN_GRADE = 1;
const MAX_GRADE = 5;
const MIN_HEADING_DOT = 0.96;
const MAX_HEADING_DOT = 1;

function isRecord(value) {
  return value !== null && typeof value === "object" && !Array.isArray(value);
}

function hasOwn(obj, key) {
  return Object.prototype.hasOwnProperty.call(obj, key);
}

function isTrueBoolean(obj, key) {
  return hasOwn(obj, key) && obj[key] === true;
}

function isVerifiedContinuation(entry) {
  if (!isRecord(entry)) {
    return false;
  }

  if (
    !isTrueBoolean(entry, "sameReference") ||
    !isTrueBoolean(entry, "matchingDirections") ||
    !isTrueBoolean(entry, "atSameEndpoint") ||
    !hasOwn(entry, "headingDot")
  ) {
    return false;
  }

  const { headingDot } = entry;
  return (
    typeof headingDot === "number" &&
    Number.isFinite(headingDot) &&
    headingDot >= MIN_HEADING_DOT &&
    headingDot <= MAX_HEADING_DOT
  );
}

function hasSingleVerifiedContinuation(entries) {
  return (
    Array.isArray(entries) &&
    entries.length === 1 &&
    hasOwn(entries, 0) &&
    isVerifiedContinuation(entries[0])
  );
}

export function continuousDeck(spec) {
  if (!isRecord(spec)) {
    return false;
  }

  if (!isTrueBoolean(spec, "verifiedBridge") || !hasOwn(spec, "grade")) {
    return false;
  }

  const { grade } = spec;
  if (
    typeof grade !== "number" ||
    !Number.isInteger(grade) ||
    grade < MIN_GRADE ||
    grade > MAX_GRADE
  ) {
    return false;
  }

  return (
    hasOwn(spec, "start") &&
    hasOwn(spec, "end") &&
    hasSingleVerifiedContinuation(spec.start) &&
    hasSingleVerifiedContinuation(spec.end)
  );
}
