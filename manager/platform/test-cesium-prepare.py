import os
import pathlib
import tempfile
import unittest
from unittest.mock import patch
import cesium_prepare as cp
import cesium_source as src

class Preparation(unittest.TestCase):
    def test_release_error_still_builds_source(self):
        with tempfile.TemporaryDirectory() as td, patch.dict(os.environ, {'NIGHTRELAY_DISABLE_CESIUM_SOURCE':'0'}):
            p=pathlib.Path(td); native=p/'native.log'; native.write_text('native error detail')
            def release(*a): raise OSError('GitHub unavailable')
            def source(*a): return {'status':'source-build-failed','note':'CMake failed','log':str(native)}
            r=cp.prepare(p/'engine',p/'cache',p/'Logs/setup.log',release,source)
            self.assertEqual(r['status'],'blocked'); self.assertEqual(len(r['attempts']),2)
            log=(p/'Logs/setup.log').read_text(); self.assertIn('GitHub unavailable',log); self.assertIn('native error detail',log)
    def test_success_and_disabled(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)
            no=lambda *a:{'status':'no-matching-release'}
            yes=lambda *a:{'status':'source-installed'}
            with patch.dict(os.environ,{'NIGHTRELAY_DISABLE_CESIUM_SOURCE':'0'}):
                self.assertEqual(cp.prepare(p,p,p/'log',no,yes)['method'],'source')
                self.assertEqual(cp.prepare(p,p,p/'log',lambda *a:{'status':'installed'},lambda *a:self.fail('unexpected'))['method'],'binary-or-existing')
            with patch.dict(os.environ,{'NIGHTRELAY_DISABLE_CESIUM_SOURCE':'1'}):
                self.assertEqual(cp.prepare(p,p,p/'log',no,lambda *a:self.fail('unexpected'))['status'],'blocked')
    def test_toolchain_selection(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td); sdk=p/'Engine/Config/Windows/Windows_SDK.json'; sdk.parent.mkdir(parents=True)
            sdk.write_text('{"PreferredVisualCppVersions":["14.44.0-14.44.99999","14.38.0-14.38.99999"]}')
            exe=p/'VS/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64/cl.exe'; exe.parent.mkdir(parents=True); exe.write_bytes(b'fixture'); (exe.parent/'link.exe').write_bytes(b'fixture')
            self.assertEqual(src.preferred_toolset(p,p/'VS'),'14.44')
            args=src.source_commands('git','cmake','ninja',src.select_compiler(p,p/'VS'),p,p/'src',p/'pkg')[1][1]
            self.assertIn('Ninja',args);self.assertNotIn('-T',args);self.assertIn('-DUNREAL_ENGINE_ROOT:PATH='+p.as_posix(),args)
            exe.unlink(); self.assertIsNone(src.preferred_toolset(p,p/'VS'))
    def test_insiders_discovery_and_metadata_fallback(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td); engine=p/'UE'; sdk=engine/'Engine/Config/Windows/Windows_SDK.json'; sdk.parent.mkdir(parents=True)
            sdk.write_text('{"PreferredVisualCppVersions":["14.44.0-14.44.99999"]}')
            def instance(name,version,toolset,valid=True):
                d=p/name; bin=d/'VC/Tools/MSVC'/toolset/'bin/Hostx64/x64'; bin.mkdir(parents=True)
                (bin/'cl.exe').write_bytes(b'fixture')
                if valid: (bin/'link.exe').write_bytes(b'fixture')
                env=d/'VC/Auxiliary/Build'; env.mkdir(parents=True); (env/'vcvars64.bat').write_text('fixture')
                return {'installationPath':str(d),'installationVersion':version,'isPrerelease':name=='Insiders'}
            stable=instance('Stable','18.1.0.0','14.50.12345')
            insiders=instance('Insiders','18.2.0.0','14.44.35207')
            broken=instance('Broken','18.3.0.0','14.44.35208',False)
            import json
            calls=[]
            def query(args,**kw):
                calls.append(args); self.assertIn('-prerelease',args); self.assertIn('-all',args)
                return json.dumps([] if '-requires' in args else [stable,insiders,broken])
            inst,generator=src.discover_vs(p/'vswhere.exe',engine,p/'log',query)
            self.assertEqual(inst,p/'Insiders'); self.assertEqual(generator,'Visual Studio 18 2026'); self.assertEqual(len(calls),2)
            args=src.source_commands('git','cmake','ninja',src.select_compiler(engine,inst),engine,p/'src',p/'pkg')[1][1]
            self.assertIn('Ninja',args);self.assertFalse(any('v143' in str(a) for a in args));self.assertTrue(any('14.44.35207' in str(a) for a in args))
            self.assertIn('Insiders',(p/'log').read_text())
            with self.assertRaisesRegex(RuntimeError,'No usable Visual Studio'):
                src.discover_vs(p/'vswhere.exe',engine,p/'log',lambda *a,**kw:json.dumps([broken]))
    def test_cmake_generator_capability(self):
        import json
        def query(args,**kw):
            self.assertEqual(args[1:],['-E','capabilities'])
            return json.dumps({'generators':[{'name':'Visual Studio 17 2022'}]})
        self.assertFalse(src.cmake_supports('cmake','Visual Studio 18 2026',query))
        self.assertTrue(src.cmake_supports('cmake','Visual Studio 17 2022',query))
        self.assertFalse(src.cmake_supports('cmake','Visual Studio 18 2026',lambda *a,**kw:'invalid'))
if __name__=='__main__': unittest.main()
