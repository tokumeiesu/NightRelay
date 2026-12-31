"""Run the actual asset generator against strict mock editor pin APIs (no UE binary)."""
import os
import pathlib
import runpy
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

SCRIPT=pathlib.Path(__file__).resolve().parents[2]/'game/BuildAssets/generate.py'

class Node:
    def __init__(self,kind): self.kind=kind; self.props={}; self.links={}; self.outputs={}
    def set_editor_property(self,k,v): self.props[k]=v

class GraphTests(unittest.TestCase):
    def generate(self,localized=False,old=False,broken=False,first_only=False):
        u=types.ModuleType('unreal'); assets={}; events=[]
        for name in ['Material','MaterialFactoryNew','MaterialExpressionTextureSampleParameter2D','MaterialExpressionVertexColor','MaterialExpressionScalarParameter','MaterialExpressionLinearInterpolate','MaterialExpressionMultiply','MaterialExpressionConstant3Vector','MaterialExpressionConstant','MaterialExpressionIf']:
            setattr(u,name,type(name,(),{}))
        for name in ['MaterialExpressionCustom','MaterialExpressionTextureObject','MaterialExpressionTextureCoordinate']:
            setattr(u,name,type(name,(),{}))
        u.CustomInput=lambda:Node('CustomInput')
        u.CustomOutput=lambda:Node('CustomOutput')
        u.BlendMode=types.SimpleNamespace(BLEND_OPAQUE='opaque')
        u.CustomMaterialOutputType=types.SimpleNamespace(CMOT_FLOAT1='scalar',CMOT_FLOAT3='vector')
        u.TextureCompressionSettings=types.SimpleNamespace(TC_MASKS='masks')
        u.MaterialSamplerType=types.SimpleNamespace(SAMPLERTYPE_MASKS='samplerMasks')
        class Tools:
            def import_asset_tasks(self,tasks):
                for t in tasks:
                    assert pathlib.Path(t.filename).read_bytes().startswith(b'\x89PNG'); assets[t.destination_name]=Node('texture')
            def create_asset(self,name,*args):
                n=Node('material');n.nodes=[];assets[name]=n;return n
        tools=Tools();u.AssetToolsHelpers=types.SimpleNamespace(get_asset_tools=lambda:tools)
        u.AssetImportTask=types.SimpleNamespace;u.LinearColor=lambda *v:v
        u.EditorAssetLibrary=types.SimpleNamespace(load_asset=lambda p:assets.get(p.split('/')[-1]),save_loaded_asset=lambda *a:True)
        u.MaterialProperty=types.SimpleNamespace(**{n:n for n in ['MP_BASE_COLOR','MP_EMISSIVE_COLOR','MP_ROUGHNESS','MP_METALLIC','MP_SPECULAR','MP_NORMAL']})
        def inputs(n):
            names=(['A','B','Alpha'] if n.kind.endswith('LinearInterpolate') else
                [i.props['input_name'] for i in n.props['inputs']] if n.kind.endswith('Custom') else
                ['A','B','A > B','A == B','A < B'] if n.kind.endswith('ExpressionIf') else ['A','B'])
            return (['入力甲','入力乙','係数','等しい','小さい'][:len(names)] if localized else names) if not broken else ['A']
        def connect(src,out,dst,pin):
            if out!='' and not (out=='A' and src.kind.endswith('TextureSampleParameter2D')):return False
            ns=inputs(dst)
            if pin=='':pin=ns[0]
            elif first_only and pin==ns[0]:return False
            if pin not in ns:return False
            dst.links[ns.index(pin)]=src;dst.outputs[ns.index(pin)]=out;events.append((dst.kind,pin));return True
        def create(m,cls,*pos):
            n=Node(cls.__name__);m.nodes.append(n);return n
        def prop(src,out,p):
            if out and out not in [i.props['output_name'] for i in src.props.get('additional_outputs',[])]:return False
            # All output links belong to one material graph.
            m=next(m for m in assets.values() if m.kind=='material' and src in m.nodes)
            m.links[p]=src;m.outputs[p]=out;return True
        l=types.SimpleNamespace(create_material_expression=create,connect_material_expressions=connect,connect_material_property=prop,recompile_material=lambda m:None)
        if not old:l.get_material_expression_input_names=inputs
        u.MaterialEditingLibrary=l;u.log=lambda *a:None;u.log_warning=lambda *a:None
        with tempfile.TemporaryDirectory() as td,patch.dict(sys.modules,{'unreal':u}),patch.dict(os.environ,{'NIGHTRELAY_MATERIAL_GRAPH_ERROR':td+'/err','NIGHTRELAY_MATERIAL_MARKER':td+'/ok','NIGHTRELAY_DEFER_MATERIAL_COMPILE':'0'}):
            if broken:
                with self.assertRaisesRegex(RuntimeError,'Unexpected material inputs'):runpy.run_path(str(SCRIPT))
                self.assertTrue(pathlib.Path(td+'/err').exists());self.assertFalse(pathlib.Path(td+'/ok').exists());return
            runpy.run_path(str(SCRIPT));self.assertEqual(pathlib.Path(td+'/ok').read_text(),'rendering-enabled')
        self.assertEqual(len(assets),16)
        self.assertEqual(assets['M_Surface'].props['blend_mode'],'opaque')
        kept=assets['M_Surface'].links['MP_EMISSIVE_COLOR']
        diffuse=assets['M_Surface'].links['MP_BASE_COLOR']
        surface,black,alpha=[diffuse.links[i] for i in range(3)]
        self.assertIs(kept.links[0],black);self.assertIs(kept.links[1],surface.links[1]);self.assertIs(kept.links[2],alpha)
        self.assertIs(alpha.links[1],surface.links[2])
        self.assertEqual(alpha.links[0].props,{'parameter_name':'PhotoColorSupport','default_value':0.0})
        self.assertEqual([surface.links[i].kind for i in range(3)],['MaterialExpressionVertexColor','MaterialExpressionTextureSampleParameter2D','MaterialExpressionMultiply'])
        self.assertEqual(surface.links[1].props['parameter_name'],'Photo')
        allowed=surface.links[2]
        self.assertEqual(allowed.links[0].props['parameter_name'],'PhotoWeight')
        selected=allowed.links[1]
        self.assertEqual(selected.links[2].props,{'parameter_name':'PhotoMaskWeight','default_value':0.0})
        valid=selected.links[1]
        self.assertEqual(valid.outputs[0],'A')
        self.assertIs(valid.links[0],surface.links[1])
        self.assertEqual(valid.links[1].props['r'],.9984)
        self.assertEqual([valid.links[i].props['r'] for i in (2,3,4)],[1.,0.,0.])
        def factor(node,texture_alpha,params):
            if node.kind.endswith('TextureSampleParameter2D'):return texture_alpha
            if node.kind.endswith('Constant'):return node.props['r']
            if node.kind.endswith('ScalarParameter'):return params[node.props['parameter_name']]
            if node.kind.endswith('Multiply'):return factor(node.links[0],texture_alpha,params)*factor(node.links[1],texture_alpha,params)
            if node.kind.endswith('LinearInterpolate'):
                a,b,t=[factor(node.links[i],texture_alpha,params) for i in range(3)];return a*(1-t)+b*t
            a,b=[factor(node.links[i],texture_alpha,params) for i in range(2)]
            return factor(node.links[2 if a>b else 3 if a==b else 4],texture_alpha,params)
        self.assertEqual(factor(allowed,0,{'PhotoWeight':1.,'PhotoMaskWeight':0.}),1.)
        self.assertEqual(factor(allowed,0,{'PhotoWeight':1.,'PhotoMaskWeight':1.}),0.)
        self.assertEqual(factor(allowed,.997,{'PhotoWeight':1.,'PhotoMaskWeight':1.}),0.)
        self.assertEqual(factor(allowed,1,{'PhotoWeight':1.,'PhotoMaskWeight':1.}),1.)
        rough=assets['M_Surface'].links['MP_ROUGHNESS']
        self.assertEqual(rough.kind,'MaterialExpressionScalarParameter')
        self.assertEqual(rough.props,{'parameter_name':'RPCSurfaceRoughness','default_value':.88})
        facade=assets['M_Facade'].links['MP_BASE_COLOR'];self.assertEqual(facade.links[0].kind,'MaterialExpressionLinearInterpolate');self.assertEqual(facade.links[1].kind,'MaterialExpressionVertexColor')
        self.assertEqual(len(events),32)
        self.assertIs(assets['M_Road'].links['MP_BASE_COLOR'].links[1].props['texture'],assets['T_Asphalt'])
        asphalt=assets['M_NRAsphalt']
        self.assertEqual(asphalt.outputs,{'MP_BASE_COLOR':'','MP_ROUGHNESS':'RoadRoughness','MP_NORMAL':'RoadNormal'})
        shader=asphalt.links['MP_BASE_COLOR']
        self.assertEqual(shader.props['output_type'],'vector')
        self.assertEqual([i.props['input_name'] for i in shader.props['inputs']],['RoadMeters','RoadData','StoneMap'])
        self.assertEqual([shader.links[i].kind for i in range(3)],['MaterialExpressionTextureCoordinate','MaterialExpressionVertexColor','MaterialExpressionTextureObject'])
        self.assertEqual([o.props['output_type'] for o in shader.props['additional_outputs']],['scalar','vector'])
        self.assertEqual(shader.links[2].props,{'texture':assets['T_NRAggregate'],'sampler_type':'samplerMasks'})
        self.assertEqual(assets['T_NRAggregate'].props,{'compression_settings':'masks','srgb':False})
        for name in assets:
            if name.startswith('M_') and name not in ('M_Surface','M_Facade','M_Road','M_NRAsphalt'):
                self.assertEqual(assets[name].links['MP_BASE_COLOR'].kind,'MaterialExpressionConstant3Vector');self.assertEqual(len(assets[name].nodes),4)
    def test_english(self):self.generate()
    def test_localized(self):self.generate(localized=True)
    def test_old_api(self):self.generate(old=True)
    def test_first_input_selector(self):self.generate(first_only=True)
    def test_wrong_shape_fails_closed(self):self.generate(broken=True)

if __name__=='__main__':unittest.main()
