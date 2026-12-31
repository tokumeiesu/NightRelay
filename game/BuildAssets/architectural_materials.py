"""Original Night Relay street materials. Used by the editor-side generator only.

Distances are metres. UV1.x is the building family * 256 + a stable phase.
UV1.y selects the opening or sign, independently of mesh ordering and time.
All lighting parameters are applied to opaque surfaces so moving cameras do
not need to resort layers of transparent interiors along a busy street.
"""
import math

# Single-stroke glyphs on a 0..10 drawing grid. The two mask channels share
# layout so a sign can switch scripts without loading another texture.
STROKES = {
    'ア': '1,2 9,2 7,5|5,4 5,6 4,8 2,9',
    'イ': '9,1 6,4 2,6|6,4 6,9',
    'ウ': '5,1 5,3|1,5 1,3 9,3 8,6 6,8 3,9',
    'オ': '1,3 9,3|7,1 7,9 5,9|6,4 4,6 1,8',
    'カ': '1,3 9,3 8,9 6,9|5,1 4,6 2,9',
    'キ': '1,3 8,2|1,7 9,5|4,1 6,9',
    'コ': '1,2 9,2 9,9|1,8 9,8',
    'サ': '1,3 9,3|3,1 3,6|7,1 7,6 6,8 4,9',
    'シ': '2,1 4,2|1,4 3,5|2,9 5,8 8,5 9,3',
    'ス': '2,2 8,2 6,6 2,9|6,6 9,9',
    'ソ': '1,2 3,5|9,1 8,5 6,8 3,9',
    'チ': '2,2 8,1|1,5 9,5|6,2 6,6 5,8 3,9',
    'ツ': '1,3 2,5|4,2 5,4|9,2 8,6 6,8 3,9',
    'テ': '2,1 8,1|1,4 9,4|6,4 5,7 3,9',
    'ト': '3,1 3,9|3,4 8,6',
    'ナ': '1,4 9,4|6,1 6,5 5,7 3,9',
    'ネ': '4,1 6,2|2,3 8,3 5,6 1,8|5,6 5,9|7,6 9,8',
    'ノ': '8,1 7,4 5,7 2,9',
    'ハ': '3,3 2,6 1,8|6,2 8,5 9,8',
    'ヒ': '2,1 2,8 3,9 9,9|2,5 9,2',
    'ホ': '1,3 9,3|5,1 5,9 3,9|3,5 1,8|7,5 9,8',
    'マ': '1,2 9,2 6,6|3,5 7,9',
    'ミ': '2,1 8,2|3,4 7,5|2,7 8,9',
    'モ': '2,2 8,2|1,5 9,5|4,2 4,8 5,9 9,9',
    'ヤ': '1,4 9,2 7,6|3,1 5,9',
    'ヨ': '2,2 8,2 8,9|2,5 8,5|1,8 8,8',
    'ラ': '2,1 8,1|1,4 9,4 7,7 4,9',
    'リ': '3,1 3,6|7,1 7,6 6,8 4,9',
    'ル': '3,2 3,6 1,9|5,1 5,9 8,7 9,5',
    'レ': '2,1 2,9 6,7 9,4',
    'ワ': '1,5 1,2 9,2 8,6 6,8 4,9',
    'A': '1,9 5,1 9,9|3,6 7,6',
    'B': '2,9 2,1 7,1 8,2 8,4 7,5 2,5|7,5 9,6 9,8 8,9 2,9',
    'C': '9,3 7,1 3,1 1,3 1,7 3,9 7,9 9,7',
    'D': '2,1 2,9 6,9 9,6 9,4 6,1 2,1',
    'E': '9,1 2,1 2,9 9,9|2,5 7,5',
    'F': '9,1 2,1 2,9|2,5 7,5',
    'G': '9,3 7,1 3,1 1,3 1,7 3,9 7,9 9,7 9,5 6,5',
    'H': '1,1 1,9|9,1 9,9|1,5 9,5',
    'I': '3,1 7,1|5,1 5,9|3,9 7,9',
    'J': '2,1 8,1 8,7 6,9 3,9 1,7',
    'K': '2,1 2,9|9,1 2,6|5,4 9,9',
    'L': '2,1 2,9 9,9',
    'M': '1,9 1,1 5,6 9,1 9,9',
    'N': '1,9 1,1 9,9 9,1',
    'O': '3,1 7,1 9,3 9,7 7,9 3,9 1,7 1,3 3,1',
    'P': '2,9 2,1 7,1 9,3 9,4 7,6 2,6',
    'R': '2,9 2,1 7,1 9,3 9,4 7,6 2,6|6,6 9,9',
    'S': '9,2 7,1 3,1 1,3 3,5 7,5 9,7 7,9 3,9 1,8',
    'T': '1,1 9,1|5,1 5,9',
    'U': '1,1 1,7 3,9 7,9 9,7 9,1',
    'V': '1,1 5,9 9,1',
    'W': '1,1 2,9 5,5 8,9 9,1',
    'Y': '1,1 5,5 9,1|5,5 5,9',
    'Z': '1,1 9,1 1,9 9,9'
}
KANA = ('ネオソラ', 'ミナトヤ', 'ツキノワ', 'ハナミチ',
        'カナリア', 'アカツキ', 'ネコノテ', 'ヨリミチ',
        'マチノヒ', 'サカナヤ', 'ホシノヤ', 'ハルノヒ',
        'スミレヤ', 'コトノハ', 'モリノネ', 'オトナミ')
ROMAN = ('RILO', 'ORNA', 'NIVA', 'GLOW',
         'FARO', 'LUMA', 'TILO', 'MINT',
         'VELA', 'OSEN', 'PINE', 'SOBA',
         'KITE', 'NEST', 'VARO', 'RIVA')


def sign_field():
    """Padded 8x8 tiles. Compute each unique glyph once at editor time."""
    cells = {}
    for glyph in set(''.join(KANA+ROMAN)):
        planes = bytearray(64*64)
        for path in STROKES[glyph].split('|'):
            coords = [tuple(9.+4.55*int(v) for v in p.split(',')) for p in path.split()]
            for (x0, y0), (x1, y1) in zip(coords, coords[1:]):
                dx, dy = x1-x0, y1-y0
                length2 = dx*dx+dy*dy
                for y in range(int(min(y0,y1))-5, int(max(y0,y1))+6):
                    for x in range(int(min(x0,x1))-5, int(max(x0,x1))+6):
                        t = min(1., max(0., ((x-x0)*dx+(y-y0)*dy)/length2))
                        d = math.hypot(x-x0-t*dx, y-y0-t*dy)
                        coverage = min(1., max(0., 3.17-d))
                        planes[y*64+x] = max(planes[y*64+x], int(coverage*255+.5))
        cells[glyph] = planes
    kana = [cells[c] for c in ''.join(KANA)]
    roman = [cells[c] for c in ''.join(ROMAN)]
    def pixel(x,y):
        tile, index = (y//64)*8+x//64, (y%64)*64+x%64
        return kana[tile][index], roman[tile][index], 0
    return pixel


# This custom expression is inserted in the M_Surface graph before the
# original daylight split. Ground only samples classified cover and mineral detail.
# Zero NRGround is an exact passthrough for roofs, captured walls and props.
GROUND = r"""
TerrainNormal = float3(0,0,1);
[branch] if (TileWidth < .5) return Original.rgb;
float3 metresWS = World.xyz*.01;
float2 metres = metresWS.xy;
float2 micro = metres * .79;
float3 fines = Texture2DSample(Mineral,MineralSampler,micro).rgb;
float hX = Texture2DSample(Mineral,MineralSampler,micro+float2(.001953125,0)).r;
float hY = Texture2DSample(Mineral,MineralSampler,micro+float2(0,.001953125)).r;
float3 soil = Texture2DSample(Mineral,MineralSampler,metres * .041).rgb;
float3 stain = Texture2DSample(Mineral,MineralSampler,metres.yx * .117).rgb;
float3 c = lerp(float3(.089,.054,.028),float3(.278,.182,.106),saturate(soil.g*.7+stain.b*.41));
float3 face = cross(ddx(metresWS),ddy(metresWS));
float steepness = 1.-abs(face.z)*rsqrt(max(1.e-16,dot(face,face)));
float3 coverage = saturate(CoverRGB.rgb*Presence);
float coast = coverage.b;
float gravel = saturate(RockWeight*Presence);
float escarpment = smoothstep(.155,.395,steepness);
float urban = smoothstep(.035,.24,coverage.r)*(1.-smoothstep(.43,.77,coverage.r));
float ice = saturate(smoothstep(.65,.91,coverage.r)+smoothstep(-120.,110.,metresWS.z-Datum+74.*(soil.g-.5)));
float snow = ice*(1.-smoothstep(.21,.47,steepness+stain.g*.08));
float grass = smoothstep(.034,.32,coverage.g);
float canopy = grass*(1.-smoothstep(.29,.82,coverage.g));
float variation = .39*(fines.r-.47)+.34*(stain.b-.5)+.29*(soil.g-.5);
float3 soilMix=lerp(float3(.038,.065,.018),float3(.218,.235,.071),stain.g);
soilMix=lerp(soilMix,float3(.112,.17,.047),soil.r);
float2 slab=metres/float2(2.1,2.7);
float2 dd=max(fwidth(slab),.0004);
float2 joint=abs(frac(slab+.5)-.5);
float2 grout=(1.-smoothstep(.0016,.0031+dd*.71,joint))*(1.-smoothstep(.006,.053,dd));
float2 cell=floor(slab);
float patch=frac(52.982*frac(dot(cell,float2(.06711056,.00583715))));
float3 concrete=lerp(float3(.166,.16,.148),float3(.323,.313,.29),.39*soil.b+.61*stain.g);
concrete*=(.94+.12*patch)*(1.-.28*max(grout.x,grout.y));
c=lerp(c,concrete,urban);
c=lerp(c,lerp(soilMix,soilMix*float3(.42,.53,.4),canopy),grass);
float2 w = metresWS.xy;
float2 waveUV = float2((w.y+.43*w.x)*4.7,(w.x-.43*w.y)*.53);
float ridge = sin(waveUV.x+soil.r*2.9+stain.g);
float3 drySand = lerp(float3(.46,.363,.246),float3(.62,.542,.39),soil.r);
float3 stone = lerp(float3(.067,.056,.049),float3(.216,.212,.202),fines.g);
float2 strataUV=float2(.11*w.x+.08*w.y,.35*metresWS.z+.016*w.y);
float4 veins=Texture2DSample(Mineral,MineralSampler,strataUV+stain.r*.06);
float layer=.41*veins.b+.48*veins.r+.11*sin(23.*strataUV.y+2.1*soil.g);
float3 cliff=lerp(float3(.048,.039,.033),float3(.296,.26,.205),saturate(layer));
c=lerp(c,drySand*(.96+.064*ridge),coast);
c=lerp(c,stone,.98*gravel);
c=lerp(c,cliff,.87*escarpment*(1.-coast));
// Signed earthwork interpolates in the same metric space for both the
// regional tile and the foot of a cut. No second ground photo layer.
float delta = GradeMask*2.-1.;
float bank = smoothstep(.069,.405,abs(delta))*smoothstep(.013,.125,steepness);
float excavation = 1.-step(0.,delta);
float3 sideN = abs(face)*rsqrt(max(1.e-16,dot(face,face)));
float2 rockBlend = pow(max(sideN.xy,.001),float2(3.,3.));
rockBlend /= max(rockBlend.x+rockBlend.y,1.e-7);
float2 bankA=float2(metresWS.y,metresWS.z)*float2(.247,.406);
float2 bankB=float2(metresWS.x,metresWS.z)*float2(.247,.406);
float3 weatherX=Texture2DSample(Mineral,MineralSampler,bankA).rgb;
float3 weatherY=Texture2DSample(Mineral,MineralSampler,bankB).rgb;
float3 weather=weatherX*rockBlend.x+weatherY*rockBlend.y;
float ledge=metresWS.z*2.4+.045*w.x+.09*w.y+weather.r*.62;
float rib = (1.-smoothstep(.014,.095,abs(frac(ledge+.5)-.5)))*(1.-smoothstep(.09,.51,fwidth(ledge)));
float runoff=smoothstep(.43,.82,weather.g+.3*soil.g-.13*stain.b);
float3 marl = lerp(float3(.058,.046,.038),float3(.255,.224,.172),saturate(.52*weather.r+.39*weather.b+.15*stain.g));
float3 sod = lerp(float3(.042,.067,.022),float3(.169,.193,.082),saturate(soil.g*.71+.29*weather.g));
float3 scree=lerp(stone,marl,.58+.31*weather.b);
float3 spoil=lerp(scree,sod,saturate(grass*.76+.34*runoff+.14)*(1.-escarpment));
float3 cutting=lerp(marl,cliff,saturate(.19+.74*escarpment))*(1.-.22*rib);
float3 bankColor=lerp(spoil,cutting,excavation)*(1.-.17*runoff);
c=lerp(c,bankColor,bank*.83*(1.-coast)*(1.-urban*.72));
c=lerp(c,float3(.68,.747,.82)*(.93+.11*soil.b+.038*fines.g),snow*.91);
c*=1.+variation*(1.+.30*grass+.63*gravel-.68*snow);
float2 ripple=float2(.055,.013)*cos(waveUV.x+stain.r)*coast;
float2 grain=(fines.r-float2(hX,hY))*(.74+gravel*.89+escarpment*.28-.39*urban);
grain+=urban*sign(frac(slab+.5)-.5)*grout*.14;
float2 bankBump=bank*(weather.rg-.5)*(.31+.35*excavation)*(1.-snow);
TerrainNormal=normalize(float3(grain+ripple+escarpment*(veins.gb-.5)*.39+bankBump,1.));
return max(.003,c);
"""


# All surface detail inputs are metric. A single linear packed mask is shared
# by all materials. Filtering each pattern at its own projected size avoids
# flashing mortar, flashing roller shutters and broken seams at racing speed.
PHASE = r"""
float family = floor(max(Data.x,0.)/256.);
float seed = Data.x-256.*family;
float3 phase = frac(float3(seed,seed+7.,seed+13.)*float3(.13183,.37395,.61523));
float2 jitter = float2(phase.y+.17,phase.x+.32);
"""
MINERAL = r"""
float2 fp = max(fwidth(p),float2(.00015,.00015));
float px = max(fp.x,fp.y);
float2 nearUV = p * .91 + jitter;
float3 grit = Texture2DSample(Mineral,MineralSampler,nearUV).rgb;
float gx = Texture2DSample(Mineral,MineralSampler,nearUV+float2(.001953125,0)).r;
float gy = Texture2DSample(Mineral,MineralSampler,nearUV+float2(0,.001953125)).r;
float3 wash = Texture2DSample(Mineral,MineralSampler,p*.064+jitter).rgb;
float3 streak = Texture2DSample(Mineral,MineralSampler,p*float2(.42,.026)+jitter.yx).rgb;
float grain = grit.r-.47;
float patina = (wash.g-.5)*.32 + (streak.b-.5)*.24;
float2 bump = grit.r - float2(gx,gy);
float closeFade = 1.-smoothstep(.028,.105,px);
"""


# Metric brick, lime render, horizontal siding, curtain-wall spandrel,
# ceramic panel and industrial metal backing. Slope is in tangent space.
CLADDING = r"""
float home = (family==1. || family==2.) ? 1. : 0.;
float brick = family==2. ? 1. : 0.;
float lap = (family==1. && phase.x>.38) ? 1. : 0.;
float factory = family==5. ? 1. : 0.;
float metal = (family==3. || family==5.) ? 1. : 0.;
float ceramic = (family==4. && phase.z>.29) ? 1. : 0.;
float panel = max(max(metal,ceramic),(family==6.||family==0.)?1.:0.);
float2 size = lerp(float2(1.51,2.86),float2(.46,.29),ceramic);
size = lerp(size,float2(.224,.077),brick);
size = lerp(size,float2(3.35,.146),lap);
size = lerp(size,float2(.208,3.46),factory);
float2 coord = p/size;
coord.x += brick * .5*fmod(abs(floor(coord.y)),2.);
float2 centre = frac(coord)-.5;
float2 edgeM = (.5-abs(centre))*size;
float2 thickness = lerp(float2(.004,.004),float2(.006,.006),brick);
float2 fine = 1.-smoothstep(thickness*.35,thickness+fp*.86,edgeM);
fine *= 1.-smoothstep(.015,.122,fp);
float seam = max(fine.x,fine.y)*max(panel,brick);
float board = lap * fine.y;
float raised = factory * (1.-smoothstep(.006,.015+fp.x,edgeM.x))*closeFade;
float salt = frac(dot(floor(coord),float2(.27847,.643))+phase.z);
float tileShift = (salt-.5)*(.27*brick+.10*ceramic+.035*lap);
float waterline = 1.-smoothstep(.025,.76+wash.g*.3,max(p.y,0.));
float plinth = 1.-smoothstep(.21,.235+fp.y,p.y);
float rain = smoothstep(.58,.97,streak.g)*(.17+.25*waterline);
float3 colour = max(.008,Tint.rgb)*(1.+tileShift+grain*(.46-.24*metal)+patina*(1.-.44*metal)-rain);
colour *= 1.-.19*waterline-.16*plinth;
colour *= 1.-.23*seam-.28*board+.093*raised;
colour = lerp(colour,float3(.33,.30,.26)*(1.+grain*.31),brick*seam*.78);
float2 bevel = sign(centre)*(1.-smoothstep(thickness,thickness*2.3+fp,edgeM))*closeFade;
float2 grad = bump*(.55-.29*metal) + .24*bevel*max(brick,panel);
grad.x -= sign(centre.x)*.38*raised;
grad.y += lap*(.062-.26*fine.y)*closeFade;
float wallRough = clamp(.806-.34*metal-.17*ceramic+.21*grain+.10*waterline,.26,.96);
float wallMetal = .34*metal*(1.-seam);
"""


# The mapped shell is also the distant LOD. Its count, front door and tint
# come from the same per-facade data as the near mesh. V advances one storey.
SHELL_LAYOUT = r"""
float2 bayUV = UV;
float2 cell = frac(bayUV);
float2 key = floor(bayUV);
float2 bayPx = max(fwidth(bayUV),float2(.0002,.0002));
float pix = max(bayPx.x,bayPx.y);
float detail = 1.-smoothstep(.096,.36,pix);
float2 p = bayUV * float2(family==5.?3.65:2.94, family==3.?3.47:3.05);
"""

SHELL_OPENINGS = r"""
float store = family==6.?1.:0.;
float streetLevel = (key.y==0. && cell.y>=0.) ? 1.:0.;
float lobby = streetLevel * max(store,family==3.?1.:0.);
float entry = streetLevel * ((Data.y>.5 && abs(key.x+1.-Data.y)<.12)?1.:0.);
float dwelling = max(home,family==0.?1.:0.);
float office = family==3.?1.:0.;
float apartment = family==4.?1.:0.;
float column = frac((key.x+1.)*.61803+phase.y);
float small = dwelling * (column<.215 ? 1.:0.) * (1.-entry);
float paired = dwelling * (phase.z>.35?1.:0.) * (1.-small);
float unitSlide = sign(frac(key.x*.5+phase.x)-.5);
float xCenter = .5 + dwelling*(1.-entry)*(.035*unitSlide+.13*small*(phase.y-.5));
float halfWidth = .315+.044*phase.z;
halfWidth = lerp(halfWidth,.239+.089*phase.x+.055*paired-.092*small,dwelling);
halfWidth = lerp(halfWidth,.442+.038*phase.x,office);
halfWidth = lerp(halfWidth,.312+.092*phase.x,apartment);
halfWidth = lerp(halfWidth,.366+.071*phase.z,factory);
halfWidth = lerp(halfWidth,.446,lobby);
halfWidth = lerp(halfWidth,.206+.092*(office+store),entry);
float bottom = .256+.105*phase.y;
float top = .779+.025*phase.z;
bottom = lerp(bottom,.237+.066*phase.y+.186*small,dwelling);
bottom = lerp(bottom,.169+.087*phase.y,office);
bottom = lerp(bottom,.126+.016*unitSlide,apartment);
bottom = lerp(bottom,.614,factory);
bottom = lerp(bottom,.109,lobby);
bottom = lerp(bottom,.012,entry);
top = lerp(top,.864,office+factory);
top = lerp(top,.886,lobby);
top = lerp(top,.70,entry*(1.-lobby));
float2 windowCentre = float2(xCenter,(bottom+top)*.5);
float2 spread = float2(halfWidth,(top-bottom)*.5);
float2 wd = abs(cell-windowCentre)-spread;
float outerDistance = max(wd.x,wd.y);
float aa = max(.001,pix*.73);
float blankBay = (dwelling>.5 && column<.063 && key.x>0. && entry==0.) ? 1.:0.;
float keep = (1.-blankBay)*(bayUV.y>=0.?1.:0.);
float opening = (1.-smoothstep(-aa,aa,outerDistance))*detail*keep;
float outerFrame = (1.-smoothstep(.017-aa,.025+aa,outerDistance))*detail*keep;
float reveal = saturate(outerFrame-opening);
float trim = reveal * (1.-smoothstep(.034,.113,pix));
float3 hardware = lerp(float3(.035,.042,.049),float3(.186,.174,.156),phase.z);
hardware = lerp(hardware,float3(.30,.31,.308),phase.x>.75?home:0.);
colour = lerp(colour,hardware,trim*.91);
float lintel = (1.-smoothstep(.011,.026+aa,abs(cell.y-top-.019))) *
               (1.-smoothstep(.008,.048+aa,wd.x))*keep;
float sill = (1.-smoothstep(.01,.018+aa,abs(cell.y-bottom+.024))) *
             (1.-smoothstep(.014,.039+aa,wd.x))*keep*(1.-entry);
float contact = smoothstep(-.017,.018,outerDistance) *
    (1.-smoothstep(.027,.093+aa,outerDistance))*keep;
float nearOpening = 1.-smoothstep(.023,.097,pix);
colour *= 1.+nearOpening*(.34*sill-.20*lintel-.21*contact);
float2 glassUV = saturate((cell-windowCentre)/max(2.*spread,.05)+.5);
float2 glassPx = bayPx/max(2.*spread,.05);
float occupancyKey = key.x*.79327+key.y*.51946+phase.x;
float3 glassTint = lerp(float3(.036,.053,.065),float3(.08,.128,.151),phase.z);
"""

WINDOW_LAYOUT = r"""
float2 glassUV = saturate(UV);
float2 glassPx = max(fwidth(UV),float2(.0002,.0002));
float occupancyKey = frac(abs(Data.y)*.63427+phase.x+seed*.02139);
float office = family==3. ? 1.:0.;
float apartment = family==4. ? 1.:0.;
float store = family==6. ? 1.:0.;
float factory = family==5. ? 1.:0.;
float dwelling = family<=2.?1.:0.;
float paired = phase.z>.42?dwelling:0.;
float entry = 0.;
float lobby = store;
float3 glassTint = clamp(Tint.rgb,.014,.29);
"""

# Box-projected room, computed in the actual tangent frame. No room meshes,
# ray-tracing requirement, texture capture or per-window light component.
ROOM = r"""
float3 unit = frac(float3(.391,.793,.217)+occupancyKey*float3(.7193,1.3147,2.7339)+phase.yzx);
float occ = frac(dot(unit,unit.yzx+2.13)*13.713);
float lamp = frac(dot(unit.zxy,unit+.60)*9.673);
float distant = max(glassPx.x,glassPx.y);
float closeRoom = 1.-smoothstep(.036,.21,distant);
float angleDot = saturate(abs(dot(Eye.xyz,Parameters.TangentToWorld[2].xyz)));
float2 lateral = float2(dot(Eye.xyz,Parameters.TangentToWorld[0].xyz),Eye.z);
float fresnel = pow(1.-angleDot,4.);
float2 roomUV = glassUV*float2(.82,.733)+float2(.09,.121);
float3 start = float3(roomUV,.0001);
float3 travel = float3(-lateral*float2(.814,1.04)*(.74+.52*unit.y),max(.042,angleDot));
float3 mask = step(0.,travel);
float3 delta = abs(mask-start)/max(abs(travel),.0001);
float reach = min(min(delta.x,delta.y),delta.z);
float3 room = saturate(start+travel*reach);
float sideWall = (delta.x<min(delta.y,delta.z)) ? 1.:0.;
float horizontalPlane = (delta.y<min(delta.x,delta.z)) ? 1.:0.;
float ceiling = horizontalPlane*step(.5,room.y);
float floorPlane = horizontalPlane-ceiling;
float rearWall = 1.-max(sideWall,horizontalPlane);
float rearLit = .56+.44*room.y;
float cornice = smoothstep(.02,.184,min(room.y,1.-room.y));
float3 wall = lerp(float3(.155,.137,.121),float3(.255,.25,.217),lamp);
float3 lining = wall*(.76+.24*cornice)*(.69+.31*room.z)*rearLit;
lining *= 1.-sideWall*.31-.52*floorPlane+.27*ceiling;
float aaRoom = max(.003,min(.126,distant));
float2 painting = abs(room.xy-float2(.36+.26*unit.y,.63))-float2(.204,.135);
float art = (1.-smoothstep(-aaRoom,aaRoom,max(painting.x,painting.y)))*rearWall;
float shelf = rearWall*(1.-smoothstep(.31,.34+aaRoom,room.y));
float stack = (1.-smoothstep(.025,.06+aaRoom,abs(frac(room.x*6.)-.5)))*shelf;
lining *= 1.-.57*art-.44*shelf+.08*stack;
float2 louvreUV = glassUV-lateral*.021/max(.22,angleDot);
float exposure = smoothstep(.22,.36,occ);
float clothWidth = .026+.22*unit.z+.222*(1.-exposure);
float curtain = (1.-smoothstep(clothWidth-aaRoom,clothWidth+aaRoom,min(louvreUV.x,1.-louvreUV.x)));
curtain *= (1.-max(office,max(factory,store)))*(1.-entry);
float fold = sin(louvreUV.x*112.+phase.y*11.)*.126*(1.-smoothstep(.017,.054,glassPx.x));
float3 cloth = lerp(float3(.094,.128,.118),float3(.322,.257,.206),unit.x)*(.83+fold);
lining = lerp(lining,cloth,curtain);
float shadeDepth = .071 + .72*unit.z*unit.z;
float blind = smoothstep(1.-shadeDepth-aaRoom,1.-shadeDepth+aaRoom,louvreUV.y);
blind *= max(office,unit.y>.61?1.-lobby:0.)*(1.-entry);
float slat = sin(louvreUV.y*169.64)*.084*(1.-smoothstep(.011,.042,glassPx.y));
lining = lerp(lining,float3(.24,.234,.211)*(.74+slat),blind*.81);
float2 sideSpace = min(glassUV,1.-glassUV);
float shadowLip = min(sideSpace.x,sideSpace.y);
float shade = .47+.53*smoothstep(.002,.093+aaRoom,shadowLip);
float daylight = smoothstep(-.43,.58,-Eye.z+glassUV.y*.33-.14);
float3 sky = lerp(float3(.032,.037,.039),float3(.193,.273,.34),daylight);
float3 reflection = lerp(glassTint,sky,.16+.51*fresnel);
float3 windowColour = reflection*(.68+.29*unit.z)+lining*(.26+.12*unit.y)*closeRoom;
windowColour = lerp(windowColour,windowColour*shade,closeRoom);
float stile = (1.-smoothstep(.009,.022+aaRoom,abs(glassUV.x-.5))) *
              max(office,max(paired,max(factory,apartment*(unit.z>.26?1.:0.))));
float transom = (1.-smoothstep(.009,.018+aaRoom,abs(glassUV.y-.774))) *
                max(lobby,max(factory,entry));
float glazingBar = max(stile,transom)*closeRoom;
windowColour = lerp(windowColour,float3(.046,.052,.058),glazingBar);
float onProbability = .45+.075*apartment-.172*office-.21*factory+.31*lobby;
float insideOn = saturate((onProbability-occ)*43.+.5);
float3 amber = lerp(float3(1.,.49,.188),float3(1.,.815,.598),lamp);
float3 cool = lerp(float3(.64,.826,1.),float3(.944,1.,.91),lamp);
float3 lamplight = lerp(amber,cool,max(office,max(factory,.25*lobby)));
float2 ceilingSpot = abs(room.xz-float2(.465,.48))-float2(.246,.125);
float fixture = (1.-smoothstep(.008,.041+aaRoom,max(ceilingSpot.x,ceilingSpot.y)))*ceiling;
float3 unitLighting = lerp(float3(.213,.193,.172),lining,closeRoom) *
                      (1.-.58*blind-.28*curtain)+fixture*closeRoom*.96;
float3 radiance = lamplight*unitLighting*NRNight*(.81+unit.y*.51)*(1.+lobby*.81)
                  *insideOn*(1.-glazingBar)*shade*(1.-.74*fresnel);
float glazeRough = clamp(.038+.048*unit.x+.12*(1.-shade)+factory*.11,.035,.32);
"""

FACADE = PHASE + SHELL_LAYOUT + MINERAL + CLADDING + SHELL_OPENINGS + ROOM + r"""
float3 albedo = lerp(colour,windowColour,opening);
Rough = lerp(lerp(wallRough,.439,trim),glazeRough,opening);
Metal = lerp(lerp(wallMetal,.32,trim),.02,opening);
Relief = normalize(float3(grad*(1.-opening),1.));
Glow = radiance*opening;
return clamp(albedo,.004,.79);
"""

WALL = PHASE + "\nfloat2 p = UV;\n" + MINERAL + CLADDING + r"""
Relief = normalize(float3(grad,1.));
Rough = wallRough;
Metal = wallMetal;
return clamp(colour,.004,.79);
"""

WINDOW = PHASE + WINDOW_LAYOUT + ROOM + r"""
Rough = glazeRough;
Metal = .018;
Relief = float3(0,0,1);
Glow = radiance;
return clamp(windowColour,.003,.51);
"""


ROOF = PHASE + "\nfloat2 p = UV;\n" + MINERAL + r"""
float pan = family==1. ? 1.:0.;
float zinc = family==2. ? 1.:0.;
float bitumen = family==3. ? 1.:0.;
float slate = 1.-pan-zinc-bitumen;
float2 scaleM = float2(.32,.218);
scaleM = lerp(scaleM,float2(.271,.287),pan);
scaleM = lerp(scaleM,float2(.443,3.8),zinc);
scaleM = lerp(scaleM,float2(1.24,3.),bitumen);
float2 dst = p/scaleM;
dst.x += .5*fmod(abs(floor(dst.y)),2.)*(slate+bitumen);
float2 centre = frac(dst)-.5;
float2 edge = (.5-abs(centre))*scaleM;
float2 joint = (1.-smoothstep(.002,.009+fp,edge))*(1.-smoothstep(.018,.086,fp));
float roll = pan*(.5+.5*cos(centre.x*6.283185));
float reliefX = pan*sin(centre.x*6.283185)*.49*closeFade;
float cap = zinc*(1.-smoothstep(.008,.021+fp.x,edge.x))*(1.-smoothstep(.03,.122,px));
float unit = frac(dot(floor(dst),float2(.39171,.67323))+phase.x);
float shade = 1.+(unit-.5)*(.148-.097*zinc)+grain*(.35-.22*zinc)+patina;
shade *= 1.-joint.y*(.26-.19*zinc)-joint.x*(.23-.19*zinc)+cap*.31;
shade *= 1.+.186*roll-.113*pan+.068*(1.-frac(dst.y))*(pan+slate);
float moss = smoothstep(.619,.91,wash.g)*smoothstep(.33,.82,streak.b)*(1.-zinc);
float3 colour = max(Tint.rgb,.012)*shade;
colour = lerp(colour,float3(.074,.087,.049),.27*moss);
float2 grad = bump*(.61-.46*zinc);
grad.x += reliefX + sign(centre.x)*(.21*joint.x-.73*cap);
grad.y += .27*joint.y*sign(centre.y)+.075*(pan+slate)*closeFade;
Relief = normalize(float3(grad,1.));
Rough = clamp(.708+.17*grain+bitumen*.15-.321*zinc-.128*pan+patina*.18,.24,.946);
Metal = .57*zinc*(1.-moss);
return clamp(colour,.005,.75);
"""

# This is a separate masked section so the opaque pavements retain early Z.
FENCE = r"""
float2 pitch=float2(.082,.115);
float2 m=UV/pitch;
float2 net=float2(m.x+m.y,m.x-m.y);
float2 dd=max(float2(.0005,.0005),fwidth(net));
float2 wires=abs(frac(net+.5)-.5);
float2 threads=1.-smoothstep(.031,.046+min(.12,.62*dd),wires);
float visible=1.-smoothstep(.41,1.27,max(dd.x,dd.y));
float strand=min(wires.x,wires.y);
float twist=clamp((wires.x-wires.y)*6.,-.8,.8);
float raised=.5+.5*sin((net.x+net.y)*3.141593);
FenceMask=visible*max(threads.x,threads.y);
Rough=.39+.16*raised;
Metal=.69;
Relief=normalize(float3(.25*twist,.13*raised,1.));
return max(.015,Tint.rgb)*(.63+.29*raised+.18*(1.-smoothstep(.0,.04,strand)));
"""

STREET = r"""
float2 jitter = float2(.1,.39);
float2 p = UV;
""" + MINERAL + r"""
float materialId = floor(saturate(Kind)*5.+.5);
float plaster = materialId>=5. ? 1.:0.;
float zinc = materialId==4. ? 1.:0.;
float paver = materialId==3. ? 1.:0.;
float leaf = materialId==2. ? 1.:0.;
float bark = 1.-plaster-zinc-paver-leaf;
// Street UVs are metres along and across the walk. .65 reserves a
// guidance course, .55 suppresses it for narrow or already mapped strips.
float promenade = paver*step(.60,Kind);
float nrWarning=paver*(1.-step(.0075,abs(Kind-.684)));
float guided = paver*step(.627,Kind)*(1.-nrWarning);
// Dressed entry granite uses metre-stable UVs in the store's local axes.
// Do not reinterpret the existing tactile, kerb or aggregate channels.
float doorway = paver*(1.-step(.0085,abs(Kind-.58)));
float edging = paver*(1.-step(.0085,abs(Kind-.516)));
float shingle = paver*(1.-step(.0085,abs(Kind-.537)));
float inlay = max(doorway,edging);
float brickFace = plaster*(1.-step(.0085,abs(Kind-.930)));
float stoneFace = plaster*(1.-step(.0085,abs(Kind-.951)));
float blockFace = plaster*(1.-step(.0085,abs(Kind-.973)));
float courses = brickFace+stoneFace+blockFace;
float2 size = lerp(float2(2.42,1.22),float2(.302,.151),paver);
size=lerp(size,float2(.40,.40),promenade);
size=lerp(size,float2(.598,.399),doorway);
size=lerp(size,float2(.874,.24),edging);
size=lerp(size,float2(.209,.071),brickFace);
size=lerp(size,float2(.428,.235),stoneFace);
size=lerp(size,float2(.400,.198),blockFace);
float2 uv = p/size;
uv.x += .5*fmod(abs(floor(uv.y)),2.)*(paver*(1.-inlay-promenade)+brickFace+stoneFace);
float rowShift=frac(13.41*frac(.3727*floor(uv.y)));
uv.x+=stoneFace*(rowShift-.5)*.41;
uv+=stoneFace*(wash.rg-.5)*.091;
float2 cell = frac(uv)-.5;
float2 dist = (.5-abs(cell))*size;
float2 joint = (1.-smoothstep(.0018,.006+fp,dist))*(1.-smoothstep(.014,.095,fp));
float gap = max(joint.x,joint.y)*(plaster+paver);
float variation = (frac(dot(floor(uv),float2(.42937,.76827)))-.5)*(.138*paver+.047*plaster);
float2 ties = frac(p/float2(.806667,.61))-.5;
float2 nrCell=floor(uv);
float nrSalt=frac(52.982*frac(dot(nrCell,float2(.06711056,.00583715))));
float nrBand=smoothstep(.442,.456,abs(p.y));
// Four chamfered bars per 300 mm yellow guidance block, with rounded
// ends, recessed perimeter joints and a filtered long-distance footprint.
float nrLine=1.-smoothstep(.148-min(.024,fp.y),.152+min(.024,fp.y),abs(p.y));
float2 nrBar=(frac(float2(p.x/.30,(p.y+.15)/.075))-.5)*float2(.30,.075);
float2 nrOffset=abs(nrBar)-float2(.118,.008);
float nrShape=length(max(nrOffset,0.))+min(0.,max(nrOffset.x,nrOffset.y))-.007;
float nrRib=1.-smoothstep(-.003,.003+min(.018,px),nrShape);
float nrTile=smoothstep(.0015,.005+min(.012,fp.x),.15-abs(nrBar.x));
float nrClose=1.-smoothstep(.006,.032,max(fp.x,fp.y));
float nrPaint=guided*nrLine;
float tie = (1.-smoothstep(.009,.015+px,length(ties*float2(.8067,.61))))*closeFade*plaster*(1.-courses);
float sand = (grit.b-.5)*.203+grain*.393;
float3 colour = max(.004,Tint.rgb)*(1.+variation+sand*(1.-.66*zinc)+patina);
float3 nrPaving=lerp(float3(.207,.208,.20),float3(.267,.165,.125),nrBand);
nrPaving=lerp(nrPaving,float3(.26,.246,.222),.32*step(.75,nrSalt));
float nrStoneSpot=smoothstep(.69,.92,grit.r)*nrClose;
float3 nrStoneTint=max(.01,Tint.rgb)*(1.+.18*(nrSalt-.5)+.093*nrStoneSpot)
                + float3(.093,.083,.074)*nrClose*(wash.b-.5);
nrPaving=lerp(nrPaving,nrStoneTint,inlay);
float3 nrGranite=Tint.rgb*(1.+.075*nrStoneSpot+.09*(grit.g-.5)*nrClose);
nrPaving=lerp(nrPaving,nrGranite,promenade);
nrPaving*=1.+.17*(nrSalt-.5)+sand+patina;
colour=lerp(colour,nrPaving,paver);
gap*=1.-shingle;
float pebble=smoothstep(.19,.75,grit.b)*.38+smoothstep(.34,.63,wash.b)*.14;
colour=lerp(colour,max(.01,Tint.rgb)*(.73+pebble+grain*.76+patina),shingle);
colour *= 1.-gap*.54-.22*tie;
float3 aggregateBase=colour*(1.+(.30*stoneFace+.21*brickFace+.11*blockFace)*(nrSalt-.5));
aggregateBase*=1.+.22*stoneFace*(grit.b-.4)+.1*(wash.g-.51);
float damp=1.-smoothstep(.0,.23+.11*wash.g,p.y);
aggregateBase*=1.-damp*.25;
float3 mortarColour=lerp(float3(.158,.156,.141),float3(.247,.211,.178),brickFace);
colour=lerp(colour,lerp(aggregateBase,mortarColour*(.81+grain),gap*.77),courses);
float nrShade=smoothstep(.129,.15,abs(p.y))*.32;
float3 nrTactile=float3(.756,.455,.072)*(1.+sand+.168*nrClose*nrRib)
    *lerp(1.,lerp(.51,1.,nrTile)*(1.-nrShade),nrClose);
nrTactile*=1.-.14*nrClose*(1.-smoothstep(.001,.005,abs(nrShape-.002)));
colour=lerp(colour,nrTactile,nrPaint);
// 300 mm warning tiles at a crossing. Dot centres stay fixed in the
// pavement frame, independent of distance or section length.
float2 nrDimple=(frac(p/.060)-.5)*.060;
float nrDist=length(nrDimple);
float nrDot=1.-smoothstep(.009,.014+min(.011,px),nrDist);
float2 nrBorder=abs(frac(p/.30)-.5)*.30;
float nrEdge=1.-smoothstep(.144,.149+min(.005,px),max(nrBorder.x,nrBorder.y));
float3 nrPad=float3(.756,.455,.072)*(1.+sand+.21*nrClose*nrDot)
             *lerp(1.,.62+.38*nrEdge,nrClose);
colour=lerp(colour,nrPad,nrWarning);
float2 bevel = sign(cell)*joint*(plaster+paver-shingle);
float fibres = sin((p.x+streak.b*.021)*160.)*(1.-smoothstep(.006,.024,fp.x));
colour *= 1.+(.103*fibres+streak.b*.179-.114)*bark;
colour *= 1.+(.24*(wash.b-.5)+.34*grain+.06)*leaf;
colour = lerp(colour,colour*float3(.897,.916,.934)+float3(.026,.034,.039),zinc);
float2 grad = bump*(.62+.34*bark-.36*zinc)+.29*bevel;
grad.x += .235*fibres*bark;
grad=lerp(grad,.45*bump+.51*nrClose*sign(nrBar)*saturate((nrOffset+.002)*145.)*4.*nrRib*(1.-nrRib),nrPaint);
grad=lerp(grad,.34*bump+1.95*nrClose*nrDimple/max(nrDist,.001)*nrDot*(1.-nrDot),nrWarning);
grad+=(.062*paver+.48*shingle)*(grit.rg-.5)*nrClose;
grad+=courses*(.24*bevel+(stoneFace*.36+.085)*(grit.rg-.5)*closeFade);
Relief = normalize(float3(grad,1.));
Rough = clamp(.814+.184*grain+.255*patina-.42*zinc-.143*leaf+.073*gap-.168*doorway,.22,.951);
Metal = .723*zinc;
return clamp(colour,.004,.71);
"""

SIGN = PHASE + r"""
float vertical = (family==1. || family==4.)?1.:0.;
float bulb = family==2.?1.:0.;
float roman = family>2.5?1.:0.;
float2 strip = lerp(float2(UV.x,1.-UV.y),float2(1.-UV.y,UV.x),vertical);
float2 pos = (strip-float2(.064,.076))/float2(.872,.848);
float label = min(15.,floor(frac(seed*.618034+Data.y*.27916)*16.));
float2 code = float2(4.*fmod(label,2.)+min(3.,floor(saturate(pos.x)*4.)),floor(label*.5));
float2 q = lerp(float2(frac(pos.x*4.),saturate(pos.y)),float2(saturate(pos.y),frac(pos.x*4.)),vertical);
float2 uvAtlas = (code+clamp(q,.016,.984))*.125;
float2 field = lerp(float2(pos.x*4.,pos.y),float2(pos.y,pos.x*4.),vertical);
float2 mask = Texture2DSampleGrad(Letters,LettersSampler,uvAtlas,ddx(field)*.125,ddy(field)*.125).rg;
float2 padding = min(pos,1.-pos);
float ink = lerp(mask.x,mask.y,roman)*saturate(96.*min(padding.x,padding.y));
float2 frame = min(strip,1.-strip);
float inset = min(frame.x*4.,frame.y);
float aa = min(.25,max(.003,fwidth(inset)));
float rim = 1.-smoothstep(.021,.039+aa,inset);
float accent = 1.-smoothstep(.008,.018+aa,abs(inset-.063));
float face = 1.-rim;
float powered = .047+NRNight*2.31;
float3 dye = clamp(Tint.rgb,.014,1.);
float3 warm = float3(1.,.859,.632);
float3 cold = float3(.827,.934,1.);
float3 paper = lerp(warm,cold,phase.y);
float inverse = ((phase.x>.576 || dot(dye,float3(.23,.67,.1))>.56) ? 1.:0.);
float3 lettering = lerp(paper,.33*dye,inverse);
float3 background = lerp(.68*dye,paper,inverse);
float3 graphic = lerp(background,lettering,max(ink,accent*.53));
float lightBox = .76+.24*smoothstep(.032,.28,inset);
float3 housing = float3(.072,.076,.084);
float3 panel = lerp(housing,graphic,face);
float3 lit = graphic*(.72+.42*ink)*powered*lightBox*face;
Glow = lerp(lit,dye*(.038+NRNight*3.25),bulb);
Metal = rim*.58*(1.-bulb);
Relief = float3(0.,0.,1.);
Rough = .279+.19*rim;
return lerp(panel,dye,bulb);
"""


def packed_texture(ue, image):
    image.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_MASKS)
    image.set_editor_property('srgb',False)
    if not ue.EditorAssetLibrary.save_loaded_asset(image,False):
        raise RuntimeError('Could not save generated texture masks')
    return image


def mapping(ue, m, x, y, image):
    obj = ue.MaterialEditingLibrary.create_material_expression(m,ue.MaterialExpressionTextureObject,x,y)
    obj.set_editor_property('texture',image)
    obj.set_editor_property('sampler_type',ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    return obj


def expression(ue, m, name, code, inputs, outputs, wire, error, x=-320, y=-330):
    lib = ue.MaterialEditingLibrary
    shader = lib.create_material_expression(m,ue.MaterialExpressionCustom,x,y)
    shader.set_editor_property('description',name)
    shader.set_editor_property('code',code)
    shader.set_editor_property('output_type',ue.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = []
    for label,node,socket in inputs:
        arg = ue.CustomInput()
        arg.set_editor_property('input_name',label)
        pins.append(arg)
    shader.set_editor_property('inputs',pins)
    extra = []
    for label,kind,prop in outputs:
        output = ue.CustomOutput()
        output.set_editor_property('output_name',label)
        output.set_editor_property('output_type',kind)
        extra.append(output)
    shader.set_editor_property('additional_outputs',extra)
    for index,(label,node,socket) in enumerate(inputs):
        wire(lib,node,shader,label,index,len(inputs),socket)
    for label,kind,prop in outputs:
        if not lib.connect_material_property(shader,label,prop):
            error(name+' output wiring failed: '+label)
    return shader


def terrain_expression(ue, m, tint, base, mineral, wire, error, default_texture):
    """Keep NRGround disabled by default on every shared surface."""
    make = ue.MaterialEditingLibrary.create_material_expression
    uv = make(m,ue.MaterialExpressionTextureCoordinate,-170,-156)
    scale = make(m,ue.MaterialExpressionScalarParameter,-170,-337)
    scale.set_editor_property('parameter_name','NRGround')
    scale.set_editor_property('default_value',0.)
    mask = make(m,ue.MaterialExpressionTextureSampleParameter2D,-430,-803)
    mask.set_editor_property('parameter_name','NRLandMask')
    mask.set_editor_property('texture',default_texture)
    switch = make(m,ue.MaterialExpressionScalarParameter,-420,-957)
    switch.set_editor_property('parameter_name','NRLandCover')
    switch.set_editor_property('default_value',0.)
    line = make(m,ue.MaterialExpressionScalarParameter,-420,-1100)
    line.set_editor_property('parameter_name','NRSnowDatum')
    line.set_editor_property('default_value',100000.)
    position = make(m,ue.MaterialExpressionWorldPosition,-440,-1250)
    inputs = [('UV',uv,''), ('TileWidth',scale,''), ('Original',base,''), ('Tint',tint,''), ('GradeMask',tint,'A'),
              ('CoverRGB',mask,''), ('RockWeight',mask,'A'), ('Presence',switch,''), ('Datum',line,''), ('World',position,''),
              ('Mineral',mapping(ue,m,-170,-525,mineral),'')]
    outputs = [('TerrainNormal',ue.CustomMaterialOutputType.CMOT_FLOAT3,ue.MaterialProperty.MP_NORMAL)]
    return expression(ue,m,'Regional terrain',GROUND,inputs,outputs,wire,error,82,-220)


def create_materials(ue, root, texture, mineral, wire, error, defer):
    import surface_water
    letters = packed_texture(ue,texture('T_NRSignAtlas',sign_field(),512))
    lib = ue.MaterialEditingLibrary
    make = lib.create_material_expression
    prop = ue.MaterialProperty
    out = ue.CustomMaterialOutputType
    for name,code,has_room,night_lights in (
            ('M_NRMappedFacade',FACADE,True,True),
            ('M_NRCladding',WALL,False,False),
            ('M_NRGlazing',WINDOW,True,True),
            ('M_NRRoof',ROOF,False,False),
            ('M_NRSign',SIGN,False,True),
            ('M_NRStreetKit',STREET,False,False),
            ('M_NRMeshFence',FENCE,False,False),
            ('M_NRUnderstory',UNDERSTORY,False,False)):
        m = ue.AssetToolsHelpers.get_asset_tools().create_asset(name,root,ue.Material,ue.MaterialFactoryNew())
        if not m:
            raise RuntimeError('Material creation failed: '+name)
        m.set_editor_property('blend_mode',ue.BlendMode.BLEND_OPAQUE)
        tint = make(m,ue.MaterialExpressionVertexColor,-844,-310)
        uv = make(m,ue.MaterialExpressionTextureCoordinate,-844,-487)
        inputs = [('UV',uv,''),('Tint',tint,'')]
        if name=='M_NRStreetKit':
            m.set_editor_property('two_sided',True)
        if name=='M_NRMeshFence':
            m.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
            m.set_editor_property('two_sided',True)
            m.set_editor_property('opacity_mask_clip_value',.48)
        elif name=='M_NRUnderstory':
            m.set_editor_property('two_sided',True)
            m.set_editor_property('used_with_instanced_static_meshes',True)
            clock = make(m,ue.MaterialExpressionTime,-844,-610)
            inputs.extend([('Clock',clock,''),('Kind',tint,'A')])
            wind = expression(ue,m,'Stem displacement',WIND,
                [('UV',uv,''),('Kind',tint,'A'),('Clock',clock,''),
                 ('Origin',make(m,ue.MaterialExpressionWorldPosition,-1190,-1040),'')],[],wire,error,-450,-1020)
            if not lib.connect_material_property(wind,'',prop.MP_WORLD_POSITION_OFFSET):
                error('Cannot wire stem displacement')
        elif name=='M_NRStreetKit':
            inputs.append(('Kind',tint,'A'))
        else:
            attrs = make(m,ue.MaterialExpressionTextureCoordinate,-844,-135)
            attrs.set_editor_property('coordinate_index',1)
            inputs.append(('Data',attrs,''))
        outputs = [('Rough',out.CMOT_FLOAT1,prop.MP_ROUGHNESS),
                   ('Metal',out.CMOT_FLOAT1,prop.MP_METALLIC),
                   ('Relief',out.CMOT_FLOAT3,prop.MP_NORMAL)]
        if name=='M_NRMeshFence':
            outputs.append(('FenceMask',out.CMOT_FLOAT1,prop.MP_OPACITY_MASK))
        elif name=='M_NRSign':
            inputs.append(('Letters',mapping(ue,m,-844,45,letters),''))
        elif name!='M_NRGlazing':
            inputs.append(('Mineral',mapping(ue,m,-844,45,mineral),''))
        if has_room:
            eye = make(m,ue.MaterialExpressionCameraVectorWS,-844,265)
            inputs.append(('Eye',eye,''))
        if night_lights:
            night = make(m,ue.MaterialExpressionScalarParameter,-844,451)
            night.set_editor_property('parameter_name','NRNight')
            night.set_editor_property('default_value',0.)
            inputs.append(('NRNight',night,''))
            outputs.append(('Glow',out.CMOT_FLOAT3,prop.MP_EMISSIVE_COLOR))
        shader = expression(ue,m,name,code,inputs,outputs,wire,error)
        if not lib.connect_material_property(shader,'',prop.MP_BASE_COLOR):
            error(name+' output wiring failed: Base Color')
        surface_water.coat(m,name,(shader,''),(shader,'Rough'),(shader,'Relief'),expression,wire,error)
        if not defer:
            lib.recompile_material(m)
        if not ue.EditorAssetLibrary.save_loaded_asset(m,False):
            raise RuntimeError('Save failed: '+name)


# Kind is constant on each primitive, independent of the vertex pigment.
# Stem UV.y is a root-to-tip weight. Rock UVs are in metres and curtain
# UVs track the individual water ribbons in the direction of travel.
WIND = r"""
float3 p = Origin.xyz * .01;
float phase = .64*p.x+.73*p.y+Clock*1.59;
float breeze = .48*sin(phase) + .27*sin(phase*.38+Clock*2.02)+.25*sin(p.x*2.2+Clock*3.1);
float stem = (Kind<.18 ? (Kind<.11 ? 1.:.48) :0.) * saturate(UV.y)*saturate(UV.y);
float drift = (Kind>.62 ? 1.:0.)*sin(Clock*4.8+p.z*.46+p.y);
return float3(3.1,2.,-.28)*breeze*stem+float3(.84,1.41,1.24)*drift;
"""
UNDERSTORY = r"""
float2 uv = UV;
float3 dye = Tint.rgb;
Rough=.83;
Metal=0.;
Relief=float3(0.,0.,1.);
[branch] if (Kind>.18 && Kind<.29) {
    float3 bark=Texture2DSample(Mineral,MineralSampler,uv*float2(2.3,1.1)).rgb;
    float furrow=sin(uv.x*31.+4.*bark.b+uv.y*.6);
    Relief=normalize(float3(.17*furrow,.45*(bark.g-.5),1.));
    return dye*(.71+.48*bark.r+.099*furrow);
}
[branch] if (Kind>.11 && Kind<=.18) {
    float3 leaf=Texture2DSample(Mineral,MineralSampler,uv*1.5).rgb;
    Rough=.57+.2*leaf.g;
    Relief=normalize(float3(.36*(leaf.gb-.5),1.));
    return dye*(.72+.39*leaf.g+.19*saturate(uv.y));
}
[branch] if (Kind<=.11) {
    float vein=1.-smoothstep(.026,.103,abs(uv.x-.5));
    float edge=smoothstep(.23,.49,abs(uv.x-.5));
    Rough=.65+.21*(1.-uv.y);
    Relief=normalize(float3((frac(uv.x)-.5)*.56,.104*uv.y,1.));
    return dye*(.82+.18*uv.y+.17*vein-.065*edge);
}
[branch] if (Kind<.62) {
    float4 fine=Texture2DSample(Mineral,MineralSampler,uv*.98);
    float4 stain=Texture2DSample(Mineral,MineralSampler,uv*.15);
    float layer=sin(11.8*uv.y+stain.g*2.1+sin(uv.x*.74));
    Relief=normalize(float3((fine.gb-.5)*.68+float2(0.,.085*layer),1.));
    Rough=.61+.28*stain.r;
    return dye*(.74+.27*fine.r+.24*stain.b+.095*layer);
}
float foam=step(.85,Kind);
float2 wash=lerp(float2(uv.x*2.2,uv.y*.155-Clock*1.16),uv*1.83+float2(Clock*.27,Clock*.13),foam);
float4 streak=Texture2DSample(Mineral,MineralSampler,wash);
float4 breakup=Texture2DSample(Mineral,MineralSampler,uv*.41-float2(0.,Clock*.79));
Relief=normalize(float3((streak.rg-.5)*.68,1.));
Rough=.19+.26*foam;
float white=smoothstep(.18,.91,streak.b*.67+breakup.r*.56+.11*foam);
return lerp(dye,float3(.83,.925,.98),white*.92);
"""
