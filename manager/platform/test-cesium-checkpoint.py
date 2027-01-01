import json
import pathlib
import tempfile
import unittest
import cesium_checkpoint as cp

class Checkpoints(unittest.TestCase):
    def test_toolchain_changes_invalidate(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td); engine=p/'UE'; compiler=p/'14.44.35230'; exe=compiler/'bin/Hostx64/x64/cl.exe';exe.parent.mkdir(parents=True);exe.write_bytes(b'first')
            def key(sdk='10.0.26100.0'):
                return cp.identity('recipe',engine,b'UE version',compiler,{'WINDOWSSDKVERSION':sdk},p/'VS','cmake','ninja')
            before=key();self.assertNotEqual(before,key('10.0.28000.0'));exe.write_bytes(b'changed');self.assertNotEqual(before,key())
    def test_inventory_and_path_checks(self):
        with tempfile.TemporaryDirectory() as td:
            cache=pathlib.Path(td);work=cache/'s-12345678-123456';folder=work/'plugin-input';folder.mkdir(parents=True);(folder/'asset.lib').write_bytes(b'one')
            key='f'*64;cp.publish(cache,key,work,'native','a'*40)
            self.assertIsNotNone(cp.restore(cache,key,'native'));self.assertIsNone(cp.restore(cache,'e'*64,'native'))
            (folder/'extra').write_bytes(b'extra');self.assertIsNone(cp.restore(cache,key,'native'));(folder/'extra').unlink()
            receipt=cache/f'checkpoint-{key}-native.json';data=json.loads(receipt.read_text());data['work']='../outside';receipt.write_text(json.dumps(data));self.assertIsNone(cp.restore(cache,key,'native'))
    def test_link_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            cache=pathlib.Path(td);work=cache/'s-12345678-123456';folder=work/'plugin-input';folder.mkdir(parents=True);target=cache/'secret';target.write_text('fixture')
            try:(folder/'link').symlink_to(target)
            except (OSError,NotImplementedError):self.skipTest('symlinks unavailable')
            with self.assertRaisesRegex(RuntimeError,'Linked checkpoint'):cp.publish(cache,'f'*64,work,'native','a'*40)
if __name__=='__main__':unittest.main()
