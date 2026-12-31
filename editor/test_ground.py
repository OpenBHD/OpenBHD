"""Layered terrain format, downgrade, deletion and validation checks."""
import base64
import extensions as land


def check():
    old = land.edit(land.EMPTY, dict(cells=[[-17,3,4096,0x522500]]))
    assert old.startswith(b"BHDTERR1")
    rgb = bytes([8,20,32])*128**2
    doc = old
    for k in range(3):
        tile = dict(slot=k+1,repeat=8,rgb=base64.b64encode(rgb).decode())
        doc = land.edit(doc,dict(tile=tile))
    doc = land.edit(doc,dict(cells=[[-17,3,4096,0x522500,0x808080],[4,5,-1,-1,0xff00]]))
    doc = land.edit(doc,dict(cells=[[-17,3,4096,0x522500]],tile=dict(slot=2,repeat=0)))
    layers, samples = land.unpack_land(doc)
    assert layers == [(8,rgb),(0,b""),(8,rgb)]
    assert samples == {(-17,3):(4096,0x522500,0x800080)}
    for bad in (doc[:16],doc[:-1],doc+doc[-16:],doc[:-3]+bytes([1,0,0])):
        try:
            land.unpack_land(bad)
        except ValueError:
            continue
        raise AssertionError("accepted corrupt layer")
    for k in (1,3):
        doc = land.edit(doc,dict(tile=dict(slot=k,repeat=0)))
    assert doc == old


if __name__ == "__main__":
    check()
    print("Terrain layer coverage, legacy format and validation passed.")
