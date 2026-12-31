"""Shared weather layer for Night Relay's deferred and forward-lit finishes.

The source finish still controls metalness, albedo, normal detail and emission.
Rain changes physical material inputs. The renderer provides sky, local lamps,
screen traces and angle-dependent Fresnel, including at night.
"""
import unreal as ue

KEYS=('NRWetFilm','NRRainRate','NRRoofX','NRRoofY','NRRoofZ','NRRoofRadius')+tuple('NRCanopy'+str(i) for i in range(11))
_collection=None
def create(root):
    global _collection
    tools=ue.AssetToolsHelpers.get_asset_tools()
    _collection=tools.create_asset('MPC_NRWeather',root,ue.MaterialParameterCollection,ue.MaterialParameterCollectionFactoryNew())
    if not _collection:raise RuntimeError('Cannot create surface weather parameters')
    rows=[]
    for name in KEYS:
        if hasattr(ue,'CollectionScalarParameter'):
            value=ue.CollectionScalarParameter()
            value.set_editor_property('parameter_name',name)
            value.set_editor_property('default_value',0.0)
        else:
            value=dict(parameter_name=name,default_value=0.0)
        rows.append(value)
    _collection.set_editor_property('scalar_parameters',rows)
    if not ue.EditorAssetLibrary.save_loaded_asset(_collection,False): raise RuntimeError('Weather data could not be saved')
    return _collection

CODE=r"""
// The dry branch is uniform across the draw. Keep the original finish
// intact, including very smooth glass, at zero water film.
if(NRWetFilm<.0001 && NRRainRate<.0001){
    WetNormal=DryNormal.xyz;
    WetRough=DryRough;
    WetSpec=DrySpec;
    return DryColor.rgb;
}
float3 p=SurfaceWorld.xyz;
float3 n0=normalize(DryNormal.xyz+float3(0,0,.00001));
float3 dx=ddx(p);
float3 dy=ddy(p);
float3 worldN=normalize(cross(dx,dy)+float3(0,0,.00001));
float slope=abs(worldN.z);
float flat=smoothstep(.85,.998,slope);
float2 q=p.xy*.01;
// A camera-relative window onto a world-locked, 2.5 m shelter lattice.
// Each row packs eleven 2-bit heights into an exactly representable float.
// Filter the four surrounding samples instead of sliding a circular dry
// spot along with the camera. Heights keep the top of a bridge wet.
float2 u=(p.xy-float2(NRRoofX,NRRoofY))/250.+5.;
float sheltered=0.;
float rmax=max(abs(u.x-5.),abs(u.y-5.));
if(rmax<5. && NRRoofRadius>.5){
    float row[11]={NRCanopy0,NRCanopy1,NRCanopy2,NRCanopy3,NRCanopy4,NRCanopy5,NRCanopy6,NRCanopy7,NRCanopy8,NRCanopy9,NRCanopy10};
    int2 cell0=clamp(int2(floor(u)),int2(0,0),int2(9,9));
    uint a0=(uint)row[cell0.y]>>(2*cell0.x);
    uint a1=(uint)row[cell0.y+1]>>(2*cell0.x);
    float4 band=float4(a0&3u,(a0>>2u)&3u,a1&3u,(a1>>2u)&3u);
    float4 ceilZ=NRRoofZ+float4(1.,1.,1.,1.)*105.+175.*step(1.5,band)+415.*step(2.5,band);
    float4 mask=step(.5,band)*(1.-smoothstep(ceilZ-53.,ceilZ+9.,p.zzzz));
    float2 f=smoothstep(.08,.92,frac(u));
    sheltered=lerp(lerp(mask.x,mask.y,f.x),lerp(mask.z,mask.w,f.x),f.y)*(1.-smoothstep(4.4,5.,rmax));
}
float wet=saturate(NRWetFilm)*(1.-sheltered)*EXPOSURE;
float rain=saturate(NRRainRate)*(1.-sheltered)*EXPOSURE;
float grain=saturate(DryRough);
float fade=1.-smoothstep(.24,2.2,max(length(dx),length(dy))*.01);
if(max(wet,rain)<.0001){
    WetNormal=n0; WetRough=DryRough; WetSpec=DrySpec; return DryColor.rgb;
}
float level=wet*(.37+.63*slope);
float2 flow=q+float2(.24,-.42)*sin(dot(q,float2(.81,.63))*.56);
float2 puddleUV=flow*float2(.49,.69);
float2 t=frac(puddleUV);t=t*t*(3.-2.*t);
float2 cell=floor(puddleUV);
float4 h=cell.x+cell.y*167.+float4(0.,1.,167.,168.);
h=frac(h*.1031);h*=h+33.33;h=frac(h*(h+1.75));
float variation=lerp(lerp(h.x,h.y,t.x),lerp(h.z,h.w,t.x),t.y);
float wave=sin(4.12*q.x+2.9*q.y)*sin(3.16*q.y-.75*q.x);
float fill=smoothstep(.36,.58,wet*.83+(.44-variation)*.54+wave*.043*fade);
float pool=flat*POND*fill*saturate(wet*1.7);
float porous=smoothstep(.32,.92,grain);
float gloss=saturate(level*(.78+.19*variation)+pool*.64);
WetRough=lerp(max(.039,grain),min(grain,.142+.14*porous+.025*variation),gloss);
WetRough=clamp(lerp(WetRough,.058+.046*variation+.024*rain,pool),.034,1.);
WetSpec=lerp(DrySpec,.32+.055*flat,saturate(gloss+pool*.55));
float2 change=0.;
if(rain>.01 && fade>.01) {
    float2 g=(q+float2(0.,p.z*.01)*(1.-flat))*4.;
    float2 j=floor(g);
    float seed=frac(52.982*frac(dot(j,float2(.06711056,.00583715))));
    float2 a=frac(g)-.5+(float2(frac(seed*75.),frac(seed*31.))-.5)*.34;
    float r=length(a);
    float life=frac(Clock*.93+seed*6.8);
    float crest=r-life*.42;
    float ring=cos(crest*87.)*exp2(-abs(crest)*36.)*(1.-life)*step(seed, .24+.56*rain);
    float2 drip=float2(sin(p.x*.32+p.y*.27),sin(p.z*.12+Clock*8.));
    float nearMask=1.-smoothstep(.025,.16,max(length(dx),length(dy))*.01);
    change=(a/max(r,.021)*ring*(.025+pool*.135)+drip*(1.-flat)*.016)*rain*nearMask;
}
float2 micro=n0.xy*(1.-.86*pool)+change;
WetNormal=normalize(float3(micro,max(.07,n0.z)));
// Subpixel roughness keeps streetlamps from sparkling on remote wet asphalt.
float footprint=max(length(dx),length(dy))*.01;
float unresolved=wet*smoothstep(.045,.44,footprint)*saturate(.47*porous+.39*pool);
WetRough=min(1.,sqrt(WetRough*WetRough+.038*unresolved));
return max(0.,DryColor.rgb*(1.-porous*(.18*level+.17*pool)));
"""
def coat(m,name,base,rough,normal,expression,wire,error,spec=.41):
    # Arguments are (expression, output) or a constant. All original
    # material-property bindings except the four below remain untouched.
    lib=ue.MaterialEditingLibrary
    make=lib.create_material_expression
    prop=ue.MaterialProperty
    kind=ue.CustomMaterialOutputType
    def value(arg,y):
        if isinstance(arg,(int,float)):
            node=make(m,ue.MaterialExpressionConstant,40,y)
            node.set_editor_property('r',float(arg));return node,''
        if arg is None:
            node=make(m,ue.MaterialExpressionConstant3Vector,40,y)
            node.set_editor_property('constant',ue.LinearColor(0.,0.,1.,1.));return node,''
        return arg
    pins=[('DryColor',*base),('DryRough',*value(rough,85)),('DryNormal',*value(normal,229)),('DrySpec',*value(spec,319)),
          ('SurfaceWorld',make(m,ue.MaterialExpressionWorldPosition,40,520),''),
          ('Clock',make(m,ue.MaterialExpressionTime,40,613),'')]
    for i,key in enumerate(KEYS):
        p=make(m,ue.MaterialExpressionCollectionParameter,40,716+103*i)
        p.set_editor_property('collection',_collection)
        p.set_editor_property('parameter_name',key)
        pins.append((key,p,''))
    pond=1. if name in ('M_NRAsphalt','M_Road','M_NRWalkSurface','M_Walk','M_Marking','M_NRStreetKit') else .56 if name in ('M_Surface','M_NRRoof') else .0
    exposure={'M_NRUnderstory':.84,'M_NRLiving':.65,'M_NRPortrait':.63,'M_NRShopSurface':.05,'M_NRWindowGlass':.77}.get(name,1.)
    wet=expression(ue,m,'Rain film • '+name,CODE.replace('POND',str(pond)).replace('EXPOSURE',str(exposure)),
        pins,[('WetNormal',kind.CMOT_FLOAT3,prop.MP_NORMAL),('WetRough',kind.CMOT_FLOAT1,prop.MP_ROUGHNESS),
              ('WetSpec',kind.CMOT_FLOAT1,prop.MP_SPECULAR)],wire,error,460,100)
    if not lib.connect_material_property(wet,'',prop.MP_BASE_COLOR):error('Weather albedo '+name)

def rain(root,wire,error,expression,defer):
    mat=ue.AssetToolsHelpers.get_asset_tools().create_asset('M_NRRain',root,ue.Material,ue.MaterialFactoryNew())
    mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
    lib=ue.MaterialEditingLibrary
    tex=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-720,-63)
    tint=lib.create_material_expression(mat,ue.MaterialExpressionVertexColor,-720,96)
    water=expression(ue,mat,'Shutter streak',r"""
float2 q=UV-.5;
float f=saturate(1.-abs(q.x)*2.);
Opacity=Strength*f*f*(1.-smoothstep(.16,.50,abs(q.y)));
return Dye;
""",[('UV',tex,''),('Dye',tint,''),('Strength',tint,'A')],
        [('Opacity',ue.CustomMaterialOutputType.CMOT_FLOAT1,ue.MaterialProperty.MP_OPACITY)],wire,error)
    if not lib.connect_material_property(water,'',ue.MaterialProperty.MP_EMISSIVE_COLOR):error('Rain luminance')
    if not defer:lib.recompile_material(mat)
    if not ue.EditorAssetLibrary.save_loaded_asset(mat,False):raise RuntimeError('Rain surface')
