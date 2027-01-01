import pathlib
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace
import cesium_toolchain as tc
import cesium_source as src

class Toolchain(unittest.TestCase):
    def fixture(self,p):
        compiler=p/'VS/VC/Tools/MSVC/14.44.35207'
        bin=compiler/'bin/Hostx64/x64';bin.mkdir(parents=True)
        for name in ('cl.exe','link.exe'):(bin/name).write_bytes(b'x')
        return compiler, {'PATH':str(bin),'VCTOOLSVERSION':compiler.name,'INCLUDE':'inc','LIB':'lib','WINDOWSSDKDIR':'sdk','WINDOWSSDKVERSION':'10.0.26100.0\\','VSCMD_ARG_TGT_ARCH':'x64'}
    def test_env_parsing_and_mismatch(self):
        with tempfile.TemporaryDirectory() as d:
            c,e=self.fixture(pathlib.Path(d)); finder=lambda name,path: str(c/'bin/Hostx64/x64'/name)
            text='\n'.join(k.lower()+'='+v for k,v in e.items())+'\n=C:=C:\\foo\nOTHER=a=b'
            self.assertEqual(tc.parse_environment(text)['OTHER'],'a=b');self.assertEqual(tc.validate_environment(e,c,finder),e)
            for bad in ({'VCTOOLSVERSION':'14.52.37025'},{'LIB':''},{'VSCMD_ARG_TGT_ARCH':'arm64'}):
                with self.assertRaises(RuntimeError):tc.validate_environment({**e,**bad},c,finder)
            with self.assertRaises(RuntimeError):tc.validate_environment(e,c,lambda *a,**k:'bad.exe')
    def test_vcvars_full_then_prefix(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);c,e=self.fixture(p);bat=p/'VS/VC/Auxiliary/Build/vcvarsall.bat';bat.parent.mkdir(parents=True);bat.touch();calls=[]
            def execute(cmd,**kw):
                calls.append(cmd)
                return SimpleNamespace(returncode=1 if len(calls)==1 else 0,stdout='\r\n'.join(k+'='+v for k,v in e.items()).encode('utf-16-le'),stderr=b'')
            with patch.object(tc,'validate_environment',side_effect=lambda env,compiler:tc.parse_environment('\n'.join(k+'='+v for k,v in env.items()))):
                got=tc.developer_environment(p/'VS',c,p/'log',execute)
            self.assertEqual(got,e);self.assertIn('-vcvars_ver=14.44.35207',calls[0]);self.assertIn('-vcvars_ver=14.44 ',calls[1]);self.assertIn('&& set',calls[1])
    def test_ninja_and_engine_root(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);c,e=self.fixture(p)
            args=list(map(str,tc.configure_args('cmake','ninja',c,p/'extern',p/'build',p/'UE')))
            self.assertIn('Ninja',args);self.assertNotIn('-T',args);self.assertNotIn('-A',args);self.assertIn('-DUNREAL_ENGINE_ROOT:PATH='+str(p/'UE'),args);self.assertIn('-DVCPKG_TRIPLET=x64-windows-unreal',args)
            self.assertTrue(any('14.44.35207' in a for a in args))
    def test_cache_identity_and_scope(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);c,e=self.fixture(p);engine=p/'UE';b=engine/'Engine/Build';b.mkdir(parents=True);(b/'Build.version').write_text('{}')
            a=tc.dependency_environment({**e,'CI':'1','VCPKG_ROOT':'other','CMAKE_GENERATOR':'old'},p/'cache',engine,c,p/'VS')
            other=tc.dependency_environment({**e,'WINDOWSSDKVERSION':'10.0.22621.0'},p/'cache',engine,c,p/'VS')
            self.assertNotIn('CI',a);self.assertNotIn('VCPKG_ROOT',a);self.assertNotIn('CMAKE_GENERATOR',a);self.assertEqual(a['VCPKG_PLATFORM_TOOLSET_VERSION'],'14.44');self.assertNotEqual(a['EZVCPKG_BASEDIR'],other['EZVCPKG_BASEDIR']);self.assertEqual(a['VCPKG_DOWNLOADS'],other['VCPKG_DOWNLOADS'])
    def test_short_cache_isolation_and_path_budget(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            a=tc.short_cache_root(p/'one',local=str(p/'local'))
            b=tc.short_cache_root(p/'two',local=str(p/'local'))
            self.assertNotEqual(a,b);self.assertTrue(a.is_dir())
            self.assertEqual(tc.short_cache_root(p/'one',local=str(p/'local')),a)
            tail=r'56bb2411609227288b70117ead2c47585ba07713\buildtrees\abseil\x64-windows-unreal-dbg\absl\container\CMakeFiles\hashtablez_sampler_force_weak_definition.dir\internal\hashtablez_sampler_force_weak_definition.cc.obj'
            old=pathlib.PureWindowsPath(r'C:\Users\syumi\Documents\NightRelay\Data\BuildCache\Cesium\dep-27394c335bce\ez')/tail
            new=pathlib.PureWindowsPath(r'R:\e\27394c335bce')/tail
            self.assertGreater(len(str(old)),260);self.assertLess(len(str(new)),240)

    def test_ubt_version_guard(self):
        c=pathlib.Path('14.44.35207');self.assertEqual(tc.verify_ubt_compiler('Using Visual Studio 14.44.35230 toolchain (path)',c),['14.44.35230'])
        with self.assertRaises(RuntimeError):tc.verify_ubt_compiler('Using Visual Studio 14.52.37025 toolchain (path)',c)
    def test_probe_commands(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);c,e=self.fixture(p);calls=[]
            tc.probe('cmake','ninja',c,p,p/'log',lambda args,cwd,log,phase:calls.append((args,phase)))
            self.assertEqual(len(calls),3);self.assertTrue((p/'probe/main.cpp').is_file());self.assertIn('link probe',calls[1][1]);self.assertEqual(calls[2][0][0],p/'pbuild/nrprobe.exe')

if __name__=='__main__':unittest.main()
