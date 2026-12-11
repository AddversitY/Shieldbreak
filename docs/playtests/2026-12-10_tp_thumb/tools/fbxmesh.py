"""Minimal binary FBX reader: geometry vertices/polygons, model transforms, global settings, units."""
import struct, zlib, sys, json

def read_fbx(path):
    data = open(path, 'rb').read()
    ver = struct.unpack_from('<I', data, 23)[0]
    big = ver >= 7500
    pos = 27
    def read_node(pos):
        if big:
            end, nprops, plen = struct.unpack_from('<QQQ', data, pos); pos += 24
        else:
            end, nprops, plen = struct.unpack_from('<III', data, pos); pos += 12
        nlen = data[pos]; pos += 1
        if end == 0:
            return None, pos
        name = data[pos:pos + nlen].decode('ascii', 'replace'); pos += nlen
        props = []
        for _ in range(nprops):
            t = chr(data[pos]); pos += 1
            if t == 'Y': props.append(struct.unpack_from('<h', data, pos)[0]); pos += 2
            elif t == 'C': props.append(bool(data[pos])); pos += 1
            elif t == 'I': props.append(struct.unpack_from('<i', data, pos)[0]); pos += 4
            elif t == 'F': props.append(struct.unpack_from('<f', data, pos)[0]); pos += 4
            elif t == 'D': props.append(struct.unpack_from('<d', data, pos)[0]); pos += 8
            elif t == 'L': props.append(struct.unpack_from('<q', data, pos)[0]); pos += 8
            elif t in 'fdlib':
                n, enc, clen = struct.unpack_from('<III', data, pos); pos += 12
                raw = data[pos:pos + clen]; pos += clen
                if enc == 1: raw = zlib.decompress(raw)
                fmt = {'f': 'f', 'd': 'd', 'l': 'q', 'i': 'i', 'b': 'B'}[t]
                props.append(list(struct.unpack('<%d%s' % (n, fmt), raw)))
            elif t in 'SR':
                n = struct.unpack_from('<I', data, pos)[0]; pos += 4
                raw = data[pos:pos + n]; pos += n
                props.append(raw.decode('utf-8', 'replace') if t == 'S' else raw)
            else:
                raise ValueError('prop type %r at %d' % (t, pos))
        children = []
        while pos < end:
            child, pos = read_node(pos)
            if child is None: break
            children.append(child)
        return {'name': name, 'props': props, 'children': children}, end
    nodes = []
    while pos < len(data):
        node, pos = read_node(pos)
        if node is None: break
        nodes.append(node)
    return nodes

def find(nodes, name):
    return [n for n in nodes if n['name'] == name]

def props70(node):
    out = {}
    for p in find(node['children'], 'Properties70'):
        for c in p['children']:
            out[c['props'][0]] = c['props'][4:]
    return out

if __name__ == '__main__':
    nodes = read_fbx(sys.argv[1])
    gs = find(nodes, 'GlobalSettings')[0]
    print('GlobalSettings', props70(gs))
    objs = find(nodes, 'Objects')[0]['children']
    for o in objs:
        if o['name'] == 'Model':
            print('Model', o['props'][1], o['props'][2], props70(o))
        if o['name'] == 'Geometry':
            v = find(o['children'], 'Vertices')[0]['props'][0]
            pv = find(o['children'], 'PolygonVertexIndex')[0]['props'][0]
            print('Geometry', o['props'][1], len(v) // 3, 'verts', sum(1 for i in pv if i < 0), 'polys')
            xs, ys, zs = v[0::3], v[1::3], v[2::3]
            print(' bounds', min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))
        if o['name'] == 'NodeAttribute' or o['name'] == 'Model' and 'Null' in str(o['props'][2]):
            pass
