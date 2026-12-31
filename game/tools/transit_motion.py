"""Short, bounded schedule trajectory. GTFS is not a live vehicle location.
Rail and bus preview requires a continuous match to cached observed infrastructure.
"""
import math,json,pathlib,hashlib,datetime as dt
from collections import defaultdict

def delta(a,b):
    return (((b[0]-a[0]+540)%360-180)*math.cos(math.radians(a[1]))*111195,(b[1]-a[1])*111195)
def distance(a,b):return math.hypot(*delta(a,b))
def interpolate(a,b,f):return [((a[0]+f*((b[0]-a[0]+540)%360-180)+540)%360)-180,a[1]+f*(b[1]-a[1])]

def tile(p):
    x=int((p[0]+180)/360*16384)%16384;y=int((1-math.asinh(math.tan(math.radians(max(-85,min(85,p[1])))))/math.pi)*8192);return x,y

class Evidence:
    def __init__(self,root,center):
        self.center=center;self.cells=defaultdict(list);self.count=0;self.references=0
        x,y=tile(center)
        for dx in (0,-1,1):
            for dy in (0,-1,1):
                self.railway(pathlib.Path(root).parent/'road-fixtures-v1',(x+dx)%16384,y+dy)
        for dx in (0,-1,1):
            for dy in (-1,0,1):
                for mode,suffix in [('rail','mobility'),('bus','traffic'),('walk','mobility')]:
                    f=pathlib.Path(root)/f'14-{(x+dx)%16384}-{y+dy}.json.{suffix}.json'
                    try:
                        if not f.is_file() or f.stat().st_size>24*1024*1024:continue
                        data=f.read_bytes()
                        if hashlib.sha256(data).hexdigest()!=pathlib.Path(str(f)+'.sha256').read_text().strip():continue
                        doc=json.loads(data)
                        if doc.get('schema')!=1 or mode=='bus' and doc.get('rulesVersion')!=2:continue
                        for link in doc.get('edges' if mode=='bus' else 'links',[]):
                            if mode=='bus':
                                if not link.get('previewEligible'):continue
                                directions=(bool(link.get('forward',{}).get('allowed')),bool(link.get('backward',{}).get('allowed')))
                                if not any(directions):continue
                            else:
                                if link.get('mode')!=mode or mode=='walk' and not link.get('walkPreview') or mode=='rail' and not link.get('surfacePreview'):continue
                                directions=(True,True)
                            shape=link.get('shape',[])
                            for a,b in zip(shape,shape[1:]):self.add(mode,a,b,directions)
                    except (OSError,ValueError,TypeError,KeyError):continue
    def railway(self,folder,x,y):
        # Use the exact source pages used by the native rail solver, including
        # tunnel and bridge spans that have no surface-only mobility preview.
        path=folder/f'14-{x}-{y}.json'
        def read(file,digest):
            if len(digest)!=64 or not all(c in '0123456789abcdef' for c in digest):return {}
            if not file.is_file() or file.stat().st_size>524288:return {}
            raw=file.read_bytes()
            if hashlib.sha256(raw).hexdigest()!=digest:return {}
            doc=json.loads(raw)
            if not isinstance(doc,dict) or doc.get('schema')!=1:return {}
            tile_info=doc.get('tile') or {}
            if (tile_info.get('x'),tile_info.get('y'),tile_info.get('z'))!=(x,y,14):return {}
            return doc
        def include(rows):
            for row in rows:
                if not isinstance(row,dict) or row.get('kind') not in ('railway','tram-flush'):continue
                series=row.get('shape',[])
                if not isinstance(series,list) or len(series)>256:continue
                for a,b in zip(series,series[1:]):self.add('rail',a,b)
        try:
            if not path.is_file():return
            doc=read(path,pathlib.Path(str(path)+'.sha256').read_text().strip())
            if doc.get('fixtures'):
                include(doc['fixtures'])
                return
            spatial=doc.get('spatial',{})
            selected=set(spatial['railPages']) if 'railPages' in spatial else None
            tasks=[]
            for kind,bounds,key,_ in spatial.get('pages',[]):
                if kind!='fixtures' or (selected is not None and key not in selected):continue
                if not isinstance(key,str) or len(key)!=64 or not all(c in '0123456789abcdef' for c in key):continue
                w,s,e,n=bounds
                gap=distance(self.center,[max(w,min(e,self.center[0])),max(s,min(n,self.center[1]))])
                if gap<=2380:tasks.append((gap,key))
            for _,key in sorted(tasks)[:128]:
                if self.count>=19000 or self.references>=150000:break
                part=read(pathlib.Path(str(path)+'.pages')/(key+'.json'),key)
                if part.get('kind')=='fixtures':include(part.get('rows',[]))
        except (OSError,ValueError,TypeError,AttributeError,KeyError,OverflowError):return
    def add(self,mode,a,b,directions=(True,True)):
        if self.count>=60000 or self.references>=500000 or not all(isinstance(p,list) and len(p)==2 and all(isinstance(v,(int,float)) and math.isfinite(v) for v in p) and abs(p[0])<=180 and abs(p[1])<=85 for p in (a,b)):return
        ax,ay=delta(self.center,a);bx,by=delta(self.center,b)
        if max(abs(ax),abs(ay),abs(bx),abs(by))>5000 or math.hypot(bx-ax,by-ay)>3000:return
        self.count+=1
        # Index the actual segment, not a potentially unbounded bounding rectangle.
        n=max(1,math.ceil(math.hypot(bx-ax,by-ay)/20));keys=set()
        for i in range(n+1):
            x=math.floor((ax+(bx-ax)*i/n)/25);y=math.floor((ay+(by-ay)*i/n)/25)
            for dx in (-1,0,1):
                for dy in (-1,0,1):keys.add((mode,x+dx,y+dy))
        if self.references+len(keys)>500000:return
        self.references+=len(keys)
        for key in keys:self.cells[key].append((ax,ay,bx,by,directions))
    def matches(self,mode,p,heading=None):
        x,y=delta(self.center,p);tol=8 if mode=='rail' else 12 if mode=='bus' else 4
        for ax,ay,bx,by,dirs in self.cells.get((mode,math.floor(x/25),math.floor(y/25)),[]):
            u,v=bx-ax,by-ay;den=u*u+v*v
            if den<.01:continue
            f=max(0,min(1,((x-ax)*u+(y-ay)*v)/den))
            if math.hypot(x-ax-u*f,y-ay-v*f)>tol:continue
            if heading is not None and mode=='bus':
                dot=heading[0]*u+heading[1]*v
                if dot>0 and not dirs[0] or dot<0 and not dirs[1]:continue
            return True
        return False
    def continuous(self,mode,a,b):
        d=distance(a,b)
        if d>100:return False
        n=max(1,math.ceil(d/2));h=delta(a,b)
        return all(self.matches(mode,interpolate(a,b,i/n),h if d>.1 else None) for i in range(n+1))

def motion(doc,t,s,shape_stops,at_offset,evidence,mode):
    if mode not in ('bus','rail'):return []
    ts=t['times'];shape=doc['shapes'].get(t['shape'])
    if not shape or len(shape)>10000 or len(shape)*len(ts)>1000000:return []
    match=shape_stops(shape,[doc['stops'][x[1]]['position'] for x in ts],max_error=35)
    if not match:return []
    lengths,offsets=match;out=[]
    # Use the route shape even while stopped, rather than jumping onto a platform.
    for sec in range(61):
        now=s+sec;off=None;station='';pickup=dropoff=False
        for i,(_,sid,a,b) in enumerate(ts):
            if a<=now<=b:
                off=offsets[i];station=sid
                flags=t.get('stopRules',{}).get(str(ts[i][0]),[False,False]);pickup,dropoff=flags;break
            if i+1<len(ts) and b<now<ts[i+1][2]:off=offsets[i]+(offsets[i+1]-offsets[i])*(now-b)/(ts[i+1][2]-b);break
        if off is None:break
        pos=at_offset(shape,lengths,off)
        # Reject apparent high speeds and gaps, including shortcuts across switchbacks.
        if out:
            prev=out[-1];span=off-prev['offset']
            if span<0 or span>(45 if mode=='bus' else 100) or distance(prev['position'],pos)>span+2:break
            # Check intermediate points on the actual shape, not just a straight chord.
            n=max(1,math.ceil(span/2));points=[at_offset(shape,lengths,prev['offset']+span*i/n) for i in range(n+1)]
            if not all(evidence.continuous(mode,a,b) for a,b in zip(points,points[1:])):break
            # The runtime interpolates per second; reject sharply curved chords.
            if span>distance(prev['position'],pos)+2:break
        elif not evidence.matches(mode,pos):break
        sample={'t':sec,'position':pos,'offset':off,'stop':station,'pickup':pickup,'dropoff':dropoff}
        if mode=='rail':
            formation=rail_formation(shape,lengths,off,evidence,at_offset)
            if formation:sample['formation']=formation
        out.append(sample)
    return out if len(out)>=2 else []

def rail_formation(shape,lengths,head,evidence,at_offset,cars=2,car_length=18.,gap=1.,bogie_spacing=12.):
    """Schematic game consist, NOT source's actual consist count. Each bogie follows observed track.
    Positions are center and two bogies per car. Reject if any intervening rail is unverified.
    """
    if not 1<=cars<=8 or not 0<bogie_spacing<car_length or gap<0:return []
    tail=head-(cars-1)*(car_length+gap)-car_length/2
    nose=head+car_length/2
    if tail<0 or nose>lengths[-1]:return []
    n=max(1,math.ceil((nose-tail)/2));points=[at_offset(shape,lengths,tail+(nose-tail)*i/n) for i in range(n+1)]
    if not all(evidence.continuous('rail',a,b) for a,b in zip(points,points[1:])):return []
    return [{'center':at_offset(shape,lengths,head-i*(car_length+gap)), 'frontBogie':at_offset(shape,lengths,head-i*(car_length+gap)+bogie_spacing/2),'rearBogie':at_offset(shape,lengths,head-i*(car_length+gap)-bogie_spacing/2)} for i in range(cars)]
