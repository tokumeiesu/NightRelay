"""Bounded local view graph for registered original RPC exposures.
A view can be selected only as a member of a clique of independently angled,
corroborating image pairs. No rendered mosaic or estimated camera input.
"""
from itertools import combinations
import numpy as np


def angle_cliques(pairs):
    """Cache up to 247 nonempty view hypotheses before plane sweeping."""
    names={tuple(sorted(edge)): i for i,edge in enumerate(pairs)}
    cameras=sorted({cam for edge in pairs for cam in edge})
    out=[]
    for n in range(2,len(cameras)+1):
        for ids in combinations(cameras,n):
            edges=[names.get(e) for e in combinations(ids,2)]
            if any(p is None for p in edges):continue
            out.append((sum(1<<i for i in ids),len(ids),edges))
    return out

def geometry_cliques(displacements):
    """Use height-dependent motion in a common patch basis (not image lookalikes).

    A strong pair retains the historical >=2 px sweep baseline. A weak
    edge must still span >=0.80 px at sweep resolution. An all-weak group
    needs at least four non-repeated look directions and groupwise positional
    information, measured as RMS spread times sqrt(number of views).
    """
    vectors=np.asarray(displacements,dtype='f8')
    distance=np.linalg.norm(vectors[:,None]-vectors[None,:],axis=2)
    pairs=[(a,b) for a,b in combinations(range(len(vectors)),2) if distance[a,b]>=.80]
    lengths=np.asarray([distance[a,b] for a,b in pairs])
    result=[]
    for bits,n,idx in angle_cliques(pairs):
        ds=lengths[idx]
        weak=bool(ds.max()<2.)
        energy=float(np.sqrt(np.sum(ds**2)/n))
        if weak and (n<4 or energy<1.8):continue
        result.append((bits,n,idx,weak))
    return pairs,result


def vote(scores, cliques, multi=True, weak_scores=None, temporal=False):
    """Return local peak scores, exactly which cameras voted and cardinalities.

    Every edge must pass the floor in a 3+ clique; two agreeing projections
    cannot artificially bless an incompatible third. A larger set earns a
    bounded advantage when photometric agreement is comparable.
    """
    shape=scores[0].shape
    utility=np.full(shape,-1.,'f4'); mask=np.zeros(shape,'u1'); count=np.zeros(shape,'u1')
    for hypothesis in cliques:
        bits,n,idx=hypothesis[:3]
        weak=len(hypothesis)>3 and hypothesis[3]
        if n==2:
            q=scores[idx[0]]
            valid=q>(.745 if multi else .72)
        else:
            # Iteration avoids allocating up to 15x plane for each clique.
            bank=weak_scores if weak and weak_scores is not None else scores
            selected=[bank[i] for i in idx]
            lo=np.minimum.reduce(selected)
            q=np.add.reduce(selected)*(1./len(idx))
            valid=(lo>(.80 if temporal else .83 if weak else .685))&(q>(.86 if temporal else .89 if weak else .735))
            q=.66*q+.34*lo+.055+.032*(n-3)
            # Don't let a cluster of small angle changes override a clear
            # strong-baseline hypothesis solely by cardinality.
            if weak:q-=.105+.018*(n-4)
        better=valid&((q>utility+1.e-6)|((abs(q-utility)<=1.e-6)&(n>count)))
        utility[better]=q[better];mask[better]=bits;count[better]=n
    return utility,mask,count


def agreed_stereo(evidence,peak,color,mean_box,weak=None,temporal=False):
    """Use 3+ agreements where strong, preserve clear 2-photo estimates.

    Near adjacent bins describe the same discrete peak. A larger separation
    must have a meaningful score margin. A lone nonlocal winner is rejected.
    Never fills geometrically unobserved/ambiguous holes.
    """
    winner=np.argmax(evidence,axis=0)
    best=peak[0]
    views=peak[1]
    delta=np.abs(np.arange(len(evidence))[:,None,None]-winner[None])
    alt=np.max(np.where(delta>1,evidence,-2),axis=0)
    margin=np.where(views>=3,.038,.057)
    keep=(views>=2)&(best-alt>margin)&(winner>0)&(winner<len(evidence)-1)
    if temporal:
        # Stable, independently supported historical measurements must also
        # have credible neighboring projected heights. A silhouette edge or
        # the projected ghost of a replaced object does not qualify.
        keep=(views>=3)&(best-alt>.042)&(winner>0)&(winner<len(evidence)-1)
        near=np.zeros(keep.shape,'u1')
        h,w=winner.shape
        p=np.pad(winner,1,mode='edge');k=np.pad(keep,1)
        for i,j in ((0,0),(0,1),(0,2),(1,0),(1,1),(1,2),(2,0),(2,1),(2,2)):
            near+=(np.abs(winner-p[i:i+h,j:j+w])<=1)&k[i:i+h,j:j+w]
        keep&=near>=7
    elif weak is not None and weak.any():
        # Weak parallax needs a genuine peak, not a narrow quantization
        # margin. Check separated hypotheses and coherent local depth.
        distant=np.max(np.where(delta>2,evidence,-2),axis=0)
        keep=np.where(weak,(views>=4)&(best-distant>.030)&(winner>0)&(winner<len(evidence)-1),keep)
        neighbours=mean_box(keep,1)
        near=np.zeros(keep.shape,'u1')
        pad=np.pad(winner,1,mode='edge')
        okpad=np.pad(keep,1,mode='edge')
        h,w=winner.shape
        for dy in range(3):
            for dx in range(3):
                near+=(np.abs(winner-pad[dy:dy+h,dx:dx+w])<=1)&okpad[dy:dy+h,dx:dx+w]
        keep&=np.where(weak,(near>=7)&(neighbours>.75),neighbours>.54)
    else:
        keep&=mean_box(keep,1)>.54
    return winner,keep,np.where(keep,views,0),np.where(keep[:,:,None],color,0).astype('u1')
