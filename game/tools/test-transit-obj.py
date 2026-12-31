"""Check all generated OBJ corners before UE Interchange consumes them."""
import pathlib,sys,tempfile,math
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'BuildAssets'))
from transit_geometry import export,models

def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def dot(a,b):return sum(x*y for x,y in zip(a,b))
with tempfile.TemporaryDirectory() as d:
    source=models()
    files=export(d)
    assert {p.stem for p in files}==set(source)
    for p in files:
        v=[];uv=[];norm=[];count=0
        for line in p.read_text().splitlines():
            t,*values=line.split()
            if t in ('v','vt','vn'):
                a=tuple(map(float,values));assert all(map(math.isfinite,a))
                assert len(a)==(2 if t=='vt' else 3)
                {'v':v,'vt':uv,'vn':norm}[t].append(a)
                if t=='vn':assert abs(dot(a,a)-1)<1e-6
            elif t=='f':
                assert len(values)==3
                corners=[tuple(map(int,x.split('/'))) for x in values]
                for corner in corners:
                    assert len(corner)==3 and all(1<=i<=len(a) for i,a in zip(corner,(v,uv,norm)))
                a,b,c=[v[i-1] for i,_,_ in corners]
                geometric=cross(sub(b,a),sub(c,a));assert dot(geometric,geometric)>1e-8
                assert all(dot(geometric,norm[k-1])>0 for _,_,k in corners)
                a,b,c=[uv[j-1] for _,j,_ in corners]
                u,w=sub(b,a),sub(c,a);assert abs(u[0]*w[1]-u[1]*w[0])>1e-10
                count+=1
        assert count==sum(len(f)-2 for f in source[p.stem].f)
        assert len(v)==len(source[p.stem].v)
        assert len(uv)==sum(map(len,source[p.stem].f))
        print(f'PASS {p.stem}: {count} triangles, {len(uv)} UV corners, {len(norm)} normals')
