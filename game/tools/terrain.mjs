// Bounded decoder for 8-bit RGB/RGBA, non-interlaced Terrarium PNG tiles.
import {inflateSync} from 'node:zlib';
function crc32(b){let c=0xffffffff;for(const x of b){c^=x;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return (c^0xffffffff)>>>0;}
export function decodeTerrain(png,n=65,encoding="terrarium",crop=[0,0,1,1],{allowGsiNoData=false}={}){
 if(!Array.isArray(crop)||crop.length!==4||!crop.every(Number.isFinite)||crop[0]<0||crop[1]<0||crop[2]>1||crop[3]>1||crop[2]<=crop[0]||crop[3]<=crop[1])throw Error('Invalid terrain bounds');
 if(!Number.isInteger(n)||n<2||n>129||png.length>4*1024*1024||png.subarray(0,8).toString('hex')!=='89504e470d0a1a0a')throw Error('Invalid terrain PNG');
 let w,h,c,parts=[],end=false;
 for(let p=8;p+12<=png.length;){let len=png.readUInt32BE(p),type=png.toString('ascii',p+4,p+8);if(len>png.length-p-12)throw Error('Truncated PNG');let b=png.subarray(p+8,p+8+len);if(crc32(png.subarray(p+4,p+8+len))!==png.readUInt32BE(p+8+len))throw Error('PNG CRC mismatch');p+=len+12;
 if(type==='IHDR'){if(w||len!==13)throw Error('Invalid IHDR');w=b.readUInt32BE(0);h=b.readUInt32BE(4);c=b[9]===2?3:b[9]===6?4:0;if(!w||!h||w>1024||h>1024||b[8]!==8||!c||b[10]||b[11]||b[12])throw Error('Unsupported terrain PNG format');}
 else if(type==='IDAT'){if(!w)throw Error('Missing IHDR');parts.push(b);}else if(type==='IEND'){end=true;break;}}
 if(!end||!parts.length)throw Error('Incomplete terrain PNG');let stride=w*c,raw=inflateSync(Buffer.concat(parts),{maxOutputLength:h*(stride+1)});if(raw.length!==h*(stride+1))throw Error('Unexpected PNG size');let pixels=Buffer.alloc(h*stride);
 const paeth=(a,b,c)=>{let p=a+b-c,da=Math.abs(p-a),db=Math.abs(p-b),dc=Math.abs(p-c);return da<=db&&da<=dc?a:db<=dc?b:c};
 for(let y=0;y<h;y++){let f=raw[y*(stride+1)];if(f>4)throw Error('Invalid PNG filter');for(let x=0;x<stride;x++){let i=y*stride+x,a=x>=c?pixels[i-c]:0,b=y?pixels[i-stride]:0,d=y&&x>=c?pixels[i-stride-c]:0;pixels[i]=(raw[y*(stride+1)+1+x]+[0,a,b,Math.floor((a+b)/2),paeth(a,b,d)][f])&255;}}
 const val=(x,y)=>{let i=y*stride+x*c;if(c===4&&pixels[i+3]!==255)return NaN;if(encoding==="gsi"){let v=pixels[i]*65536+pixels[i+1]*256+pixels[i+2];if(v===8388608)return NaN;return (v>=8388608?v-16777216:v)/100;}return pixels[i]*256+pixels[i+1]+pixels[i+2]/256-32768};
 // Preserve missing cells only for the opt-in GSI local surface; never
 // coerce a zero-weight missing neighbor into invalidating an edge vertex.
 const heights=[];for(let y=0;y<n;y++)for(let x=0;x<n;x++){
  const sx=(crop[0]+x/(n-1)*(crop[2]-crop[0]))*(w-1),sy=(crop[1]+y/(n-1)*(crop[3]-crop[1]))*(h-1);
  const ix=Math.floor(sx),iy=Math.floor(sy),u=sx-ix,v=sy-iy,jx=Math.min(ix+1,w-1),jy=Math.min(iy+1,h-1);
  const mix=(a,b,k)=>k===0?a:k===1?b:a*(1-k)+b*k;
  const z=mix(mix(val(ix,iy),val(jx,iy),u),mix(val(ix,jy),val(jx,jy),u),v);
  if(Number.isNaN(z)&&encoding==='gsi'&&allowGsiNoData){heights.push(null);continue;}
  if(!Number.isFinite(z)||z< -12000||z>10000)throw Error('Invalid elevation');heights.push(z);
 }
 return {n,heights,datum:'mean-sea-level',source:'Re:Earth Terrain / Mapterhorn (CC BY 4.0)'};
}
