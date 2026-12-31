"""Validate GSP's positional parent references, including hidden pages."""
import json
from pathlib import Path
import unittest


class TreeTest(unittest.TestCase):
    def test_layers(self):
        scene=Path(__file__).resolve().parents[1] / "components/app_hello/ui/main.json"
        objects=json.loads(scene.read_bytes())["objects"]
        roots={i:o["name"] for i,o in enumerate(objects)
               if o["parent"] == -1 and o["type"] == "container"}
        owner={"film":"movie","poster":"movie","finish":"record","red":"record",
               "bear":"question","backup":"question","ears":"question","ponder":"question"}
        found=set()
        for i,element in enumerate(objects):
            parent=element["parent"]
            if parent == -1:
                continue
            self.assertTrue(0 <= parent < i)
            self.assertEqual(objects[parent]["type"],"container",element)
            name=element.get("bind")
            if name in owner:
                self.assertEqual(roots.get(parent),owner[name],element)
                found.add(name)
            if element.get("image") in ("art/lab.png","art/reading-voice.png","art/reading-book.png"):
                self.assertEqual(roots.get(parent),"home")
        self.assertEqual(found,set(owner))
        story, = [o for o in objects if o.get("image")=="art/story.png"]
        self.assertEqual(roots[story["parent"]],"home")
        self.assertEqual([story[k] for k in ("x","y","w","h")], [178,338,124,124])


if __name__ == "__main__":
    unittest.main()
