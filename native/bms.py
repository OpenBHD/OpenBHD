"""Read mission object and event tables for independent verification."""
import struct

STRIDE = 176
START = 6001

def layout(data, with_index=False):
    if len(data) < 616 or data[:4] != b'BMS\x11':
        raise ValueError('Expected BMS v17')
    first = 616 + sum(struct.unpack_from('<H2xH', data, 578))
    *counts, events = struct.unpack_from('<5I', data, 164)
    end = first + sum(counts)*STRIDE
    if end > len(data):
        raise ValueError('Truncated object table')
    records = range(first, end, STRIDE)
    starts = [i for i in records if struct.unpack_from('<H',data,i)[0] == START]
    # The last area can itself look like a valid event index. Follow
    # the saved count rather than interpreting coordinates as lengths.
    areas, = struct.unpack_from('<H', data, 576)
    pos = end + 20096 + 32 * areas
    if pos + 12 > len(data):
        raise ValueError('Truncated BMS area table')
    n, triggers, actions = struct.unpack_from('<3I', data, pos)
    base = pos + 12 + n * 24
    tail = base + (triggers + actions) * 32
    if n != events or tail + 4 > len(data) or len(data) - tail != 4 + 36 * struct.unpack_from('<I', data, tail)[0]:
        raise ValueError('Inconsistent event index')
    if with_index:
        return base, triggers
    return records, starts, (n, triggers, actions)
