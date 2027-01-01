"""Compile project GLB and PNG assignments to the x64 visual sidecar."""
import json
import math
from pathlib import Path
import re
import struct
import zlib

MIB = 1024 * 1024
MAX_BYTES = 64 * MIB
EMPTY = bytes(8)


def require(ok, reason="Invalid model or texture data"):
    if not ok:
        raise ValueError(reason)


def integer(v, limit=MAX_BYTES):
    require(type(v) is int and 0 <= v <= limit)
    return v


def factor(v):
    require(type(v) in (float, int) and 0 <= v <= 1)
    return v


def paeth(a, b, c):
    x, y, z = abs(b-c), abs(a-c), abs(a+b-c*2)
    return a if x <= y and x <= z else b if y <= z else c


def png(data, tint=(1, 1, 1, 1)):
    """8-bit RGB or RGBA, noninterlaced. Return width, height and packed BGRA."""
    require(data[:8] == b'\x89PNG\r\n\x1a\n', "Use an embedded PNG for native model textures")
    pos, compressed, channels = 8, bytearray(), 0
    while True:
        n, tag = struct.unpack_from('>I4s', data, pos)
        end = pos + n + 8
        require(end + 4 <= len(data) and zlib.crc32(data[pos+4:end]) == struct.unpack_from('>I', data, end)[0])
        if tag == b'IHDR':
            require(pos == 8 and n == 13)
            w, h, depth, mode, method, filt, interlace = struct.unpack_from('>IIBBBBB', data, pos+8)
            require(0 < w <= 2048 and 0 < h <= 2048 and depth == 8 and mode in (2, 6)
                    and not (method or filt or interlace),
                    "Use an 8-bit RGB or RGBA PNG up to 2048 × 2048 without interlacing")
            channels = 3 if mode == 2 else 4
        elif tag == b'IDAT':
            require(channels)
            compressed.extend(data[pos+8:end])
        elif tag == b'IEND':
            require(channels and n == 0 and end+4 == len(data))
            break
        else:
            require(channels and tag != b'tRNS' and (tag[0] & 32 or tag == b'PLTE'))
        pos = end+4
    stride = w*channels
    size = (stride+1)*h
    inflater = zlib.decompressobj()
    raw = inflater.decompress(compressed, size+1)
    require(len(raw) == size and inflater.eof and not inflater.unused_data)
    previous = bytearray(stride)
    pixels = bytearray()
    for offset in range(0, size, stride+1):
        kind = raw[offset]
        require(kind <= 4)
        row = bytearray(raw[offset+1:offset+1+stride])
        if kind:
            for i in range(stride):
                a = row[i-channels] if i >= channels else 0
                b = previous[i]
                c = previous[i-channels] if i >= channels else 0
                delta = a if kind == 1 else b if kind == 2 else (a+b)//2 if kind == 3 else paeth(a,b,c)
                row[i] = (row[i]+delta) & 255
        pixels.extend(row)
        previous = row
    result = bytearray(struct.pack('<II', w, h)) + bytearray(w*h*4)
    for i, dest in enumerate((2, 1, 0, 3)):
        scale = tint[i] if i == 3 else tint[i]**(1/2.2)
        lut = bytes(round(v*scale) for v in range(256))
        values = pixels[i::channels] if i < channels else bytes([255])*(w*h)
        result[8+dest::4] = values.translate(lut)
    return result


class GLB:
    """Read a single flattened GLB as exported by the model editor."""
    def __init__(self, data):
        magic, version, size, n, tag = struct.unpack_from('<4sIII4s', data)
        require(magic == b'glTF' and version == 2 and size == len(data) and tag == b'JSON' and n <= 4*MIB)
        doc = self.doc = json.loads(data[20:20+n])
        length, tag = struct.unpack_from('<I4s', data, n+20)
        require(tag == b'BIN\0' and n+28+length == size and doc['asset']['version'] == '2.0')
        require(len(doc['buffers']) == 1 and 'uri' not in doc['buffers'][0] and
                integer(doc['buffers'][0]['byteLength']) <= length)
        self.bin = memoryview(data)[n+28:n+28+doc['buffers'][0]['byteLength']]
        require(not doc.get('extensionsRequired') and not doc.get('skins') and
                len(doc['nodes']) == len(doc['meshes']) == 1 and doc['nodes'][0]['mesh'] == 0 and
                set(doc['nodes'][0]) <= {'name', 'mesh', 'extras'} and not doc.get('animations'),
                "Open the model in the editor and export a static GLB before assigning it")
        self.parts = doc['meshes'][0]['primitives']
        require(1 <= len(self.parts) <= 128)

    def block(self, number):
        view = self.doc['bufferViews'][integer(number)]
        start = integer(view.get('byteOffset', 0))
        end = start+integer(view['byteLength'])
        require(view['buffer'] == 0 and end <= len(self.bin))
        return self.bin[start:end], view.get('byteStride')

    def attribute(self, number, kind):
        a = self.doc['accessors'][integer(number)]
        require(a['type'] == kind and 'sparse' not in a and not a.get('normalized'))
        if kind == 'SCALAR':
            fmt = {5121:'B', 5123:'H', 5125:'I'}[a['componentType']]
        else:
            require(a['componentType'] == 5126)
            fmt = '3f' if kind == 'VEC3' else '2f'
        record = struct.Struct('<'+fmt)
        block, step = self.block(a['bufferView'])
        stride = record.size if step is None else integer(step, 252)
        offset, count = integer(a.get('byteOffset', 0)), integer(a['count'], 300000)
        require(count and stride >= record.size and offset+(count-1)*stride+record.size <= len(block))
        return count, lambda i: record.unpack_from(block, offset+stride*integer(i, count-1))

    def texture(self, slot, tint=None):
        if slot is None:
            if tint is None:
                return EMPTY
            return struct.pack('<IIBBBB', 1, 1, *(round(255*c**(1/2.2)) for c in tint[2::-1]), round(tint[3]*255))
        require(not slot.get('texCoord') and not slot.get('extensions'))
        texture = self.doc['textures'][integer(slot['index'])]
        image = self.doc['images'][integer(texture['source'])]
        require(image['mimeType'] == 'image/png', "Export a GLB with embedded PNG textures")
        block, _ = self.block(image['bufferView'])
        return png(block, tint or (1,1,1,1))

    def material(self, index):
        m = {} if index is None else self.doc['materials'][integer(index)]
        p = m.get('pbrMetallicRoughness', {})
        tint = list(map(factor, p.get('baseColorFactor', [1,1,1,1])))
        require(len(tint) == 4)
        yield struct.pack('<ff', factor(p.get('metallicFactor', 1)), factor(p.get('roughnessFactor', 1)))
        yield self.texture(p.get('baseColorTexture'), tint)
        yield self.texture(m.get('normalTexture'))
        yield self.texture(p.get('metallicRoughnessTexture'))
        yield self.texture(m.get('occlusionTexture'))

    def geometry(self, override):
        output, materials = bytearray(), {}
        for part in self.parts:
            require(part.get('mode', 4) == 4 and not part.get('targets'))
            att = part['attributes']
            count, point = self.attribute(att['POSITION'], 'VEC3')
            uv = self.attribute(att['TEXCOORD_0'], 'VEC2')[1] if 'TEXCOORD_0' in att else None
            normal = self.attribute(att['NORMAL'], 'VEC3')[1] if 'NORMAL' in att else None
            indices = None
            if 'indices' in part:
                count, indices = self.attribute(part['indices'], 'SCALAR')
            require(count % 3 == 0 and len(output)//100 + count//3 <= 100000)
            key = None if override else part.get('material')
            material = materials.setdefault(key, len(materials))
            for i in range(count):
                if i % 3 == 0:
                    output.extend(struct.pack('<I', material))
                k = indices(i)[0] if indices else i
                x, y, z = point(k)
                u, v = uv(k) if uv else (0, 0)
                a, b, c = normal(k) if normal else (0,0,0)
                require(max(map(abs, (x,y,z))) <= 2048 and max(abs(u), abs(v)) <= 32768 and
                        max(map(abs, (a,b,c))) <= 2 and all(map(math.isfinite, (x,y,z,u,v,a,b,c))))
                # glTF is Y up with local forward -Z. Native models face +Z.
                output.extend(struct.pack('<8f', x,y,-z,u,v,a,b,-c))
        return output, materials


def convert(overrides, files):
    """Return sidecar bytes. Empty assignments clear any previous playtest copy."""
    require(isinstance(overrides, dict) and len(overrides) <= 128)
    if not overrides:
        return b''
    table = Path(__file__).resolve().parents[1] / "native" / "items.inc"
    allowed = {int(n) for n in re.findall(r"\{(\d+),", table.read_text())}
    result = bytearray(struct.pack('<8sI', b'BHDMOD01', len(overrides)))

    def append(block):
        require(len(result)+len(block) <= MAX_BYTES, "Compiled model overrides exceed 64 MiB")
        result.extend(block)

    try:
        last = total = 0
        for key in sorted(overrides, key=int):
            number = int(key)
            require(last < number <= 65535 and str(number) == str(key))
            require(number in allowed, f"Type {number} is not a supported world model")
            last = number
            row = overrides[key]
            model, texture = row.get('model'), row.get('texture')
            require(model or texture)
            if model:
                require(model.lower().endswith('.glb'), "Export a GLB before assigning a model")
                glb = GLB(files[model])
                faces, materials = glb.geometry(texture)
            else:
                faces, materials = b'', [None]
            total += len(faces)//100
            require(total <= 200000, "Too many replacement triangles")
            append(struct.pack('<III', number, len(faces)//100, len(materials)))
            if texture:
                append(struct.pack('<ff', 0, .7))
                append(png(files[texture]))
                append(EMPTY*3)
            else:
                for index in materials:
                    for block in glb.material(index):
                        append(block)
            append(faces)
    except (IndexError, TypeError, KeyError, AttributeError, struct.error, zlib.error, RecursionError, OverflowError) as e:
        raise ValueError("Invalid model override or missing project asset") from e
    return bytes(result)
