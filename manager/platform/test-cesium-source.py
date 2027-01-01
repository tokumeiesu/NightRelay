import json
import pathlib
import tempfile
import unittest
from unittest.mock import patch
import cesium_source as src

class SourceBuild(unittest.TestCase):
    def setUp(self):
        mocks=[patch.object(src,'select_compiler',return_value=pathlib.Path('14.44.35207')),patch.object(src.tc,'find_ninja',return_value='ninja'),patch.object(src.tc,'developer_environment',return_value={'PATH':'fixture'}),patch.object(src.tc,'dependency_environment',side_effect=lambda env,*a:env),patch.object(src.tc,'probe')]
        for m in mocks:
            m.start(); self.addCleanup(m.stop)

    def fixture(self, root):
        engine=root/'UE'; build=engine/'Engine/Build'; build.mkdir(parents=True)
        (build/'Build.version').write_text(json.dumps({'MajorVersion':5,'MinorVersion':9,'PatchVersion':0}))
        return engine,root/'cache'

    def mock_commands(self, args, cwd, log, phase):
        args=list(map(str,args)); self.phases.append(phase)
        if 'clone' in args:
            checkout=pathlib.Path(args[-1]); checkout.mkdir(); (checkout/'CHANGES.md').write_text('Fixed compile errors against Unreal Engine 5.9')
            (checkout/'extern').mkdir();(checkout/'Source/ThirdParty').mkdir(parents=True)
            (checkout/'Source/ThirdParty/native.lib').write_bytes(b'fixture')
            (checkout/'CesiumForUnreal.uplugin').write_text('{}')
        elif 'BuildPlugin' in args:
            source=pathlib.Path(next(x.split('=',1)[1] for x in args if x.startswith('-Plugin=')))
            self.assertTrue(source.is_file());self.assertFalse((source.parent/'extern').exists())
            package=pathlib.Path(next(x.split('=',1)[1] for x in args if x.startswith('-Package=')))
            self.package(package,'5.9.0')

    def package(self,p,version):
        (p/'Binaries/Win64').mkdir(parents=True);(p/'Source/CesiumRuntime/Public').mkdir(parents=True)
        (p/'Binaries/Win64/UnrealEditor-CesiumRuntime.dll').write_bytes(b'mock')
        (p/'Source/CesiumRuntime/Public/Cesium3DTileset.h').write_text('mock')
        (p/'CesiumForUnreal.uplugin').write_text(json.dumps({'EngineVersion':version,'Modules':[{'Name':'CesiumRuntime'}]}))

    def test_full_mock_pipeline_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 17 2022',root/'VS')),patch.object(src,'command',side_effect=self.mock_commands),patch.object(src.subprocess,'check_output',return_value='a'*40+'\n'),patch.dict(src.os.environ,{},clear=False):
                result=src.setup(engine,cache);self.assertEqual(result['status'],'source-installed',result)
                self.assertEqual(len(self.phases),4);self.assertEqual(result['commit'],'a'*40)
                target=pathlib.Path(result['path']);self.assertTrue((target/'NightRelaySourceBuild.json').is_file())
                self.assertEqual(src.setup(engine,cache)['status'],'existing');self.assertEqual(len(self.phases),4)

    def test_failed_compile_and_cooldown(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',side_effect=RuntimeError('fixture missing CMake')),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                result=src.setup(engine,cache);self.assertEqual(result['status'],'source-build-failed')
                self.assertFalse((engine/'Engine/Plugins/Marketplace/CesiumForUnreal').exists());self.assertEqual(src.setup(engine,cache)['status'],'source-build-failed')
                self.assertEqual(result['stage'],'tool-discovery')
    def test_expensive_failure_cooldown(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src,'command',side_effect=RuntimeError('fixture clone failure')) as cmd,patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                r=src.setup(engine,cache);self.assertEqual(r['stage'],'source-build');self.assertEqual(src.setup(engine,cache)['status'],'source-build-cooldown');self.assertEqual(cmd.call_count,1)
    def test_resume_native_after_plugin_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            def fail_plugin(args,cwd,log,phase):
                if 'BuildPlugin' in args: raise RuntimeError('fixture UAT failure')
                self.mock_commands(args,cwd,log,phase)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src.subprocess,'check_output',return_value='a'*40+'\n'),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                with patch.object(src,'command',side_effect=fail_plugin):
                    self.assertEqual(src.setup(engine,cache)['stage'],'plugin-build')
                self.assertEqual(len(self.phases),3)
                self.phases=[]
                with patch.object(src,'command',side_effect=self.mock_commands):
                    result=src.setup(engine,cache)
                self.assertEqual(result['status'],'source-installed',result)
                self.assertEqual(self.phases,['Cesium UE BuildPlugin Win64'])

    def test_resume_package_after_install_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            original=src.shutil.copytree
            def fail_install(source,dest,*args,**kwargs):
                if pathlib.Path(dest).name.startswith('.nr-source-'): raise PermissionError('fixture access denied')
                return original(source,dest,*args,**kwargs)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src.subprocess,'check_output',return_value='a'*40+'\n'),patch.object(src,'command',side_effect=self.mock_commands),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                with patch.object(src.shutil,'copytree',side_effect=fail_install):
                    self.assertEqual(src.setup(engine,cache)['stage'],'plugin-install')
                self.assertEqual(len(self.phases),4);self.phases=[]
                result=src.setup(engine,cache)
                self.assertEqual(result['status'],'source-installed',result)
                self.assertEqual(self.phases,[])

    def test_corrupt_native_checkpoint_rebuilds(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            def fail_plugin(args,cwd,log,phase):
                if 'BuildPlugin' in args: raise RuntimeError('fixture UAT failure')
                self.mock_commands(args,cwd,log,phase)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src.subprocess,'check_output',return_value='a'*40+'\n'),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                with patch.object(src,'command',side_effect=fail_plugin): src.setup(engine,cache)
                f=next(cache.glob('s-*/plugin-input/Source/ThirdParty/native.lib'));f.write_bytes(b'corrupt')
                self.phases=[]
                with patch.object(src,'command',side_effect=self.mock_commands): result=src.setup(engine,cache)
                self.assertEqual(result['status'],'source-installed',result);self.assertEqual(len(self.phases),4)

    def test_resume_configure_without_clone_or_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            def fail_configure(args,cwd,log,phase):
                if 'CMake configure' in phase:raise RuntimeError('fixture native configure failed')
                self.mock_commands(args,cwd,log,phase)
            def git_query(args,**kw):
                if 'get-url' in args:return src.REPO+'\n'
                if 'rev-parse' in args:return 'a'*40+'\n'
                if 'status' in args:return ''
                raise AssertionError(args)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src.subprocess,'check_output',side_effect=git_query),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                with patch.object(src,'command',side_effect=fail_configure):
                    r=src.setup(engine,cache);self.assertEqual(r['stage'],'native-configure',r)
                self.phases=[]
                with patch.object(src.tc,'probe',side_effect=AssertionError('must skip successful probe')),patch.object(src,'command',side_effect=self.mock_commands):
                    r=src.setup(engine,cache)
                self.assertEqual(r['status'],'source-installed',r)
                self.assertEqual(self.phases,['Cesium Native CMake configure','Cesium Native compile and install','Cesium UE BuildPlugin Win64'])

    def test_resume_native_build_without_reconfiguring(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine,cache=self.fixture(root);self.phases=[]
            def fail_native(args,cwd,log,phase):
                if phase=='Cesium Native CMake configure':
                    build=cwd.parent/'native';(build/'CMakeFiles').mkdir(parents=True)
                    (build/'CMakeCache.txt').write_text('CMAKE_GENERATOR:INTERNAL=Ninja\nCMAKE_BUILD_TYPE:STRING=Release\nCMAKE_HOME_DIRECTORY:INTERNAL='+str(cwd/'extern')+'\nCMAKE_CACHEFILE_DIR:INTERNAL='+str(build)+'\n')
                    (build/'build.ninja').write_text('fixture');(build/'CMakeFiles/rules.ninja').write_text('fixture')
                if phase=='Cesium Native compile and install':raise RuntimeError('fixture native build failed')
                self.mock_commands(args,cwd,log,phase)
            def git_query(args,**kw):
                if 'get-url' in args:return src.REPO+'\n'
                if 'rev-parse' in args:return 'a'*40+'\n'
                if 'status' in args:return ''
                raise AssertionError(args)
            with patch.object(src,'WINDOWS',True),patch.object(src,'tools',return_value=('git','cmake','Visual Studio 18 2026',root/'VS')),patch.object(src.subprocess,'check_output',side_effect=git_query),patch.dict(src.os.environ,{'NIGHTRELAY_RETRY_CESIUM_SOURCE':'0'}):
                with patch.object(src,'command',side_effect=fail_native):
                    r=src.setup(engine,cache);self.assertEqual(r['stage'],'native-build',r)
                work=cache/r['work'];self.assertTrue(src.configured_native(work))
                self.phases=[]
                with patch.object(src.tc,'probe',side_effect=AssertionError('must skip successful probe')),patch.object(src,'command',side_effect=self.mock_commands):
                    r=src.setup(engine,cache)
                self.assertEqual(r['status'],'source-installed',r)
                self.assertEqual(self.phases,['Cesium Native compile and install','Cesium UE BuildPlugin Win64'])
                (work/'native/CMakeFiles/rules.ninja').unlink()
                self.assertFalse(src.configured_native(work))

    def test_wrong_engine_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp)/'plugin';self.package(p,'5.8.0')
            with self.assertRaisesRegex(RuntimeError,'selected UE version'):src.validate_package(p,5,9)
            (p/'Source/CesiumRuntime/Public/Cesium3DTileset.h').unlink()
            with self.assertRaisesRegex(RuntimeError,r'public C\+\+ headers'):src.validate_package(p,5,8)

if __name__=='__main__':unittest.main()
