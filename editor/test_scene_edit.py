"""Batch transformation, stamping and project persistence checks."""
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor.project import Project
from editor import scene_edit


def run(game):
    with tempfile.TemporaryDirectory() as folder:
        p = Project(game, Path(folder), 'BH01', Path(), False)
        indices = [i for i,o in enumerate(p.m.objects) if o.type == 1276][:2]
        assert len(indices) == 2
        original = p.snapshot()
        a, b = [p.m.objects[i] for i in indices]
        def batch(action, **args):
            p.change('scene_edit', dict(action=action, **args))
        batch("transform", indices=indices, x=1, y=2, z=3, scale=2, angle=90)
        c, d = [p.m.objects[i] for i in indices]
        assert abs(c.x-d.x-2*(a.y-b.y)) < .0001
        assert abs(c.y-d.y+2*(a.x-b.x)) < .0001
        assert c.z == a.z + 3 and c.id == a.id and c.heading == (a.heading+90)%360
        p.change('undo', {})
        assert p.snapshot() == original
        batch("save", name="Pair", indices=indices)
        p.save('SceneTest')
        p.open('BH01', name='SceneTest')
        before = p.snapshot()
        ids = {o.id for o in p.m.objects}
        batch("stamp", name="Pair", x=10, y=20, z=12)
        a,b = [o for o in p.m.objects if o.id not in ids]
        assert a.id != b.id and abs(a.x+b.x-20)<.0001 and min(a.z,b.z)==12
        p.change('undo', {})
        assert p.snapshot() == before
        points = [[0,0,1],[0,5,6],[6,5,6]]
        assert scene_edit.sample_path(points, 4) == [(0,0,1,0),(0,4,5,0),(3,5,6,90)]
        for args in (dict(action="save", name="Pair", indices=indices),
                     dict(action="transform", indices=[0,0], x=1),
                     dict(action="duplicate", indices=[-1]),
                     dict(action="stamp", name="Pair", scale=0),
                     dict(action="path", points=points, spacing=0, type=2136)):
            try:
                batch(**args)
            except ValueError:
                assert p.snapshot() == before
            else:
                raise AssertionError(args)
        batch("path", points=points, spacing=4, type=2136, zValues=[6,7,8])
        line = [o for o in p.m.objects if o.id not in ids]
        assert [(o.x,o.y,o.z,o.heading) for o in line] == [(0,0,6,0),(0,4,7,0),(3,5,8,90)]
        print("Transforms, invalid edits, polyline, undo, save, reopen and compound stamp passed.")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
