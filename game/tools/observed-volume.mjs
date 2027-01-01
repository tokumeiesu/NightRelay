// Only heights explicitly supplied by a geographic source; never substitute floors or defaults.
export function sourceHeight(properties){const h=properties?.height;return typeof h==='number'&&Number.isFinite(h)&&h>=1&&h<=1000?{observedHeight:h,heightProvenance:'overture:height'}:{};}
