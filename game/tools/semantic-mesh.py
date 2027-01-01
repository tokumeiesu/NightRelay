"""Filter a collision-only copy using independently labelled transient object components.
Input JSON: vertices [x,y,z] metres; triangles [i,j,k]; objects {id: {label,confidence,independent,ground}};
faceObjects: object ID or null for each face. Ground is a certified pre-existing surface;
no guessing from shape. Unknown labels, structures and unsupported removals are retained.
"""
import json, math, sys

def filter_collision(doc):
    vs, ts, ids = doc['vertices'], doc['triangles'], doc['faceObjects']
    if len(ts)!=len(ids) or len(ts)>1000000 or len(vs)>1000000: raise ValueError('invalid mesh size')
    if any(len(v)!=3 or any(not isinstance(x,(float,int)) or not math.isfinite(x) for x in v) for v in vs): raise ValueError('invalid vertex')
    if any(len(t)!=3 or any(type(i)!=int or i<0 or i>=len(vs) for i in t) for t in ts): raise ValueError('invalid triangle')
    objects=doc['objects']; groups={}
    for n,k in enumerate(ids):
        if k is not None: groups.setdefault(k,[]).append(n)
    removed=set()
    for k,faces in groups.items():
        o=objects.get(k,{})
        if o.get('label') not in ('transient_vehicle','capture_artifact') or o.get('independent') is not True or o.get('roadConfirmed') is not True or o.get('protected') is not False: continue
        confidence=o.get('confidence',0)
        if not isinstance(confidence,(int,float)) or not .98<=confidence<=1: continue
        # Ground coverage must be demonstrated at all object triangle vertices and centroids
        # by retained, independently labelled road triangles under them.
        ground=o.get('ground',[])
        if not ground or len(ground)>4096 or any(type(i)!=int or not 0<=i<len(ts) or ids[i] is not None for i in ground): continue
        def under(p):
            for i in ground:
                a,b,c=(vs[j] for j in ts[i]); ux,uy=b[0]-a[0],b[1]-a[1]; vx,vy=c[0]-a[0],c[1]-a[1]; d=ux*vy-uy*vx
                if abs(d)<1e-10: continue
                x,y=p[0]-a[0],p[1]-a[1]; s,t=(x*vy-y*vx)/d,(ux*y-uy*x)/d
                if s>=-1e-8 and t>=-1e-8 and s+t<=1+1e-8:
                    z=a[2]+s*(b[2]-a[2])+t*(c[2]-a[2]);
                    if -.02<=p[2]-z<=3 and max(a[2],b[2],c[2])-min(a[2],b[2],c[2])<=.35: return True
            return False
        if len(faces)>10000: continue
        # Do not remove components sharing ground vertices: attached mesh semantics uncertain.
        own={j for i in faces for j in ts[i]}; outside={j for i,t in enumerate(ts) if ids[i]!=k for j in t}
        if own & outside: continue
        if all(under(vs[j]) for j in own) and all(under([sum(vs[j][d] for j in ts[i])/3 for d in range(3)]) for i in faces): removed.update(faces)
    return {'vertices':vs,'triangles':[t for i,t in enumerate(ts) if i not in removed],'removedFaces':sorted(removed),'renderUnchanged':True}

if __name__=='__main__':
    with open(sys.argv[1],encoding='utf8') as f: result=filter_collision(json.load(f))
    with open(sys.argv[2],'x',encoding='utf8') as f: json.dump(result,f)
