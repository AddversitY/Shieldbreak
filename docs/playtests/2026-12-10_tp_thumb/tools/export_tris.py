"""Write SM_SB_BattleRifle's triangles near the pistol grip (gun space, cm) for the C++ harness."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from geom import load_tris
verts, tris = load_tris(sys.argv[1])
near = [t for t in tris if any(-9 < verts[i][0] < 9 and -14 < verts[i][1] < 6 and -18 < verts[i][2] < 1 for i in t)]
with open(sys.argv[2], 'w') as f:
    f.write('%d\n' % len(near))
    for t in near:
        f.write(' '.join('%.6f %.6f %.6f' % verts[i] for i in t) + '\n')
print(len(near), 'triangles ->', sys.argv[2])
