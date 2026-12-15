"""Small, portable checks of the review kit. Never opens hardware."""
from pathlib import Path
import json,unittest
import apply26,kc26
class Release(unittest.TestCase):
    def test_patches(self):
        paths=json.loads((apply26.HERE/'patches.json').read_text())
        self.assertGreaterEqual(len(paths),16)
        self.assertEqual(sorted(paths),sorted(p.stem for p in apply26.HERE.glob('*.patch')))
        for tag,rel in paths.items():
            header=(apply26.HERE/(tag+'.patch')).read_bytes().splitlines()
            self.assertRegex(header[0],br'^Base-SHA256: [a-f0-9]{64}$')
            name=Path(rel).name
            self.assertEqual(header[1:3],[b'--- a/'+name.encode(),b'+++ b/'+name.encode()])
            base=apply26.HERE/'baseline'/rel
            if base.exists():
                data=base.read_bytes()
                self.assertTrue(apply26.patch_data(tag,name,data))
                with self.assertRaises(ValueError):
                    apply26.patch_data(tag,name,data+b'!')
    def test_import_provider(self):
        self.assertLess(kc26.version('1.2.0b1'),kc26.version('1.2.0'))
        self.assertEqual(kc26.resolve('_a',{'A'},{'_a':{'A','B'}}),'A')
        for s,deps in (('_z',{'A'}),('_a',{'B'}),('_kernel',{'A'})):
            with self.assertRaises(ValueError):
                kc26.resolve(s,deps,{'_a':{'A'},'_kernel':{'com.apple.kernel'}})
    def test_slot_windows(self):
        spec=json.loads((apply26.HERE/'firmware26.json').read_text())
        self.assertEqual((len(spec['files']),len(spec['loads'])),(9,17))
        used=[]
        for _,src,length,_,off in spec['loads']:
            self.assertTrue(src>=256 and length>0 and off+length<=16<<20)
            for a,b in used:self.assertTrue(off+length<=a or off>=b)
            used.append((off,off+length))
if __name__=='__main__':unittest.main()
