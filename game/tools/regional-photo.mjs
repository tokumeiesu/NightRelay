// Official on-demand Swiss imagery; no bulk prefetch. Source is kept separate.
export const SWISS='swisstopo SWISSIMAGE | https://www.swisstopo.admin.ch/en/orthoimage-swissimage-10';
export function swiss(t){if(!Number.isInteger(t.z)||t.z<8||t.z>18||![t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**t.z))return false;const n=2**t.z,lon=(t.x+.5)/n*360-180,lat=Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5)/n)))*180/Math.PI;return lon>=5.95&&lon<=10.5&&lat>=45.82&&lat<=47.81;}
export function swissUrl(t){if(!swiss(t))throw Error('Outside Swiss imagery region');return `https://wmts.geo.admin.ch/1.0.0/ch.swisstopo.swissimage/default/current/3857/${t.z}/${t.x}/${t.y}.jpeg`;}
