import json
import pathlib
import tempfile
import unittest
import zipfile
from cesium_setup import select_asset, install_archive

class CesiumSetupTest(unittest.TestCase):
    def asset(self, engine='58'):
        name = f'CesiumForUnreal-{engine}-v2.32.0.zip'
        return {'name': name, 'browser_download_url': 'https://github.com/CesiumGS/cesium-unreal/releases/download/v2.32.0/' + name, 'digest': 'sha256:'+'a'*64, 'size': 1234}

    def test_exact_stable_release(self):
        good=self.asset(); wrong=self.asset('59'); wrong['digest']=None
        releases=[{'prerelease': True,'assets':[self.asset('59')]},{'assets':[wrong,good]}]
        self.assertIsNone(select_asset(releases,5,9))
        self.assertEqual(select_asset(releases,5,8),good)
        for version in (6,7,8):
            exact=self.asset('5'+str(version))
            self.assertEqual(select_asset([{'assets':[self.asset('59'),exact]}],5,version),exact)
        bad={**good,'browser_download_url':'https://example.com/'+good['name']}
        self.assertIsNone(select_asset([{'assets':[bad]}],5,8))

    def test_archive(self):
        with tempfile.TemporaryDirectory() as folder:
            p=pathlib.Path(folder); archive=p/'fixture.zip'; marketplace=p/'Marketplace'
            def fixture(version,extra=None,header=True):
                with zipfile.ZipFile(archive,'w') as z:
                    z.writestr('CesiumForUnreal/CesiumForUnreal.uplugin',json.dumps({'EngineVersion':version,'Modules':[{'Name':'CesiumRuntime'}]}))
                    z.writestr('CesiumForUnreal/Binaries/Win64/UnrealEditor-CesiumRuntime.dll',b'fixture')
                    if header:z.writestr('CesiumForUnreal/Source/CesiumRuntime/Public/Cesium3DTileset.h',b'fixture')
                    if extra:z.writestr(extra,b'bad')
            fixture('5.8.0','../outside')
            with self.assertRaisesRegex(RuntimeError,'Unsafe'):install_archive(archive,marketplace,5,8)
            fixture('5.8.0')
            with self.assertRaisesRegex(RuntimeError,'version mismatch'):install_archive(archive,marketplace,5,9)
            self.assertFalse((marketplace/'CesiumForUnreal').exists())
            fixture('5.8.0',header=False)
            with self.assertRaisesRegex(RuntimeError,'headers missing'):install_archive(archive,marketplace,5,8)
            self.assertFalse((marketplace/'CesiumForUnreal').exists())
            fixture('5.8.0')
            self.assertTrue(pathlib.Path(install_archive(archive,marketplace,5,8)).is_dir())
            with self.assertRaisesRegex(RuntimeError,'not overwritten'):install_archive(archive,marketplace,5,8)

if __name__=='__main__':unittest.main()
