// Source-pixel coordinates expressed in the reference sheets' 3488 x 2906 and
// 3776 x 2669 design spaces. Equirectangular UVs keep the high resolution originals.
// Keys before a dot are JP: sign identifiers. Suffixes choose individual pictograms,
// handedness and layout, or the exact legend when the numeric value is fixed.
// "sample" is a literal destination, NEVER a fallback label on a different road.
export const signs = new Map();
const outline = {rect:0,circle:1,diamond:2,stop:3,crossing:4,route:5,hex:6,right:7,left:8,vertical:9,pill:10,express:11};
function put(k,sheet,x,y,r,b,shape='rect',width=60,sample=''){
 const w=sheet?3776:3488,h=sheet?2669:2906;
 const face=[sheet,Math.round(65535*x/w),Math.round(65535*y/h),Math.round(65535*r/w),Math.round(65535*b/h),outline[shape],width];
 signs.set(k,{key:k,face,sample});
}
function row(codes,ys,shapes='circle',xs=null,ws=null){
 const keys=codes.split(' '),n=keys.length;
 for(let i=0;i<n;i++){
  const x=xs?xs[i]:(n===13?220.5+i*253.58:0),w=ws?.[i]??194;
  const [y,b]=Array.isArray(ys[0])?ys[i]:ys,shape=typeof shapes==='string'?shapes:shapes[i];
  const k=keys[i];const size=k.startsWith('5')?58:shape==='diamond'?67:shape==='crossing'?62:shape==='stop'?80:60;
  put(k,0,x-w*.5,y,x+w*.5,b,shape,Math.round(size*Math.min(1.24,w/(b-y))));
 }
}
const even=(start,pitch,n=13)=>Array.from({length:n},(_,i)=>start+pitch*i);
const repeat=(s,n)=>Array(n).fill(s);
const shifted=even(224,253);
row('301 302 303 304 305 306 307 308 309 310 310-2 312 313',[68,262],'circle',shifted);
row('314 315.8-20 316.8-20 327-9 319 324.30 323.50 320.5.5 321.3.3 322.2.2 331 332 330-B',
 [...repeat([312,506],12),[321,498]],[...repeat('circle',10),'rect','rect','stop'],shifted);
row('329-B 201-A 201-B.R 201-C 201-D 201-2 202.R 203.R 202.L 203.L 204.R 205.R 204.L',
 [[565,741],...repeat([556,750],12)],['stop',...repeat('diamond',12)]);
row('205.L 206.L 206.R 211.L 211.R 212 210.L 209-3 209-2.L 212-2 208-2 209 207-B',[800,994],'diamond');
row('213 214-2 208 212-3.10 212-4.10 215 214 311-A 311-B 311-C 311-D.L 311-D.R 311-F.DL',
 [1044,1238],[...repeat('diamond',7),...repeat('circle',6)]);
row('311-F.DR 311-F.UL 311-F.UR 311-E 325 325-2 325-4 325-3 327.BUS 327.TAXI 327.HGV 327.BUS-TAXI 327-8',[1288,1482]);
row('328 327-4 327-5 327-11 327-12 327-13 327-7.A 327-2 327-3 327-6 326-A.L 326-B 326-A.R',
 [...repeat([1533,1727],6),[1557,1703],[1557,1703],[1533,1727],[1533,1727],[1573,1687],[1533,1727],[1573,1687]],
 ['circle',...repeat('rect',12)],[...even(220.5,260.4,11),3044,3264],[...repeat(194,11),113,194]);
row('327-7.STRAIGHT 327-7.LEFT 327-7.RIGHT 327-7.LEFT-THROUGH 327-10 326-2-B 326-2-A.L 505-A 507-A 506 505-C 506-2 507-D',
 [...repeat([1778,1972],6),[1818,1932],...repeat([1844,1906],3),[1824,1926],[1852,1898],[1778,1972]],
 [...repeat('rect',4),'circle',...repeat('rect',7),'circle'],[220,481,741,1002,1262,1482,1702,1962,2223,2483,2744,3004,3264],[...repeat(194,5),113,...repeat(194,7)]);
row('507-C 507-B 505-B 508 508-2 502.WEEKDAY 502.8-20 501.AHEAD100 501.FROM50 503-A.HGV 503-A.EXCEPT-MOPED 510.NOISE 510.PEOPLE',
 [[2022,2124],[2050,2096],[2050,2096],[2037,2110],[2042,2104],[2037,2110],[2037,2110],[2042,2104],[2029,2118],[2042,2104],[2029,2118],[2050,2096],[2050,2096]],'rect');
row('501.CITY 501.WARD 510.ONCOMING 509 509-2 509-3 509-4 509-5 510.SHOULDER 503-B.HGV 503-B.BUS 503-C.3 503-D',
 [...repeat([2203,2265],3),[2211,2257],...repeat([2197,2271],5),[2185,2283],[2193,2275],[2176,2293],[2204,2264]],'rect');
row('513 514 SAFE.30 407-A 407-B 407-2 407-3 405 404 406 403 402 406-2',
 [[2431,2473],[2431,2473],[2353,2551],...repeat([2343,2561],4),...repeat([2355,2549],6)],
 [...repeat('rect',3),...repeat('crossing',4),...repeat('rect',6)]);
row('401 408 409-A.HEIGHT-TURN 409-A.HEIGHT 409-B.WEIGHT-TURN 409-B.WEIGHT 120-A 121-A.COMPACT 122-A.COMPACT 123-A.COMPACT 124-A.COMPACT 125-A.COMPACT 126-A.COMPACT 116-5 117-3-A',
 [[2644,2838],[2644,2838],...repeat([2675,2809],4),[2675,2807],...repeat([2644,2838],7),[2705,2777]],
 ['rect','rect','left','hex','left','hex',...repeat('rect',9)],
 [220,474,729,983,1238,1491,1746,1967,2155,2342,2509,2677,2858,3044,3264],[...repeat(194,7),126,126,126,90,90,126,126,194]);

// More than one panel can illustrate a single code. Independent rectangles
// also let us use the station, rest area and route shields as components.
function guide(k,x,y,r,b,sample='',shape='rect',width=0){
 put(k,1,x,y,r,b,shape,width||Math.max(44,Math.min(530,Math.round((r-x)*1.55))),sample);
}
guide('101',316,325,471,420,'温泉町');
guide('102-A',495,325,651,420,'静岡県');
guide('102-A.CREST',672,325,882,420,'東京都');
guide('102-B',902,323,1095,437,'静岡県');
guide('103-A',1128,324,1283,479,'東名高速');
guide('103-B',1328,324,1483,479,'首都高速');
guide('103-B.NUMBER',1518,325,1708,481,'渋谷');
guide('104.ENTRY',2068,324,2223,479,'名神高速');
guide('104.TURN',2245,324,2401,479,'東名高速');
guide('104.DISTANCE',2422,324,2577,479,'厚木');
guide('104.AHEAD',2596,324,2752,479,'厚木');
guide('105-A',2826,324,3061,517,'国分寺');
guide('105-A.REF',3084,324,3320,517,'国分寺');
guide('105-B',313,558,518,690,'熱海');
guide('105-B.REF',547,558,750,690,'熱海');
guide('105-C',547,726,751,793,'鎌倉');
guide('106-A',769,558,981,679,'日本橋');
guide('106-A.THREE',1004,558,1215,748,'東京');
guide('106-B',1233,558,1473,751,'横浜');
guide('106-C',1490,558,1708,734,'銀座');
guide('107-A',2065,556,2212,680,'大阪');
guide('107-B',2065,709,2212,791);
guide('108-A',2229,560,2482,797,'日本橋');
guide('108-B',2496,560,2752,689,'日本橋');
guide('108-B.L',2494,706,2571,815,'上馬');guide('108-B.C',2586,706,2662,815,'日本橋');guide('108-B.R',2675,706,2754,815,'大森');
guide('108-2-A',2763,560,3016,776,'日本橋');
guide('108-2-A.EXP',3031,560,3268,775,'磐田');
guide('108-2-A.REF',3278,560,3522,775,'神山');
guide('108-2-B',319,874,622,1024,'日本橋');
guide('108-2-B.L',316,1045,408,1178,'上馬');guide('108-2-B.C',424,1045,516,1178,'日本橋');guide('108-2-B.R',530,1045,623,1178,'大森');
guide('108-2-C',637,873,862,1095,'名古屋');
guide('108-2-D',877,873,1101,972);
guide('108-2-E',877,1003,1046,1103,'大阪');
guide('108-2-E.REF',1059,1003,1235,1131,'小田原');
guide('108-3',1250,877,1474,1080,'市ケ谷');
guide('108-3.REF',1485,877,1708,1080,'市ケ谷');
guide('108-4',2067,877,2290,1056,'市ケ谷');
guide('108-4.REF',2309,877,2533,1056,'市ケ谷');
guide('108-4.CURVE',2556,877,2778,1078,'川崎');
guide('109',2807,877,3050,957,'横浜');
guide('110-A',3072,878,3260,1025,'横浜');
guide('110-B',3073,1061,3217,1151,'西神田');
guide('111-A',3300,878,3502,1025,'京都');
guide('111-B',3309,1061,3474,1151,'江戸橋');
guide('112-A',313,1255,507,1372,'横浜');
guide('112-B',528,1255,685,1356,'西神田');
guide('113-A',708,1255,908,1347);
guide('113-A.NUMBER',708,1355,908,1405,'横浜');
guide('113-B',930,1255,998,1357);
guide('113-B.NUMBER',930,1366,1000,1405,'横浜');
guide('114-A',1023,1255,1178,1350,'錦ヶ浦');
guide('114-B',1214,1224,1420,1311,'東京駅');
guide('114-B.STATION',1214,1337,1427,1427,'東京駅');
guide('114-B.PARK',1443,1224,1709,1288,'日比谷公園','pill');
guide('114-C',2068,1224,2270,1346,'富士川');
guide('114-C.SPAN',2068,1356,2270,1394,'780m');
guide('114-2-A',2306,1224,2475,1321,'虎ノ門');
guide('114-2-B',2537,1223,2605,1408,'赤坂見附');
guide('115',2674,1223,2861,1320,'1km');
guide('116',2935,1223,3178,1317,'緑川');
guide('116.STATION',3242,1222,3486,1291,'清流茶屋かわはら');
guide('116.PA',3242,1297,3486,1336,'用瀬');
guide('116-2-A',316,1481,554,1669,'富士川');
guide('116-2-A.CAFE',566,1481,731,1613,'中井');
guide('116-2-B',745,1481,962,1599,'大黒');
guide('116-2-C',769,1632,965,1722,'清流茶屋かわはら');
guide('116-3-A',994,1481,1233,1669,'富士川');
guide('116-3-A.CAFE',1253,1481,1418,1613,'中井');
guide('116-3-B',1443,1481,1661,1599,'大黒');
guide('116-4',2069,1484,2168,1643);
guide('116-5.BLUE',2229,1482,2340,1642);
guide('116-6',2405,1484,2506,1643);
guide('117-A',2574,1482,2714,1623);
guide('117-B',2756,1483,2828,1617);
guide('117-2',2873,1483,3016,1597,'名古屋');
guide('117-2.MAIN',3080,1483,3223,1597);
guide('117-3-A.BLUE',3285,1483,3499,1569);
guide('117-3-B',3285,1605,3499,1684);
guide('118-A',313,1773,483,1936,'142','route',63);
guide('118-B',519,1772,724,1841,'142','right');
guide('118-C',516,1865,722,1938,'142','hex');
guide('118-2-A',753,1773,915,1919,'142','hex',62);
guide('118-2-B',956,1772,1160,1841,'42','right');
guide('118-2-C',956,1865,1160,1938,'42','hex');
guide('118-2-B.LOCAL',1184,1772,1377,1841,'142','right');
guide('118-2-C.LOCAL',1184,1865,1377,1938,'142','hex');
guide('118-3.E1',1410,1773,1534,1867,'E1','rect',72);
guide('118-3.C4',1543,1773,1667,1867,'C4','rect',72);
guide('118-3.E56',1410,1874,1566,1962,'E56','rect',86);
guide('118-4-A',2068,1771,2232,1885,'20t','hex');
guide('118-4-B',2279,1771,2414,1885,'20t','left');
guide('118-5-A',2440,1771,2605,1885,'3.8m','hex');
guide('118-5-B',2630,1771,2765,1885,'3.8m','left');
guide('118-5-C',2797,1771,2959,1885,'3.8m','hex');
guide('118-5-D',3016,1771,3148,1885,'3.8m','left');
guide('118-4-5.BOTH',3172,1770,3338,1884,'20t/3.8m','right');
guide('118-4-5.AHEAD',3361,1770,3523,1884,'20t/3.8m','hex');
guide('119-A',314,2022,571,2099,'青山通り','right');
guide('119-B',314,2132,571,2210,'青山通り','hex');
guide('119-C',601,2022,665,2251,'青山通り','vertical');
guide('119-D',701,2022,800,2152,'渋谷線','express');
guide('120-A.LEFT',828,2022,1042,2170);
guide('120-B',1075,2022,1281,2189,'小田原');
for (const [code,a,b,c] of [
 ['121',[1308,2022,1412,2173],[1428,2022,1589,2124],[1604,2022,1707,2124]],
 ['122',[2067,2022,2172,2173],[2202,2022,2364,2124],[2395,2022,2497,2124]],
 ['123',[2534,2022,2637,2173],[2668,2022,2831,2124],[2854,2022,2958,2124]],
 ['124',[2995,2022,3099,2206],[3135,2022,3390,2124],[3414,2022,3518,2173]],
 ['125',[313,2298,417,2481],[437,2298,696,2401],[437,2423,541,2574]],
 ['126',[715,2298,819,2449],[836,2298,997,2401],[854,2423,957,2526]]
]) for (const [i,box] of [a,b,c].entries())guide(code+'-'+'ABC'[i],...box,'','rect',i===1?115:58);
guide('FREE',1080,2296,1217,2455,'南九州道');
guide('TOLL',1226,2296,1367,2455,'南九州道');
guide('CHAIN',1383,2296,1562,2424);
guide('CHEVRON',1384,2461,1475,2572,'','rect',48);
guide('RADIO',1573,2296,1707,2440,'1620');
guide('RAIN',2065,2297,2337,2416,'9km/200mm');
guide('SMART.ENTRY',2351,2296,2498,2511,'富士川SA');
guide('SMART.EXIT',2512,2296,2745,2511,'水戸北');
guide('SMART.SA',2758,2296,2996,2493,'富士川');
guide('EXIT.SPECIAL',3010,2296,3364,2511,'五霞');

export const variants = new Map();
for(const [key,plate] of signs){
 const id=key.split('.')[0];
 if(!variants.has(id))variants.set(id,[]);
 variants.get(id).push(plate);
}
// Reflected warnings use the opposite orientation of the same symbol, not
// a mirror of text or digits. Numeric restrictions use a runtime legend.
for(const [id,opposite] of [['201-B.L','201-B.R'],['210.R','210.L'],['209-2.R','209-2.L'],['326-2-A.R','326-2-A.L'],['CHEVRON.R','CHEVRON']]){
 const source=signs.get(opposite);
 signs.set(id,{...source,key:id,face:[...source.face,1]});
}
