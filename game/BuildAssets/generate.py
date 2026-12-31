# Executed by Unreal Editor in an isolated content-only project before Cook.
# Only generated procedural textures, no third-party art or runtime Python.
import os, random, struct, zlib, tempfile, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import architectural_materials as architecture
import surface_water as rain_layer
import unreal
ROOT = '/Game/NightRelayGenerated'
DEFER_COMPILE = os.environ.get('NIGHTRELAY_DEFER_MATERIAL_COMPILE') == '1'

def png(path, w, h, pixel):
    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t+b)&0xffffffff)
    data = b''.join(b'\0'+b''.join(bytes(pixel(x,y)) for x in range(w)) for y in range(h))
    with open(path,'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(data))+chunk(b'IEND',b''))

def asphalt(x,y):
    # Deterministic tileable aggregate, not a real-world surface measurement.
    c=((x*73856093)^(y*19349663)) & 0xffffffff
    c=((c^(c>>15))*2654435761) & 0xffffffff
    grain=(c>>23)%18-9
    patch=2*(((x//4*13+y//4*23)^(x//4*y//4))%5-2)
    v=59+grain+patch
    return (v,v+1,v+3)


def aggregate_field():
    """Periodic, linear data: irregular stone relief, mottling, fracture potential."""
    rng=random.Random(87193)
    # Tiles wrap on the lattice, not by blending their edges after generation.
    stones=[(rng.random(),rng.random(),rng.uniform(.23,.75)) for _ in range(128*128)]
    octaves=[(n,[rng.uniform(-1,1) for _ in range(n*n)]) for n in (4,8,16,32,64,128)]
    def noise(x,y,n,data):
        x*=n; y*=n
        ix=int(x); iy=int(y)
        dx=x-ix; dy=y-iy
        fx=dx*dx*(3-2*dx); fy=dy*dy*(3-2*dy)
        a=(iy%n)*n; b=((iy+1)%n)*n
        i=ix%n; j=(ix+1)%n
        return ((1-fx)*data[a+i]+fx*data[a+j])*(1-fy)+((1-fx)*data[b+i]+fx*data[b+j])*fy
    def encode(t):
        return int(max(0,min(255,255*t+.5)))
    def pixel(x,y):
        x=(x%512)/512; y=(y%512)/512
        sx=x*128; sy=y*128
        near=second=9.0
        for j in range(int(sy)-1,int(sy)+2):
            for i in range(int(sx)-1,int(sx)+2):
                dx,dy,tone=stones[(j%128)*128+(i%128)]
                d=(i+dx-sx)**2+(j+dy-sy)**2
                if d<near:
                    second,near,stone=near,d,tone
                elif d<second:
                    second=d
        # Small dark binder gaps between angular chips. Coordinates supply
        # independent fine grit so generation is independent of scan order.
        salt=((int(sx*4)*73856093)^(int(sy*4)*19349663)) & 0xffffffff
        grit=(((salt^(salt>>15))*2654435761)&0xffffffff)/4294967296-.5
        relief=stone+.19*grit-.22*max(0,1-8*(second-near))
        a,b,c,d,e,f=(noise(x,y,n,data) for n,data in octaves)
        stain=.5+.34*a+.21*b+.14*c+.08*d+.06*e+.04*f
        fault=.5+.33*c+.19*d+.12*e+.07*f+.02*grit
        return (encode(relief),encode(stain),encode(fault))
    return pixel


# The road mesh supplies (station metres, signed lateral metres) and the
# un-gamma-corrected B channel stores total width / 32. Cosmetic wear follows
# the curve. UV1 reserves an offset of eight for (left,right) verge widths.
ASPHALT_SHADER = """
float2 p = RoadMeters.xy;
float widthM = max(1.0, 32.0 * RoadData.b);
float2 grainUV = p * 0.83;
float3 bed = Texture2DSample(StoneMap, StoneMapSampler, grainUV).rgb;
float dx = Texture2DSample(StoneMap, StoneMapSampler, grainUV + float2(1.0/512.0,0)).r;
float dy = Texture2DSample(StoneMap, StoneMapSampler, grainUV + float2(0,1.0/512.0)).r;
float2 diagonal = float2(0.8*p.x+0.6*p.y, 0.8*p.y-0.6*p.x);
float3 chips = Texture2DSample(StoneMap, StoneMapSampler, diagonal * 0.407).rgb;
float3 patina = Texture2DSample(StoneMap, StoneMapSampler, p * float2(.0187,.106)).rgb;
float3 weather = Texture2DSample(StoneMap, StoneMapSampler, diagonal * .0413).rgb;
float3 fissure = Texture2DSample(StoneMap, StoneMapSampler, p * .186 + (weather.gb-.5)*.042).rgb;
float2 measured = EdgeMeters.xy - 8.;
float typical = clamp(.49 + (widthM-4.6)*.083, .39, 1.16);
float2 verges = all(measured>=-.005)&&all(measured<=5.005)?max(0.,measured):float2(typical,typical);
float useVerge = saturate(RoadData.r);
float driveWidth = max(1.,widthM-(verges.x+verges.y)*useVerge);
float laneCount = max(1.0, floor(driveWidth / 3.19 + .5));
float laneWidth = driveWidth / laneCount;
float lateral = p.y + (verges.y-verges.x)*(.5*useVerge) + .175*(patina.g-.5) + .23*(weather.g-.5);
float offsetM = abs(frac(lateral / laneWidth + .5 * laneCount) - .5) * laneWidth;
float tire = 1.0-smoothstep(.09,.46,abs(offsetM-min(.79,.26*laneWidth)));
float verge = 1.0-smoothstep(.05,.62,.5*widthM-abs(p.y)+.23*(patina.b-.5));
float polish = tire * (.42+.58*patina.g) * (1.0-verge);
float grain = .86*(bed.r-.475)+.52*(chips.r-.475);
// Mute the low-frequency blotches under grazing sun. Warm aggregate and
// neutral resurfaced strips have different specular lobes.
float aged = .33*(weather.g-.5)+.20*(patina.g-.5)+.12*(chips.g-.5);
float crack = (1.0-smoothstep(.008,.038,abs(fissure.b-.5))) * smoothstep(.59,.83,weather.b);
float patch = smoothstep(.63,.68,patina.b+.15*(chips.g-.5)) * smoothstep(.3,.6,weather.g);
float tone = max(.26,1.0 + grain + aged - .185*polish - .43*crack - .16*patch);
float3 color = float3(.054,.055,.058) * tone;
color += float3(.035,.027,.018) * verge * (.40+patina.b+grain);
color += float3(.007,.003,-.005) * (weather.b + chips.b - 1.0);
// UV metres follow connected edges. Red fades the hard shoulder at junctions.
// Green is restricted to structural decks. Neither channel encodes traffic rules.
float pixelM = max(.001, fwidth(p.y));
float margin = widthM * .5 - abs(p.y);
// Width varies with the available verge. The strip on the kerb side carries
// lighter aggregate, a tar joint and runoff. Keep the seam behind the white line.
float shoulderM = p.y<0.?verges.x:verges.y;
float stripeActive = useVerge * smoothstep(.09,.18,shoulderM);
float apron = stripeActive * (1.0 - smoothstep(shoulderM-.05, shoulderM+.06+pixelM, margin));
float tar = (1.0-smoothstep(.008,.022+pixelM,abs(margin-shoulderM+.121+.04*(patina.b-.5))))
            * (1.0-smoothstep(.05,.26,pixelM));
color = lerp(color, color * (1.09+.26*aged-.39*tar) + float3(.017,.016,.013)*(.5+patina.r+grain),apron);
float markByte = RoadAlpha * 255.0;
// 221 is the local asphalt finish inside a hatched island. Retain the
// original aggregate, seams and wear, while suppressing lane/edge paint.
float edgeMask = step(.5,abs(markByte-221.));
float markOn = step(0.5, markByte) * (1.0 - step(127.5, markByte)) * step(0.014, RoadData.b);
float markCodeF = floor(markByte + 0.5) - 1.0;
float laneModeF = floor(markCodeF / 8.0 + 0.001); // 0=two-way, 1=divided-L, 2=divided-R, 3=one-way, 4=divided-L(no-orange), 5=divided-R(no-orange)
float laneCountF = markCodeF - laneModeF * 8.0;
if (markOn > 0.5) {
    if ((abs(laneModeF - 1.0) < 0.25 || abs(laneModeF - 4.0) < 0.25) && p.y < 0.0) edgeMask = 0.0;
    if ((abs(laneModeF - 2.0) < 0.25 || abs(laneModeF - 5.0) < 0.25) && p.y > 0.0) edgeMask = 0.0;
}
float edgePaint = 1.0 - smoothstep(.053, .071+pixelM, abs(margin-shoulderM));
float edgeWear = saturate(.95 + .5*grain + .25*aged - .65*crack - .30*patch);
edgePaint *= stripeActive * edgeMask * edgeWear * (1.0-smoothstep(.08,.35,pixelM));
color = lerp(color,float3(.61,.61,.56) * (1.+.16*grain),edgePaint);
// Unified lane dividers (車両通行帯) & orange center/median lines inside M_NRAsphalt.
// Shares exact UV/depth/AA with 路側帯 — zero Z-fighting, zero flickering, zero popping.
float driveLeft = -0.5 * widthM + verges.x * useVerge;
float driveRight = 0.5 * widthM - verges.y * useVerge;
float driveSpan = max(1.0, driveRight - driveLeft);
float centerDrive = 0.5 * (driveLeft + driveRight);
float pixelX = max(0.001, fwidth(p.x));
float laneFadeY = 1.0 - smoothstep(0.09, 0.42, pixelM);
float dashFadeX = 1.0 - smoothstep(0.35, 1.35, pixelX);
float orangePaint = 0.0;
float dashWhite = 0.0;
if (markOn > 0.5 && useVerge > 0.01) {
    float wearLine = saturate(.94 + .45*grain + .22*aged - .60*crack - .28*patch);
    if (laneModeF < 0.5 && laneCountF >= 1.5) {
        orangePaint = (1.0 - smoothstep(0.072, 0.096 + pixelM, abs(p.y - centerDrive))) * useVerge * wearLine * laneFadeY;
    } else if (abs(laneModeF - 1.0) < 0.25) {
        orangePaint = (1.0 - smoothstep(0.068, 0.092 + pixelM, abs(p.y - driveLeft))) * useVerge * wearLine * laneFadeY;
    } else if (abs(laneModeF - 2.0) < 0.25) {
        orangePaint = (1.0 - smoothstep(0.068, 0.092 + pixelM, abs(p.y - driveRight))) * useVerge * wearLine * laneFadeY;
    }
    // Japan standard urban dashed lane divider (~4.4 m dash / 5.6 m gap on 10 m cycle, centered at 0.5 for zero wrap seam).
    float phase = frac(p.x / 10.0);
    float dPhase = abs(phase - 0.5);
    float dash = 1.0 - smoothstep(0.22, 0.235 + max(0.001, pixelX / 10.0), dPhase);
    float dashPresence = lerp(0.28, dash, dashFadeX);
    if (laneModeF < 0.5 && laneCountF >= 3.5) {
        float perDir = max(2.0, floor(laneCountF * 0.5 + 0.25));
        float halfSpan = driveSpan * 0.5;
        for (int k = 1; k < 4; ++k) {
            if ((float)k >= perDir - 0.1) break;
            float off = halfSpan * ((float)k / perDir);
            float d = min(abs(p.y - (centerDrive - off)), abs(p.y - (centerDrive + off)));
            dashWhite = max(dashWhite, 1.0 - smoothstep(0.060, 0.082 + pixelM, d));
        }
    } else if (laneModeF >= 0.5 && laneCountF >= 1.5) {
        for (int k = 1; k < 6; ++k) {
            if ((float)k >= laneCountF - 0.1) break;
            float ly = driveLeft + driveSpan * ((float)k / laneCountF);
            dashWhite = max(dashWhite, 1.0 - smoothstep(0.060, 0.082 + pixelM, abs(p.y - ly)));
        }
    }
    dashWhite *= useVerge * wearLine * laneFadeY * dashPresence;
}
color = lerp(color, float3(.64, .64, .58) * (1. + .14 * grain), dashWhite);
color = lerp(color, float3(.76, .27, .012) * (1. + .14 * grain), orangePaint);
float jointM = abs(frac(p.x/26.0 + .5)-.5)*26.0;
float blurM = max(.001,fwidth(p.x));
float band = (1.0-smoothstep(.065,.091+blurM,jointM)) * saturate(RoadData.g) * (1.0-smoothstep(.1,.47,blurM));
float gap = 1.0-smoothstep(.014,.026+blurM,jointM);
color = lerp(color,lerp(float3(.134,.141,.148),float3(.014,.017,.022),gap),band);
RoadRoughness = clamp(.80 + .24*grain + .18*aged - .24*polish + .08*verge - .085*patch, .42, .96);
RoadRoughness = lerp(RoadRoughness,.88-.31*tar,apron*.74);
RoadRoughness = lerp(RoadRoughness,.64+.14*grain,max(edgePaint,max(dashWhite,orangePaint)));
RoadRoughness = lerp(RoadRoughness,.49,band*(1.-gap));
// Dedicated paint vertices reserve the zero-width code. Derive fine wear
// from their continuous ground position even when clipped to many road faces.
float pigment = 1.0-step(.014,RoadData.b);
float3 ink = lerp(float3(.64,.37,.038),float3(.56,.54,.48),step(.52,RoadData.g));
// Red is otherwise a verge mask. Dedicated parking paint has zero
// road width and a reserved mid-range code, so lane markings stay neutral.
if (pigment > .5 && RoadData.g > .82) {
    if (abs(RoadData.r - .27) < .08) ink = float3(.012,.091,.335);
    if (abs(RoadData.r - .68) < .08) ink = float3(.012,.206,.120);
}
float scuff = smoothstep(.59,.74,chips.r+.125*(weather.g-.5));
float adhesion = saturate(.86 + .18*grain - .48*scuff - .47*crack);
color = lerp(color,lerp(float3(.068,.066,.061),ink,adhesion),pigment);
float rolled = saturate(.13+.56*polish+.14*patina.g+.12*patch);
float gloss = saturate(AfterDark) * (.06 + .19*rolled);
RoadRoughness = lerp(max(.29,RoadRoughness-gloss),.59-.09*AfterDark+.08*grain,pigment);
RoadNormal = normalize(float3((bed.r-float2(dx,dy))*(.62-.22*polish-.13*pigment),1.0));
return color;
"""


def facade(x,y):
    # One repeatable storey/window bay, not an actual photograph of a building.
    grain = ((x*17+y*31+x*y*3)%13)-6
    if 37<=x<219 and 28<=y<195:
        if x<43 or x>=213 or y<34 or y>=189 or 125<=x<=130 or 109<=y<=114:
            return (57,58,58)
        return (44+y//10,69+y//8,84+y//7)
    if 195<=y<204: return (116,112,105)
    return tuple(c+grain for c in (169,165,153))

def texture(name, pixel, n):
    with tempfile.TemporaryDirectory() as tmp:
        f=os.path.join(tmp,name+'.png'); png(f,n,n,pixel)
        t=unreal.AssetImportTask(); t.filename=f; t.destination_path=ROOT; t.destination_name=name
        t.automated=True; t.replace_existing=True; t.save=True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    obj=unreal.EditorAssetLibrary.load_asset(ROOT+'/'+name)
    if not obj: raise RuntimeError('Texture import failed: '+name)
    return obj

def wiring_error(message):
    # A graph contract failure cannot be repaired by disabling the renderer.
    marker = os.environ.get('NIGHTRELAY_MATERIAL_GRAPH_ERROR')
    if marker:
        with open(marker, 'w', encoding='utf-8') as f:
            f.write(message)
    raise RuntimeError(message)


def wire(l, source, target, semantic, index, arity, output=''):
    """Only used for known material inputs and RGB/scalar or texture outputs.

    A blank output selects the primary output (RGB for VertexColor/TextureSample,
    scalar for ScalarParameter, value for Lerp). It is independent of UI labels.
    Query actual input names instead of assuming the English editor labels.
    """
    discover = getattr(l, 'get_material_expression_input_names', None)
    names = [str(n) for n in discover(target)] if callable(discover) else None
    if names is not None:
        if len(names) != arity or len(set(names)) != arity or any(not n for n in names[1:]):
            wiring_error('Unexpected material inputs for '+semantic+': '+repr(names))
        # Use a semantic match when exposed; otherwise use the documented order
        # of this exact expression class, never guess across arbitrary nodes.
        pin = semantic if semantic in names else names[index]
    else:
        pin = '' if index == 0 else semantic
    if not l.connect_material_expressions(source, output, target, pin):
        # Some versions expose a label for the first input but accept only the
        # API's first-input selector. Do not use this for B or Alpha.
        if index != 0 or pin == '' or not l.connect_material_expressions(source, output, target, ''):
            wiring_error('Material wiring failed '+semantic+'; input='+repr(pin)+'; inputs='+repr(names))
    unreal.log('Night Relay material wire '+semantic+' -> '+repr(pin))


def road_material():
    aggregate=texture('T_NRAggregate',aggregate_field(),512)
    aggregate.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_MASKS)
    aggregate.set_editor_property('srgb',False)
    if not unreal.EditorAssetLibrary.save_loaded_asset(aggregate,False):
        raise RuntimeError('Save failed: T_NRAggregate')
    m=unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_NRAsphalt',ROOT,unreal.Material,unreal.MaterialFactoryNew())
    if not m: raise RuntimeError('Material creation failed: M_NRAsphalt')
    m.set_editor_property('two_sided',True)
    l=unreal.MaterialEditingLibrary
    uv=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-820,-340)
    data=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-820,-100)
    tex=l.create_material_expression(m,unreal.MaterialExpressionTextureObject,-820,120)
    tex.set_editor_property('texture',aggregate)
    tex.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    shader=l.create_material_expression(m,unreal.MaterialExpressionCustom,-410,-340)
    shader.set_editor_property('description','Night Relay asphalt')
    shader.set_editor_property('code',ASPHALT_SHADER)
    result=unreal.CustomMaterialOutputType
    shader.set_editor_property('output_type',result.CMOT_FLOAT3)
    night=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-820,370)
    night.set_editor_property('parameter_name','NRNight')
    night.set_editor_property('default_value',0.0)
    margins=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-820,555)
    margins.set_editor_property('coordinate_index',1)
    args=[('RoadMeters',uv,''),('RoadData',data,''),('StoneMap',tex,''),('AfterDark',night,''),('EdgeMeters',margins,''),('RoadAlpha',data,'A')]
    inputs=[]
    for label,_,_ in args:
        i=unreal.CustomInput()
        i.set_editor_property('input_name',label)
        inputs.append(i)
    shader.set_editor_property('inputs',inputs)
    outputs=[]
    for label,kind in [('RoadRoughness',result.CMOT_FLOAT1),('RoadNormal',result.CMOT_FLOAT3)]:
        o=unreal.CustomOutput()
        o.set_editor_property('output_name',label)
        o.set_editor_property('output_type',kind)
        outputs.append(o)
    shader.set_editor_property('additional_outputs',outputs)
    for index,(label,node,out) in enumerate(args):
        wire(l,node,shader,label,index,len(args),out)
    props=unreal.MaterialProperty
    for label,prop in [('',props.MP_BASE_COLOR),('RoadRoughness',props.MP_ROUGHNESS),('RoadNormal',props.MP_NORMAL)]:
        if not l.connect_material_property(shader,label,prop):
            wiring_error('M_NRAsphalt output wiring failed: '+label)
    rain_layer.coat(m,'M_NRAsphalt',(shader,''),(shader,'RoadRoughness'),(shader,'RoadNormal'),architecture.expression,wire,wiring_error,.43)
    if not DEFER_COMPILE: l.recompile_material(m)
    if not unreal.EditorAssetLibrary.save_loaded_asset(m,False):
        raise RuntimeError('Save failed: M_NRAsphalt')
    return aggregate


def material(name, tex, mix, rough, color=None, metallic=0.0, specular=0.35, tint=False):
    m=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())
    if not m: raise RuntimeError('Material creation failed')
    l=unreal.MaterialEditingLibrary
    if name == 'M_Surface':
        # Color confidence in the photo alpha controls RGB selection only.
        # It must never create holes via the material's opacity.
        m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_OPAQUE)
    if name == 'M_NRTransitGlass':
        m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property('two_sided',True)
        opacity=l.create_material_expression(m,unreal.MaterialExpressionConstant,-240,520)
        opacity.set_editor_property('r',.32)
        l.connect_material_property(opacity,'',unreal.MaterialProperty.MP_OPACITY)
    if color is not None:
        # Solid-color materials do not need any texture or Lerp nodes.
        base=l.create_material_expression(m,unreal.MaterialExpressionConstant3Vector,-250,-350);base.set_editor_property('constant',unreal.LinearColor(*color,1.0))
    else:
        texn=l.create_material_expression(m,unreal.MaterialExpressionTextureSampleParameter2D,-600,-200)
        texn.set_editor_property('parameter_name','Photo'); texn.set_editor_property('texture',tex)
        vc=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-600,120)
        weight=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-600,300)
        weight.set_editor_property('parameter_name','PhotoWeight'); weight.set_editor_property('default_value',mix)
        photo_weight=weight
        if name == 'M_Surface':
            # Reject partially filtered alpha too. RGB from a neighboring
            # masked texel is not evidence. Older photographs keep their weight.
            mask=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-740,600)
            mask.set_editor_property('parameter_name','PhotoMaskWeight');mask.set_editor_property('default_value',0.0)
            constants=[]
            for index,value in enumerate((1.0,0.0,.9984)):
                n=l.create_material_expression(m,unreal.MaterialExpressionConstant,-860,500+55*index)
                n.set_editor_property('r',value);constants.append(n)
            one,zero,limit=constants
            valid_texel=l.create_material_expression(m,unreal.MaterialExpressionIf,-650,480)
            wire(l,texn,valid_texel,'A',0,5,'A')
            for i,(node,name_in) in enumerate(((limit,'B'),(one,'A > B'),(zero,'A == B'),(zero,'A < B')),1):
                wire(l,node,valid_texel,name_in,i,5)
            enabled=l.create_material_expression(m,unreal.MaterialExpressionLinearInterpolate,-490,480)
            wire(l,one,enabled,'A',0,3);wire(l,valid_texel,enabled,'B',1,3);wire(l,mask,enabled,'Alpha',2,3)
            photo_weight=l.create_material_expression(m,unreal.MaterialExpressionMultiply,-380,340)
            wire(l,weight,photo_weight,'A',0,2);wire(l,enabled,photo_weight,'B',1,2)
        blend=l.create_material_expression(m,unreal.MaterialExpressionLinearInterpolate,-250,0)
        for node,inp,index in [(vc,'A',0),(texn,'B',1),(photo_weight,'Alpha',2)]:
            wire(l,node,blend,inp,index,3)
        base=blend
        if tint:
            mult=l.create_material_expression(m,unreal.MaterialExpressionMultiply,-40,0)
            wire(l,blend,mult,'A',0,2)
            wire(l,vc,mult,'B',1,2)
            base=mult
    if name == 'M_Surface':
        base=architecture.terrain_expression(unreal,m,vc,base,mineral,wire,wiring_error,tex)
        blend_ground=base
        # Photographs already include daylight. Keep a small fraction of the
        # same texels from receiving scene lighting twice, but keep full
        # daylight/night dynamics for surfaces without a bound source image.
        preserve=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-260,520)
        preserve.set_editor_property('parameter_name','PhotoColorSupport');preserve.set_editor_property('default_value',0.0)
        alpha=l.create_material_expression(m,unreal.MaterialExpressionMultiply,-80,420)
        wire(l,preserve,alpha,'A',0,2);wire(l,photo_weight,alpha,'B',1,2)
        black=l.create_material_expression(m,unreal.MaterialExpressionConstant,-120,580)
        black.set_editor_property('r',0.0)
        kept=l.create_material_expression(m,unreal.MaterialExpressionLinearInterpolate,80,440)
        wire(l,black,kept,'A',0,3);wire(l,base,kept,'B',1,3);wire(l,alpha,kept,'Alpha',2,3)
        dropped=l.create_material_expression(m,unreal.MaterialExpressionLinearInterpolate,80,80)
        wire(l,base,dropped,'A',0,3);wire(l,black,dropped,'B',1,3);wire(l,alpha,dropped,'Alpha',2,3)
        if not l.connect_material_property(kept,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR):
            wiring_error('Photo source colour support wiring failed: '+name)
        base=dropped
    if name.startswith('M_NRStudio'):
        # Exposure-independent orbit light. It does not illuminate the actual game.
        xray=name.endswith('Glass')
        wireframe=name.endswith('Wire')
        m.set_editor_property('two_sided',True)
        m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT if xray else unreal.BlendMode.BLEND_MASKED)
        if wireframe: m.set_editor_property('wireframe',True)
        mode=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-860,-120)
        mode.set_editor_property('parameter_name','StudioMode')
        camera=l.create_material_expression(m,unreal.MaterialExpressionCameraVectorWS,-860,-360)
        normal=l.create_material_expression(m,unreal.MaterialExpressionPixelNormalWS,-860,-600)
        coord=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-860,-820)
        prop=unreal.MaterialProperty
        light=architecture.expression(unreal,m,'Portrait booth • softbox and cyclorama',r"""
if(Mode>2.5){
  float2 d=(UV-.5)*float2(1.2,.91);
  float a=exp(-dot(d,d)*6.7);
  float pool=exp(-pow((UV.y-.911)*19.,2.)-pow((UV.x-.5)*3.3,2.));
  float shadow=exp(-pow((UV.y-.910)*64.,2.)-pow((UV.x-.5)*6.4,2.));
  Cover=1.;
  return (float3(.009,.027,.05)+a*float3(.016,.124,.184)+pool*float3(.045,.22,.24))*(1.-shadow*.63);
}
float3 n=normalize(N);
float3 v=normalize(ViewDir);
float3 r=normalize(cross(float3(0,0,1),v)+.00001);
float3 h=normalize(cross(v,r));
float3 k=normalize(v+.59*r+.87*h);
float3 f=normalize(v-.85*r+.09*h);
float mainLight=saturate(.18+.82*dot(n,k));
float rim=pow(saturate(1.-abs(dot(n,v))),3.2);
float glossy=pow(saturate(dot(n,normalize(k+v))),48.);
float3 c=Pigment;
Cover=Category>.92?1.:.30;
if(Mode>.5 && Mode<1.5){
    c*=Albedo;
    Cover=Mask;
}else if(Mode>1.5 && Category<.8){
    c*=.22+.78*saturate(Albedo.r);
}
return c*(float3(.47,.53,.64)+float3(1.29,1.17,1.06)*mainLight+.23*saturate(dot(n,f)))
    +glossy*.072+rim*float3(.07,.22,.26)*(.48+.52*mainLight);
""",[('Pigment',vc,''),('Category',vc,'A'),('Mode',mode,''),('Albedo',texn,''),('Mask',texn,'A'),
    ('ViewDir',camera,''),('N',normal,''),('UV',coord,'')],
        [('Cover',unreal.CustomMaterialOutputType.CMOT_FLOAT1,prop.MP_OPACITY if xray else prop.MP_OPACITY_MASK)],wire,wiring_error)
        if not l.connect_material_property(light,'',prop.MP_EMISSIVE_COLOR): wiring_error('Portrait light')
        m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
        if not xray: m.set_editor_property('opacity_mask_clip_value',.21)
        if not DEFER_COMPILE: l.recompile_material(m)
        if not unreal.EditorAssetLibrary.save_loaded_asset(m,False): raise RuntimeError('Save failed: '+name)
        return
    if name == 'M_NRLiving':
        # Hair uses Rocketbox opacity, while skin and garments stay opaque.
        m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_MASKED)
        m.set_editor_property('two_sided',True)
        m.set_editor_property('opacity_mask_clip_value',.39)
        if not l.connect_material_property(texn,'A',unreal.MaterialProperty.MP_OPACITY_MASK):
            wiring_error('Rocketbox hair opacity')
        detail=l.create_material_expression(m,unreal.MaterialExpressionTextureSampleParameter2D,-620,485)
        detail.set_editor_property('parameter_name','DetailMap')
        detail.set_editor_property('texture',tex)
        # Both texture parameters are colour samplers. Restore signed XY
        # from sRGB before reconstructing the unit tangent-space normal.
        relief=architecture.expression(unreal,m,'Rocketbox • woven cloth and skin',r"""
float2 v = saturate(MapXY.rg);
float2 xy = lerp(v*12.92,1.055*pow(max(v,.00001),.41666667)-.055,step(.0031308,v))*2.-1.;
xy *= .78;
return normalize(float3(xy,sqrt(saturate(1.-dot(xy,xy)))));
""",[('MapXY',detail,'')],[],wire,wiring_error)
        if not l.connect_material_property(relief,'',unreal.MaterialProperty.MP_NORMAL):
            wiring_error('Rocketbox tangent normal')
    if name == 'M_NRPortrait':
        tint=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-850,-320)
        uv=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-850,-130)
        kind=unreal.CustomMaterialOutputType
        prop=unreal.MaterialProperty
        wet=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-850,75)
        wet.set_editor_property('parameter_name','WetCloth')
        wet.set_editor_property('default_value',0.)
        base=architecture.expression(unreal,m,'Cloth grain, complexion and blued metal',r"""
float cloth = 1.-smoothstep(.13,.33,Category);
float metal = smoothstep(.73,.89,Category);
float2 p=Tex*float2(290.,380.);
float2 freq=max(abs(ddx(p)),abs(ddy(p)));
float2 fade=1.-smoothstep(.09,.68,freq);
float2 yarn=cos(6.2831853*p)*fade;
float2 cell=floor(p*.44);
float seed=frac(52.982*frac(dot(cell,float2(.06711056,.00583715))))-.5;
float grain=seed*(1.-smoothstep(.21,1.6,max(freq.x,freq.y)));
float weave=(yarn.x+yarn.y)*.055+grain*.16;
float fold=sin(Tex.x*58.+2.2*sin(Tex.y*24.))*.032;
float3 col=Tint*(1.+cloth*(weave+fold)+(1.-cloth)*grain*.048);
SurfaceNormal=normalize(float3(yarn*.058*cloth+grain*.023,1.));
SurfaceRoughness=clamp(lerp(.49,.78,cloth)-.2*metal+.04*grain,.21,.88);
SurfaceMetal=metal*.67;
float coat = saturate(Wetness*(1.-metal));
SurfaceRoughness=lerp(SurfaceRoughness,.225+.05*grain,coat);
return col*(1.-coat*(.10+cloth*.32));
""",[('Tint',tint,''),('Category',tint,'A'),('Tex',uv,''),('Wetness',wet,'')],
            [('SurfaceNormal',kind.CMOT_FLOAT3,prop.MP_NORMAL),('SurfaceRoughness',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS),
             ('SurfaceMetal',kind.CMOT_FLOAT1,prop.MP_METALLIC)],wire,wiring_error)
    if name == 'M_Water':
        uv=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-780,-480)
        time=l.create_material_expression(m,unreal.MaterialExpressionTime,-780,-310)
        eye=l.create_material_expression(m,unreal.MaterialExpressionCameraVectorWS,-780,-140)
        tint=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-780,70)
        water_model=getattr(unreal.MaterialShadingModel,'MSM_SINGLE_LAYER_WATER',None)
        volume=getattr(unreal,'MaterialExpressionSingleLayerWaterMaterialOutput',None)
        use_volume=water_model is not None and volume is not None
        if use_volume:
            m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_OPAQUE)
            volume_inputs=[]
            # UE coefficients are per centimetre. The damped transmitted colour
            # also keeps an aerial photograph beneath a shallow DEM believable.
            for i,(label,val) in enumerate([('ScatteringCoefficients',(.0011,.0037,.0046)),
                                            ('AbsorptionCoefficients',(.019,.0079,.0054)),
                                            ('PhaseG',.24),('ColorScaleBehindWater',(.44,.59,.62))]):
                if isinstance(val,tuple):
                    node=l.create_material_expression(m,unreal.MaterialExpressionConstant3Vector,-220,670+i*120)
                    node.set_editor_property('constant',unreal.LinearColor(*val,1.))
                else:
                    node=l.create_material_expression(m,unreal.MaterialExpressionConstant,-220,670+i*120)
                    node.set_editor_property('r',val)
                volume_inputs.append((node,label))
            output=l.create_material_expression(m,volume,120,690)
            for i,(node,label) in enumerate(volume_inputs):
                wire(l,node,output,label,i,4)
            layer=l.create_material_expression(m,unreal.MaterialExpressionConstant,-180,435)
            layer.set_editor_property('r',.54)
            if not l.connect_material_property(layer,'',unreal.MaterialProperty.MP_OPACITY):
                wiring_error('Single layer water surface opacity')
        kind=unreal.CustomMaterialOutputType
        base=architecture.expression(unreal,m,'Directional swell, wind ripples, silt and bank froth',r"""
// World-locked metre coordinates. The same phase crosses tile boundaries.
float2 p=UV*10.;
float t=ClockSeconds;
float footprint=max(length(ddx(p)),length(ddy(p)));
float ocean=smoothstep(.045,.085,Dye.b-Dye.g);
float stream=1.-smoothstep(-.010,.010,Dye.b-Dye.g);
float2 wind=normalize(lerp(float2(.84,.54),float2(.35,.94),stream));
float2 crosswind=float2(-wind.y,wind.x);
float swell=dot(p,wind)*.88-1.37*t+.42*sin(.53*dot(p,crosswind)-.65*t);
float surge=dot(p,float2(-1.75,1.04))-.91*t+.57*sin(swell);
float2 bend=float2(sin(surge),sin(swell));
float2 chop=p+.064*bend;
float run=dot(chop,wind)*5.46-t*(2.3+stream*1.42);
float turn=dot(chop,crosswind)*9.71+t*2.71+.5*sin(run);
float crests=dot(chop,float2(13.67,-9.21))-4.53*t+.58*cos(turn);
float capillary=dot(chop,float2(31.49,20.3))+6.21*t+.9*sin(crests);
float2 slope=wind*(.024+.095*ocean)*cos(swell)+float2(-.86,.51)*(.02+.047*ocean)*cos(surge);
slope+=wind*.079*cos(run)*(1.-smoothstep(.09,.37,footprint));
slope+=crosswind*.057*sin(turn)*(1.-smoothstep(.05,.25,footprint));
slope+=float2(.034,-.026)*sin(crests)*(1.-smoothstep(.027,.13,footprint));
slope+=float2(.019,.027)*cos(capillary)*(1.-smoothstep(.012,.065,footprint));
float2 normalXY=slope*(1.-smoothstep(.48,2.8,footprint));
WaterNormal=normalize(float3(-normalXY.x,normalXY.y,1.));
float3 worldN=normalize(float3(-normalXY.y,-normalXY.x,1.));
float grazing=pow(1.-saturate(dot(worldN,Eye)),4.);
float bank=(1.-smoothstep(.02,.30,Shore))*stream;
float broken=saturate(.56+.23*sin(turn)+.23*sin(crests)+.28*sin(run));
float bubbles=smoothstep(.46,.89,broken)*bank*(1.-smoothstep(.06,.31,footprint));
float glints=smoothstep(.95,1.,.56*sin(swell)+.44*cos(surge))*ocean*.24;
float foam=saturate(bubbles*.61+glints);
WaterRoughness=clamp(.128+.04*stream+.032*sin(surge)+foam*.29+.07*smoothstep(.19,1.2,footprint),.082,.54);
float3 water=Dye.rgb*(.77+.083*sin(swell)+.077*cos(surge)+.067*sin(run)*(1.-smoothstep(.08,.4,footprint)));
water+=float3(.014,.033,.024)*bank;
water=lerp(water,float3(.095,.166,.217),.57*grazing);
return lerp(water,float3(.52,.65,.66),foam);
""",[('UV',uv,''),('ClockSeconds',time,''),('Eye',eye,''),('Dye',tint,''),('Shore',tint,'A')],
            [('WaterNormal',kind.CMOT_FLOAT3,unreal.MaterialProperty.MP_NORMAL),
             ('WaterRoughness',kind.CMOT_FLOAT1,unreal.MaterialProperty.MP_ROUGHNESS)],wire,wiring_error)
    if name == 'M_NRSignal':
        vc=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-780,80)
        uv=l.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-780,-230)
        time=l.create_material_expression(m,unreal.MaterialExpressionTime,-780,-90)
        kind=unreal.CustomMaterialOutputType
        prop=unreal.MaterialProperty
        base=architecture.expression(unreal,m,'Signal LED array and simulated game phase',r"""
float t=fmod(ClockSeconds+(Code.g>.5?32.:0.),64.);
bool walk=Code.b>.5;
if(walk) t=fmod(t+32.,64.);
bool go=walk?(t<20.||(t<25.5&&frac(t*1.95)<.58)):t<26.;
bool amber=!walk&&t>=26.&&t<29.;
bool red=walk?t>=25.5:t>=29.;
float3 dye=Code.r<.25?float3(1.,.018,.006):Code.r>.75?float3(.009,.89,.48):float3(1.,.39,.009);
float activeLamp=Code.r<.25?(red?1.:0.):Code.r>.75?(go?1.:0.):(amber?1.:0.);
float2 p=UV*2.-1.;
float radius=length(p);
float spread=length(fwidth(UV));
float2 grid=(p+1.)*10.;
float rim=1.-smoothstep(.82,1.,radius);
float diodes=lerp(1.-smoothstep(.23,.47,length(frac(grid)-.5)),.67,smoothstep(.012,.066,spread));
float mask=.57+.43*rim;
if(walk){
    bool moving=Code.r>.5;
    float d=length(p-float2(.0,-.65))-.137;
    float2 q=float2(p.x,p.y-clamp(p.y,-.425,.135));
    d=min(d,length(q)-.117);
    float2 a=float2(0.,-.39);
    float2 b=float2(moving?.411:.179,moving?-.047:.068);
    q=float2(abs(p.x),p.y);
    d=min(d,length((q-a)-b*saturate(dot(q-a,b)/dot(b,b)))-.062);
    a=float2(.0,.075);
    b=float2(moving?.34:.105,.695);
    d=min(d,length((q-a)-b*saturate(dot(q-a,b)/dot(b,b)))-.081);
    mask=1.-smoothstep(-.017,.014+min(.115,spread),d);
}
SignalLight=dye*mask*(.11+diodes)*activeLamp*(walk?7.:6.3);
return (.007+float3(.05,.062,.061)*rim*.22)+dye*mask*(.034+.06*activeLamp);
""",[('UV',uv,''),('ClockSeconds',time,''),('Code',vc,'')],
            [('SignalLight',kind.CMOT_FLOAT3,prop.MP_EMISSIVE_COLOR)],wire,wiring_error)
    if name == 'M_NREnamel':
        base=l.create_material_expression(m,unreal.MaterialExpressionVertexColor,-470,-340)
        reflect=l.create_material_expression(m,unreal.MaterialExpressionMultiply,-180,-150)
        reflect.set_editor_property('const_b',.19)
        wire(l,base,reflect,'A',0,2)
        if not l.connect_material_property(reflect,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR):
            wiring_error('Guide panel illumination')
    if not l.connect_material_property(base,'',unreal.MaterialProperty.MP_BASE_COLOR): wiring_error('Base Color wiring failed: '+name)
    if name == 'M_Surface':
        # The runtime uses four conservative view-derived appearance bins.
        # All preexisting materials keep the identical scalar default.
        r=l.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-250,250)
        r.set_editor_property('parameter_name','RPCSurfaceRoughness');r.set_editor_property('default_value',rough)
    else:
        r=l.create_material_expression(m,unreal.MaterialExpressionConstant,-250,250);r.set_editor_property('r',rough)
    if name not in ('M_Water','M_NRPortrait'):
        if not l.connect_material_property(r,'',unreal.MaterialProperty.MP_ROUGHNESS): wiring_error('Roughness wiring failed: '+name)
    for prop,val in [(unreal.MaterialProperty.MP_METALLIC,metallic),(unreal.MaterialProperty.MP_SPECULAR,specular)]:
        if name=='M_NRPortrait' and prop==unreal.MaterialProperty.MP_METALLIC:
            continue
        node=l.create_material_expression(m,unreal.MaterialExpressionConstant,-250,450);node.set_editor_property('r',val)
        if not l.connect_material_property(node,'',prop): wiring_error('PBR wiring failed: '+name)
    if name not in ('M_Water','M_NRSignal','M_NRTransitGlass'):
        norm=(relief,'') if name=='M_NRLiving' else (base,'SurfaceNormal') if name=='M_NRPortrait' else (blend_ground,'TerrainNormal') if name=='M_Surface' else None
        grain=(base,'SurfaceRoughness') if name=='M_NRPortrait' else (r,'')
        rain_layer.coat(m,name,(base,''),grain,norm,architecture.expression,wire,wiring_error,specular)
    if name == 'M_Water' and use_volume:
        # Switch shading only after all inputs exist, including the volume output.
        m.set_editor_property('shading_model',water_model)
    if not DEFER_COMPILE:
        l.recompile_material(m)
    else:
        unreal.log_warning('Night Relay: explicit compile deferred to Cook: ' + name)
    if not unreal.EditorAssetLibrary.save_loaded_asset(m,False): raise RuntimeError('Save failed: '+name)

def vehicle_finishes(white):
    lib=unreal.MaterialEditingLibrary
    make=lib.create_material_expression
    kind=unreal.CustomMaterialOutputType
    prop=unreal.MaterialProperty
    def fresh(label):
        mat=unreal.AssetToolsHelpers.get_asset_tools().create_asset(label,ROOT,unreal.Material,unreal.MaterialFactoryNew())
        if not mat:
            raise RuntimeError('Cannot create '+label)
        return mat
    def save(mat):
        if not DEFER_COMPILE:
            lib.recompile_material(mat)
        if not unreal.EditorAssetLibrary.save_loaded_asset(mat,False):
            raise RuntimeError('Cannot save surface finish')
    # Depth-tested ribbons. Vary the light by particle age, without a
    # full-screen overlay or an emissive tint on the entire weapon.
    m=fresh('M_NRActionLight')
    m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided',True)
    ink=make(m,unreal.MaterialExpressionVertexColor,-580,-80)
    flare=make(m,unreal.MaterialExpressionMultiply,-260,-150)
    flare.set_editor_property('const_b',5.6)
    wire(lib,ink,flare,'A',0,2)
    if not lib.connect_material_property(flare,'',prop.MP_EMISSIVE_COLOR) or not lib.connect_material_property(ink,'A',prop.MP_OPACITY):
        wiring_error('Action ribbon energy and fade')
    save(m)
    m=fresh('M_NRFinish')
    tint=make(m,unreal.MaterialExpressionVertexColor,-870,-240)
    coords=make(m,unreal.MaterialExpressionTextureCoordinate,-870,-470)
    eye=make(m,unreal.MaterialExpressionCameraVectorWS,-870,-60)
    base=architecture.expression(unreal,m,'Leather grain, brushed alloy, clearcoat, ceramic and instrument light',r"""
float leather=1.-smoothstep(.06,.12,abs(ClassID-.22));
float alloy=1.-smoothstep(.06,.12,abs(ClassID-.43));
float paint=1.-smoothstep(.05,.11,abs(ClassID-.64));
float glazing=1.-smoothstep(.05,.11,abs(ClassID-.82));
float lamps=smoothstep(.92,.99,ClassID);
float2 q=UV*480.;
float2 px=abs(ddx(q))+abs(ddy(q));
float3 h=frac(floor(q).xyx*float3(.11369,.1099,.13787));
h+=dot(h,h.yzx+19.19);
float pores=(frac((h.x+h.y)*h.z)-.5)*(1.-smoothstep(.11,1.6,max(px.x,px.y)));
float brushing=sin(UV.y*3840.+sin(UV.x*3.9))*(1.-smoothstep(.05,.59,px.y));
float3 albedo=Tint*(1.+pores*(.12+.16*leather)+.052*brushing*alloy);
float horizon=smoothstep(-.18,.33,-Eye.z);
albedo+=glazing*float3(.045,.079,.099)*(.42+horizon);
Rough=clamp(.76-.29*leather-.45*alloy-.563*paint-.636*glazing+.057*pores,.079,.86);
Metal=.81*alloy+.28*paint+.11*glazing;
NormalOut=normalize(float3(pores*.161*leather,.035*brushing*alloy+pores*.11*leather,1.));
Glow=lamps*Tint*2.16;
return albedo;
""",[('UV',coords,''),('Tint',tint,''),('ClassID',tint,'A'),('Eye',eye,'')],
        [('Rough',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS),('Metal',kind.CMOT_FLOAT1,prop.MP_METALLIC),
         ('NormalOut',kind.CMOT_FLOAT3,prop.MP_NORMAL),('Glow',kind.CMOT_FLOAT3,prop.MP_EMISSIVE_COLOR)],wire,wiring_error)
    if not lib.connect_material_property(base,'',prop.MP_BASE_COLOR):
        wiring_error('Hard surface material base')
    rain_layer.coat(m,'M_NRFinish',(base,''),(base,'Rough'),(base,'NormalOut'),architecture.expression,wire,wiring_error)
    save(m)
    # City edge hardware shares a draw section. All UVs here are physical
    # metres, including narrow returns and mullions. Keep paint dielectric.
    m=fresh('M_NRCityHardware')
    coords=make(m,unreal.MaterialExpressionTextureCoordinate,-870,-470)
    tint=make(m,unreal.MaterialExpressionVertexColor,-870,-225)
    group=make(m,unreal.MaterialExpressionTextureCoordinate,-870,0)
    group.set_editor_property('coordinate_index',1)
    base=architecture.expression(unreal,m,'Galvanized flashings and powder-coated architectural details',r"""
float2 footprint=max(fwidth(UV.xy),.00001);
float px=max(footprint.x,footprint.y);
float2 p=UV.xy+frac(Group.xy*float2(.0791,.0157))*8.;
float3 hashA=frac(floor(p.xyx*float3(750.,373.,970.))*.1031);
hashA+=dot(hashA,hashA.yzx+33.33);
float stipple=(frac((hashA.x+hashA.y)*hashA.z)-.5)*(1.-smoothstep(.001,.005,px));
float3 hashB=frac(floor(p.xyx*float3(24.,3.1,7.8))*.1031);
hashB+=dot(hashB,hashB.yzx+33.33);
float streak=(frac((hashB.x+hashB.y)*hashB.z)-.5)*(1.-smoothstep(.018,.11,px));
float lum=dot(Tint.rgb,float3(.2126,.7152,.0722));
float cmax=max(max(Tint.r,Tint.g),Tint.b);
float chroma=(cmax-min(Tint.r,min(Tint.g,Tint.b)))/max(.025,cmax);
float bare=(1.-smoothstep(.09,.32,chroma))*smoothstep(.14,.36,lum);
float edge=(1.-smoothstep(.0,.0025+px,min(UV.x,UV.y)))*(1.-smoothstep(.002,.018,px));
float dust=(1.-smoothstep(.0,.048+px,UV.y))*(1.-smoothstep(.025,.28,px));
float brushed=sin(p.y*2350.+.45*sin(p.x*7.1))*(1.-smoothstep(.00025,.002,footprint.y));
float3 c=Tint.rgb*(1.+.077*stipple+.061*streak+.029*bare*brushed-.105*dust);
Metal=.09+.49*bare;
Rough=clamp(.47-.15*bare+.125*dust+.13*stipple+.05*streak-.079*edge,.21,.80);
NormalOut=normalize(float3(.048*stipple-.13*edge,.066*brushed*bare+.052*stipple-.074*edge,1.));
return max(.002,c);
""",[('UV',coords,''),('Tint',tint,''),('Group',group,'')],
        [('Rough',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS),('Metal',kind.CMOT_FLOAT1,prop.MP_METALLIC),
         ('NormalOut',kind.CMOT_FLOAT3,prop.MP_NORMAL)],wire,wiring_error)
    if not lib.connect_material_property(base,'',prop.MP_BASE_COLOR):
        wiring_error('City hardware surface base')
    rain_layer.coat(m,'M_NRCityHardware',(base,''),(base,'Rough'),(base,'NormalOut'),architecture.expression,wire,wiring_error)
    save(m)
    # Local centimetres, one batch for the walk-in shop or residence.
    # Alpha is an authored material class, never a glazing opacity.
    m=fresh('M_NRShopSurface')
    coords=make(m,unreal.MaterialExpressionTextureCoordinate,-870,-470)
    tint=make(m,unreal.MaterialExpressionVertexColor,-870,-225)
    base=architecture.expression(unreal,m,'Shop fittings, wood, ceramic, acrylic, light boxes',r"""
float2 p=UV;
float brass=1.-smoothstep(.035,.065,abs(ClassID-.14));
float wood=1.-smoothstep(.034,.064,abs(ClassID-.28));
float tile=1.-smoothstep(.034,.064,abs(ClassID-.42));
float translucentPanel=1.-smoothstep(.036,.065,abs(ClassID-.56));
float diffuser=1.-smoothstep(.034,.066,abs(ClassID-.70));
float fabric=1.-smoothstep(.034,.066,abs(ClassID-.84));
float2 rate=fwidth(p);
float px=max(rate.x,rate.y);
float2 cell=floor(p/60.);
float3 a=frac(cell.xyx*float3(.14311,.18779,.10627));
a+=dot(a,a.zxy+21.7);
float variance=frac((a.x+a.z)*a.y)-.5;
float3 h=frac(floor(p*5.).xyx*float3(.1031,.1030,.0973));
h+=dot(h,h.yzx+33.33);
float mote=(frac((h.x+h.y)*h.z)-.5)*(1.-smoothstep(.065,.41,px));
float streak=sin(p.y*9.6+sin(p.x*.13)*.43)*(1.-smoothstep(.055,.36,rate.y));
float ridge=p.y+sin(p.x*.053+p.y*.29)*.48+sin(p.x*.019)*.64;
float grain=(sin(ridge*2.45)+.38*sin(ridge*5.93))*(1.-smoothstep(.13,1.55,px));
float thread=sin(p.x*25.)*cos(p.y*24.)*(1.-smoothstep(.03,.16,px));
float3 c=Tint*(1.+.091*mote+.052*brass*streak+.099*wood*grain+.059*tile*variance+.069*fabric*thread);
float2 grooves=abs(frac(p/60.+.5)-.5)*60.;
float seam=tile*(1.-smoothstep(.028,.15+.6*px,min(grooves.x,grooves.y)))*(1.-smoothstep(.18,1.5,px));
c*=1.-.27*seam;
Rough=clamp(.60+.077*mote-.32*brass-.166*wood-.268*tile+.22*fabric-.278*translucentPanel+.13*seam,.18,.91);
Metal=.76*brass;
NormalOut=normalize(float3(.056*mote+.035*fabric*thread,.025*streak*brass+.043*grain*wood+.048*mote,1.));
Glow=c*(translucentPanel*.64+diffuser*3.31);
return max(c,0.);
""",[('UV',coords,''),('Tint',tint,''),('ClassID',tint,'A')],
        [('Rough',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS),('Metal',kind.CMOT_FLOAT1,prop.MP_METALLIC),
         ('NormalOut',kind.CMOT_FLOAT3,prop.MP_NORMAL),('Glow',kind.CMOT_FLOAT3,prop.MP_EMISSIVE_COLOR)],wire,wiring_error)
    if not lib.connect_material_property(base,'',prop.MP_BASE_COLOR):
        wiring_error('Store surface base')
    rain_layer.coat(m,'M_NRShopSurface',(base,''),(base,'Rough'),(base,'NormalOut'),architecture.expression,wire,wiring_error)
    save(m)
    m=fresh('M_NRWindowGlass')
    m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided',True)
    glass_mode=getattr(unreal,'TranslucencyLightingMode',None)
    if glass_mode and hasattr(glass_mode,'TLM_SURFACE_PER_PIXEL_LIGHTING'):
        m.set_editor_property('translucency_lighting_mode',glass_mode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    # The weather node also supplies Normal. Its inputs must not implicitly
    # sample PixelNormalWS or glass compiles to the default material.
    view=make(m,unreal.MaterialExpressionCameraVectorWS,-820,-300)
    glass_position=make(m,unreal.MaterialExpressionWorldPosition,-820,-435)
    uv=make(m,unreal.MaterialExpressionTextureCoordinate,-820,-145)
    tint=make(m,unreal.MaterialExpressionVertexColor,-820,0)
    pane=architecture.expression(unreal,m,'Clear insulated glass, edge reflection and surface dust',r"""
float2 p=UV;
float edge=1.-smoothstep(.005,.032,min(min(p.x,p.y),min(1.-p.x,1.-p.y)));
float3 h=frac(floor(p*float2(390.,580.)).xyx*float3(.1031,.1030,.0973));
h+=dot(h,h.yzx+33.33);
float dust=(frac((h.x+h.y)*h.z)-.5)*(1.-smoothstep(.001,.006,max(fwidth(p.x),fwidth(p.y))));
float streak=.5+.5*sin(p.x*57.+sin(p.x*163.)*.63+p.y*.87);
float3 paneNormal=cross(ddx(GlassPosition.xyz),ddy(GlassPosition.xyz));
float facing=saturate(abs(dot(paneNormal,ToEye.xyz))*rsqrt(max(dot(paneNormal,paneNormal),1e-10)));
float rim=.042+.958*pow(1.-facing,5.);
OpacityMix=clamp(.096+.49*rim+.062*edge+.021*streak+.026*dust,.087,.69);
Frost=.085+.091*edge+.035*streak+.026*dust;
return Tint*(.67+rim*.45);
""",[('UV',uv,''),('Tint',tint,''),('ToEye',view,''),('GlassPosition',glass_position,'')],
        [('OpacityMix',kind.CMOT_FLOAT1,prop.MP_OPACITY),('Frost',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS)],wire,wiring_error)
    if not lib.connect_material_property(pane,'',prop.MP_BASE_COLOR):
        wiring_error('Shop window glass base')
    rain_layer.coat(m,'M_NRWindowGlass',(pane,''),(pane,'Frost'),None,architecture.expression,wire,wiring_error,.48)
    save(m)
    m=fresh('M_NRMirror')
    m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    sample=make(m,unreal.MaterialExpressionTextureSampleParameter2D,-630,-150)
    sample.set_editor_property('parameter_name','RearView')
    sample.set_editor_property('texture',white)
    if not lib.connect_material_property(sample,'',prop.MP_EMISSIVE_COLOR):
        wiring_error('Rear view feed')
    save(m)


rain_layer.create(ROOT)
rain_layer.rain(ROOT,wire,wiring_error,architecture.expression,DEFER_COMPILE)
white=texture('T_White',lambda x,y:(255,255,255),4)
windows=texture('T_Facade',facade,256)
asphalt_tex=texture('T_Asphalt',asphalt,128)
def traffic_atlas(sheet, extension):
    # The supplied sheets stay intact. Only UV windows of individual signs are drawn.
    name='T_NRJapan'+sheet
    task=unreal.AssetImportTask()
    task.filename=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'TrafficSigns', name+extension)
    task.destination_path=ROOT
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.save=True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex=unreal.EditorAssetLibrary.load_asset(ROOT+'/'+name)
    if not tex:
        raise RuntimeError('Traffic sign atlas import failed: '+name)
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    material('M_NRJapan'+sheet,tex,1.,.39,metallic=.025,specular=.38)

mineral=road_material()
traffic_atlas('Signs','.jpg')
traffic_atlas('Guides','.png')
material('M_Surface',white,0.0,0.88)
material('M_NREnamel',white,0.,.38,(.6,.6,.6),.06,.42)
material('M_NRSignal',white,0.,.25,(.3,.3,.3),.04,.49)
material('M_NRTransitGlass',white,0.0,.13,(.082,.265,.291),.03,.62)
vehicle_finishes(white)
material('M_NRPortrait',white,0.0,.61,(.36,.28,.24),0.,.37)
material('M_NRLiving',white,1.0,.58,tint=True)
for studio in ['M_NRStudio','M_NRStudioWire','M_NRStudioGlass']:
    material(studio,white,1.,.58,tint=True)
material('M_Water',white,0.0,.17,(.018,.076,.094),0.0,.31)
material('M_Facade',windows,1.0,0.65,tint=True)
material('M_WindowDetail',white,0.0,0.22,(.035,.075,.095),.15,.5)
material('M_DoorDetail',white,0.0,0.65,(.12,.075,.045),0.0,.3)
material('M_Road',asphalt_tex,1.0,.91,specular=.23)
architecture.create_materials(unreal,ROOT,texture,mineral,wire,wiring_error,DEFER_COMPILE)
for name,color,rough,spec in [('M_Marking',(.9,.9,.88),.72,.3),('M_Walk',(.33,.32,.30),.86,.28),('M_Bark',(.14,.075,.035),.94,.2),('M_Leaf',(.075,.22,.048),.78,.28),('M_Grass',(.12,.29,.052),.88,.24)]:
    material(name,white,0.0,rough,color,0.0,spec)
def walk_concrete(x,y):
    j=(y//24)%2
    u=(x+j*24)%48;v=y%24
    noise=((x*83+y*101+x*y*19)%13)-6
    if u<2 or v<2:return (74+noise,70+noise,65+noise)
    base=150+noise+((x//48*7+y//24*17)%17)-8
    return (base,min(255,base+2),max(0,base-5))
street=texture('T_NRWalkSurface',walk_concrete,192)
material('M_NRWalkSurface',street,1.,.88,specular=.19)
material('M_NRPolyhouse',white,0.,.41,(.52,.60,.57),0.,.41)
def pv_surface(x,y):
    # Shared visual convention; true locations follow the source map.
    edge=min(x,y,127-x,127-y)
    if edge<=2:return (102,110,116)
    if edge<=4:return (22,28,38)
    cellx=(x-5)%20;celly=(y-5)%15
    if cellx==0 or celly==0:return (45,52,63)
    if x in (28,63,99):return (55,63,73)
    grain=(x*97+y*53+x*y*7)%6
    return (22+grain,32+grain,48+grain)
pv=texture('T_NRSolarSurface',pv_surface,128)
material('M_NRSolarGlass',pv,1.,.36,metallic=.05,specular=.38)
# Predeclare usage so Cook does not select the gray default at first instance.
for foliage_material in ('M_NRPolyhouse',):
    m=unreal.EditorAssetLibrary.load_asset(ROOT+'/'+foliage_material)
    if not m:raise RuntimeError('Missing foliage material '+foliage_material)
    m.set_editor_property('used_with_instanced_static_meshes',True)
    if not unreal.EditorAssetLibrary.save_loaded_asset(m,False):raise RuntimeError('Foliage material usage save: '+foliage_material)
# Vehicle imports run in a separate editor process (native ensures cannot be caught by Python).
print('NIGHTRELAY_GENERATED_MATERIALS_OK')

marker = os.environ.get('NIGHTRELAY_MATERIAL_MARKER')
if marker:
    with open(marker, 'w', encoding='utf-8') as f:
        f.write('deferred-to-cook' if DEFER_COMPILE else 'rendering-enabled')
