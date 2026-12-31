"""Local facade depth from paired oblique observations.

Offsets are metres along the outward wall normal, never geodetic heights.
The border is fixed; unknown cells and isolated coincidences stay flat.
"""
import itertools
import numpy as np

COLS=8
ROWS=6
DEPTHS=(0.,-.4,.4,-.8,.8,-1.2,1.2)

def _unique(pos):
    x,y=np.rint(pos).astype(np.int64).T
    return np.unique((y<<12)|x).size

def _pull(view,xyz,face):
    color,valid,pixels=view.pull(xyz,face,2.7)
    grey=color.mean(-1)
    valid&=(grey>10.)&(grey<247.)
    return color,valid,pixels

def _pair(views,xyz,face,incidence,independent=None):
    options={}
    for i,(view,cos) in enumerate(zip(views,incidence)):
        if cos<.30:continue
        rgb,valid,pixels=_pull(view,xyz,face)
        if valid.mean()>.42:
            options[i]=(rgb,valid,pixels)
    selected=None
    for i,j in itertools.combinations(options,2):
        if independent is not None and not independent[i,j]:continue
        a,m,af=options[i];b,n,bf=options[j]
        common=m&n
        if common.mean()<.43:continue
        if min(_unique(af[common]),_unique(bf[common]))<75:continue
        offset=np.clip(np.median((a-b)[common],axis=0),-15,15)
        cost=np.mean(abs(a-b-offset),axis=-1)
        # Choose one real pair for the entire sweep. Switching cameras at
        # every hypothesis would turn missing data into a false improvement.
        key=(float(np.median(cost[common]))+(1-common.mean())*5,i,j)
        if selected is None or key<selected[0]:
            selected=(key,i,j,offset,cost,common,(a+b)*.5)
    return selected

def _grid_from_cells(cells):
    live=abs(cells)>=.35
    keep=np.zeros(cells.shape,bool)
    visited=np.zeros(cells.shape,bool)
    for y,x in zip(*np.nonzero(live)):
        if visited[y,x]:continue
        sign=np.sign(cells[y,x])
        stack=[(y,x)];visited[y,x]=True;part=[]
        while stack:
            v,u=stack.pop();part.append((v,u))
            for j,i in ((v-1,u),(v+1,u),(v,u-1),(v,u+1)):
                if 0<=j<ROWS and 0<=i<COLS and not visited[j,i] and live[j,i] and np.sign(cells[j,i])==sign:
                    stack.append((j,i));visited[j,i]=True
        if len(part)>=3:
            q,p=np.array(part).T
            if np.ptp(q)+np.ptp(p)>=2:keep[q,p]=True
    # An almost wall-wide disparity commonly means a bad footprint or
    # registration, not balconies or facade relief.
    if not keep.any() or keep.sum()>.80*ROWS*COLS:return None
    vertex=np.zeros((ROWS+1,COLS+1))
    for y in range(1,ROWS):
        for x in range(1,COLS):
            idx=np.s_[y-1:y+1,x-1:x+1]
            values=cells[idx][keep[idx]]
            if len(values)>=2 and np.all(np.sign(values)==np.sign(values[0])):
                # Taper toward the unsupported boundary instead of
                # extending a projection to an unobserved neighbour.
                vertex[y,x]=np.median(values)*min(1.,len(values)/3.)
    if not (abs(vertex)>=.23).any():return None
    return np.round(vertex,2),keep

def depth_at(grid,u,v):
    # Piecewise linear on exactly the same two triangles as the UE mesh.
    a=np.clip(u,0,1)*COLS;b=np.clip(v,0,1)*ROWS
    x=np.minimum(a.astype(int),COLS-1);y=np.minimum(b.astype(int),ROWS-1)
    f,g=a-x,b-y
    low=grid[y,x];high=grid[y+1,x+1]
    return np.where(f>=g,(1-f)*low+(f-g)*grid[y,x+1]+g*high,
                    (1-g)*low+(g-f)*grid[y+1,x]+f*high)

def localized(views,xyz,face,incidence,normal,span,u,v,independent=None):
    saw=_pair(views,xyz,face,incidence,independent)
    if saw is None:return None
    _,i,j,bias,base,valid,colour=saw
    if np.std(colour[valid].mean(1))<8.5:return None
    direction=normal/np.array([span,span,1.])
    cs=np.minimum((u*COLS).astype(int),COLS-1)
    rs=np.minimum((v*ROWS).astype(int),ROWS-1)
    regions=[]
    for row in range(ROWS):
        for col in range(COLS):
            q=(cs==col)&(rs==row)
            valid_q=q&valid
            if valid_q.sum()<.58*q.sum() or np.std(colour[valid_q].mean(1))<5.7:continue
            regions.append((row,col,q,valid_q))
    if len(regions)<6:return None
    all_scores=np.zeros((len(DEPTHS),ROWS,COLS))
    for k,d in enumerate(DEPTHS[1:],1):
        moved=xyz+d*direction
        a,ok1,p1=_pull(views[i],moved,face)
        b,ok2,p2=_pull(views[j],moved,face)
        c=np.mean(abs(a-b-bias),axis=-1)
        for row,col,_,valid_q in regions:
            same=valid_q&ok1&ok2
            if same.sum()<max(12,.75*valid_q.sum()):continue
            if min(_unique(p1[same]),_unique(p2[same]))<8:continue
            gain=base[same]-c[same]
            med=float(np.median(gain)); total=float(np.median(base[same]))
            if med<max(1.55,.22*total) or np.mean(gain>.5)<.63:continue
            all_scores[k,row,col]=med-abs(d)*.2
    cell=np.zeros((ROWS,COLS))
    for row,col,q,_ in regions:
        scores=all_scores[:,row,col]
        winner=int(np.argmax(scores));depth=DEPTHS[winner]
        if winner==0:continue
        separate=[s for shift,s in zip(DEPTHS,scores) if abs(depth-shift)>.6]
        if separate and scores[winner]-max(separate)<.75:continue
        cell[row,col]=depth
    result=_grid_from_cells(cell)
    if result is None:return None
    grid,keep=result
    offset=depth_at(grid,u,v)
    moved=xyz+offset[...,None]*direction
    a,v1,_=_pull(views[i],moved,face)
    b,v2,_=_pull(views[j],moved,face)
    selected=keep[rs,cs]&valid&(abs(offset)>=.22)
    both=selected&v1&v2
    if both.sum()<max(30,.64*selected.sum()):return None
    delta=base[both]-np.mean(abs(a-b-bias),axis=-1)[both]
    if np.median(delta)<.85 or (delta>.3).mean()<.62:return None
    bits=sum(1<<(int(y)*COLS+int(x)) for y,x in zip(*np.nonzero(keep)))
    binding={'depthGrid':grid.ravel().tolist(),'depthMask':f'{bits:012x}',
        'depthViews':(1<<i)|(1<<j),'depthEvidence':'paired-rpc-facade-disparity'}
    return binding,moved

