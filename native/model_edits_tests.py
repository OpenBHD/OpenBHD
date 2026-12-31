"""Exercise the x64 trace renderer on a temporary BH00 cargo yard."""
from pathlib import Path
import json
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor import diagnostics, mission, mod_convert


def stripes():
    def chunk(tag, data):
        return struct.pack('>I', len(data))+tag+data+struct.pack('>I', zlib.crc32(tag+data))

    pixels = bytearray()
    for y in range(64):
        pixels.append(0)
        for x in range(64):
            light = ((x+y)//16) % 2
            pixels.extend((227, 175, 44) if light else (38, 36, 31))
    header = struct.pack('>IIBBBBB', 64, 64, 8, 2, 0, 0, 0)
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', header)+chunk(b'IDAT', zlib.compress(pixels))+chunk(b'IEND', b'')


def barrier():
    positions, coords = [], []
    for x in (-2.8, 2.8):
        for y, z in ((0, .8), (.4, .8), (.85, .35), (2, .35)):
            positions.extend([(x,y,z), (x,y,-z)])
    points = []
    for row in range(3):
        i = row*2
        for k, j in ((0,8),(1,9),(0,1),(8,9)):
            for index in (k, j, j+2, j+2, k+2, k):
                x,y,z = positions[i+index]
                points.extend([x,y,z])
                coords.extend([x+z,y])
    n = len(points)//3
    block = struct.pack('<'+'f'*(5*n), *points, *coords)
    image = stripes()
    desc = dict(asset={'version':'2.0'}, nodes=[dict(mesh=0)], scenes=[dict(nodes=[0])],
                buffers=[dict(byteLength=len(block)+len(image))],
                bufferViews=[dict(buffer=0,byteLength=len(block)),
                             dict(buffer=0,byteLength=len(image),byteOffset=len(block))],
                accessors=[dict(bufferView=0,componentType=5126,count=n,type='VEC3'),
                           dict(bufferView=0,componentType=5126,count=n,type='VEC2',byteOffset=n*12)],
                images=[dict(bufferView=1,mimeType='image/png')],textures=[dict(source=0)],
                materials=[dict(pbrMetallicRoughness=dict(metallicFactor=0,baseColorTexture=dict(index=0)))],
                meshes=[dict(primitives=[dict(attributes=dict(POSITION=0,TEXCOORD_0=1),material=0)])])
    text = json.dumps(desc).encode()
    text += b' '*(-len(text)%4)
    block += image + bytes(-len(image)%4)
    return (struct.pack('<4sIII4s',b'glTF',2,28+len(text)+len(block),len(text),b'JSON')+text+
            struct.pack('<I4s',len(block),b'BIN\0')+block)


def run(exe, game, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        bms = Path(tmp)/'yard.bms'
        m = mission.load(game, 'BH00').new('Override test')
        start = m.objects[0]
        m.update(0,heading=0)
        cargo = mission.Object(1, struct.pack('<H',1489)+bytes(mission.STRIDE-2))
        m.add(cargo, x=start.x-1.4, y=start.y+10, z=start.z, heading=24)
        m.save(bms)
        sidecar = bms.with_suffix('.models')

        def render(name, compiled=None, error=False):
            if compiled is not None:
                sidecar.write_bytes(compiled)
            p = subprocess.run([exe, game, bms, 'BH00', '1', '0', '0', 'capture'],
                               capture_output=True, timeout=60)
            if error:
                assert p.returncode and (b'model override' in p.stderr or b'Short mesh' in p.stderr), p.stderr
                return
            assert not p.returncode, p.stderr
            (output/(name+'.png')).write_bytes(diagnostics.png(p.stdout))
            return p.stdout

        files = {'stripes.png':stripes(), 'barrier.glb':barrier()}
        image = mod_convert.convert({1489:{'texture':'stripes.png'}},files)
        model = mod_convert.convert({1489:{'model':'barrier.glb'}},files)
        before = render('Cargo')
        texture = render('Texture', image)
        replacement = render('Barrier', model)
        assert render('Reset', mod_convert.convert({}, {})) == before
        assert len({before,texture,replacement}) == 3
        for bad in (b'bad',model[:-1],model+b'!',model[:24]+struct.pack('<f', float('nan'))+model[28:]):
            render('',bad,True)
        print('Native texture, static GLB, clear and malformed sidecars passed')


if __name__ == '__main__':
    run(*(Path(a).resolve() for a in sys.argv[1:]))
