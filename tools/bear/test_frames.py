"""Visual asset contract for the offline render. Only generated frames go to flash."""
from pathlib import Path
import unittest
import json
from PIL import Image, ImageChops, ImageStat

def colors(image):
    if hasattr(image,'get_flattened_data'):
        return image.get_flattened_data()
    return image.getdata()

class Frames(unittest.TestCase):
    def test_first_paint(self):
        ui=Path(__file__).resolve().parents[2]/'components/app_hello/ui'
        widgets=json.loads((ui/'main.json').read_text())['objects']
        names={w.get('name'):w for w in widgets}
        self.assertNotEqual(names['bear']['image'],names['film']['image'])
        for name,i in [('backup',4),('ears',12),('ponder',21)]:
            w=names[name]
            self.assertEqual((w['x'],w['y'],w['w'],w['h']),(0,0,480,480))
            self.assertEqual(w['image'],f'../bear/{i:02}.jpg')
            self.assertLessEqual(w['store_scale'],0.3)
        with Image.open(ui/'art/cub.png') as icon:
            self.assertEqual(icon.size,(146,146))
            self.assertEqual(icon.mode,'RGBA')
            self.assertEqual(icon.getpixel((0,0))[3],0)
            self.assertEqual(icon.getpixel((73,73))[3],255)

    def load(self, index):
        root=Path(__file__).resolve().parents[2]/'components/app_hello/bear'
        with Image.open(root/f'{index:02}.jpg') as img:
            return img.convert('RGB')

    def test_voice_signal(self):
        def mouth(i):
            crop=self.load(i).crop((190,262,290,335))
            return sum(r<170 and g<95 and b<93 for r,g,b in colors(crop))
        opened=[mouth(i) for i in range(6)]
        self.assertGreater(opened[-1],2600,opened)
        self.assertGreater(opened[-1],4*opened[0])
        self.assertTrue(all(a<b for a,b in zip(opened,opened[1:])),opened)
        for region in [(8,222,94,332),(386,222,472,332)]:
            def bright(i):
                return sum(r>240 and g>235 and b>195 for r,g,b in colors(self.load(i).crop(region)))
            self.assertGreater(bright(5),bright(0)+900)
            self.assertGreater(bright(2),bright(0)+350)

    def test_continuous_paths(self):
        for source,first,dest in [(0,24,8),(8,32,18),(18,40,0)]:
            chain=[self.load(i) for i in [source,*range(first,first+8),dest]]
            def distance(a,b,box):
                return ImageStat.Stat(ImageChops.difference(a,b).crop(box).convert('L')).mean[0]
            for area in [(0,0,480,480),(315,130,465,335)]:
                deltas=[distance(a,b,area) for a,b in zip(chain,chain[1:])]
                self.assertLess(max(deltas),min(30,distance(chain[0],chain[-1],area)*0.55),deltas)
                self.assertGreater(min(deltas),0.8,deltas)

    def test_frames(self):
        paths=sorted((Path(__file__).resolve().parents[2]/'components/app_hello/bear').glob('*.jpg'))
        self.assertEqual([p.name for p in paths],[f'{i:02d}.jpg' for i in range(48)])
        self.assertLess(sum(p.stat().st_size for p in paths),1770*1024)
        pictures=[]
        for path in paths:
            with Image.open(path) as img:
                self.assertEqual((img.size,img.mode,img.format),((480,480),'RGB','JPEG'))
                self.assertNotIn('progression',img.info)
                pictures.append(img.convert('RGB'))
        def change(a,b,box):
            return ImageStat.Stat(ImageChops.difference(pictures[a],pictures[b]).crop(box).convert('L')).mean[0]
        self.assertGreater(change(0,5,(196,240,284,310)),12)
        self.assertGreater(change(4,12,(315,130,465,335)),30)
        self.assertGreater(change(0,7,(137,140,340,231)),6)
        self.assertGreater(change(12,21,(0,0,480,480)),30)

if __name__ == '__main__':
    unittest.main()
