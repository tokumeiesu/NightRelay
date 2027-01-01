"""Bounded, visibility-aware exposure matching for RPC surface textures.

A texel stores one observation, never an average of different windows or edges.
Only a supported secondary view is transformed to the original reference colour.
"""
import itertools
import numpy as np


def native_count(p):
    x,y=np.rint(p).astype(np.int64).T
    return np.unique((y<<12)|x).size


def halo(mask):
    out=mask.copy()
    out[1:]|=mask[:-1];out[:-1]|=mask[1:]
    out[:,1:]|=mask[:,:-1];out[:,:-1]|=mask[:,1:]
    return out


def unclipped(c):
    return (c.min(-1)>7)&(c.max(-1)<248)


def exposure(a,b,common,px,py,area):
    """Estimate common gain + small channel offsets (b → a), held-out validated."""
    lit=common&unclipped(a)&unclipped(b)
    # Native sample diversity matters even if the atlas oversamples the image.
    if lit.sum()<max(120,.16*area):return None
    if min(native_count(px[lit]),native_count(py[lit]))<48:return None
    # A colour fit based on one small patch (e.g. a window or shadow) is unsafe.
    y,x=np.indices(lit.shape)
    ys,xs=np.nonzero(lit)
    if np.ptp(xs)<.23*lit.shape[1] or np.ptp(ys)<.23*lit.shape[0]:return None
    # Block hold-out between disjoint image areas, not alternating oversampled texels.
    train=lit&((x//6+y//6)%2==0)
    valid=lit&~train
    if train.sum()<45 or valid.sum()<45:return None
    va,vb=a[valid],b[valid]
    baseline=float(np.median(np.max(abs(va-vb),axis=1)))
    if baseline<3.5:return None
    u,v=b[train],a[train]
    u10,u90=np.percentile(u.mean(1),[10,90])
    v10,v90=np.percentile(v.mean(1),[10,90])
    if min(u90-u10,v90-v10)<23:return None
    gain=(v90-v10)/(u90-u10)
    bias=np.median(v-u*gain,axis=0)
    # Two bounded robust refinements, rejecting displaced edges/shadow bands.
    for _ in range(2):
        err=np.max(abs(v-u*gain-bias),axis=1)
        use=err<=max(4.,float(np.quantile(err,.74)))
        uc,vc=u[use],v[use]
        d=uc-uc.mean(0)
        power=float(np.sum(d*d))
        if power<1.:return None
        gain=float(np.sum(d*(vc-vc.mean(0)))/power)
        bias=np.median(vc-uc*gain,axis=0)
    # Reject violent corrections or different apparent pigments (materials,
    # occlusion or strongly different illumination), rather than bleaching.
    if not (.79<=gain<=1.27 and np.max(abs(bias))<=34 and np.ptp(bias)<=12):return None
    corr=float(np.corrcoef(a[valid].mean(1),b[valid].mean(1))[0,1])
    err=np.max(abs(a-(b*gain+bias)),axis=-1)
    if not np.isfinite(corr) or corr<.86:return None
    passed=valid&(err<12)
    if passed.sum()<.73*valid.sum() or np.median(err[valid])>6.5:return None
    # In every substantially seen region, at least half must corroborate.
    for yy,xx in itertools.product(range(3),repeat=2):
        q=(y*3//lit.shape[0]==yy)&(x*3//lit.shape[1]==xx)&valid
        if q.sum()>=32 and passed[q].mean()<.50:return None
    if np.median(err[valid])>=.66*baseline:return None
    return gain,bias


def combine(pulls,inside,reference=0,independent=None):
    """Pick a common per-face reference and fill independently visible gaps."""
    # Pull records: colour, exact visibility, native pixel position, incidence,
    # camera index, geometric strength, eligible as sole observation.
    edges={}
    votes=np.zeros(len(pulls))
    area=int(inside.sum())
    for i,(a,aa,px,*_) in enumerate(pulls):
        for j,(b,bb,py,*_) in enumerate(pulls[:i]):
            both=aa&bb
            model=exposure(a,b,both,px,py,area)
            corrected=b if model is None else b*model[0]+model[1]
            delta=np.max(abs(a-corrected),axis=-1)
            # Displaced sharp edges leave a disagreement halo in atlas space.
            # It bars local corroboration and expansion into nearby holes.
            bad=both&(delta>19)
            threshold=11 if model is not None else 12
            agree=both&(delta<=threshold)&~halo(bad)
            evidence=0.
            independent_pair=independent is None or independent[pulls[i][4],pulls[j][4]]
            if (independent_pair and agree.sum()>=max(24,.16*area) and agree.sum()>=.56*both.sum() and
                    min(native_count(px[agree]),native_count(py[agree]))>=21):
                evidence=agree.sum()/area
                votes[i]+=evidence;votes[j]+=evidence
            edges[i,j]=(model,agree,halo(halo(bad)),evidence)
    origin=sorted(range(len(pulls)),key=lambda i:(votes[i]>=.20,pulls[i][-2]*(1+.45*votes[i]),-pulls[i][4]),reverse=True)
    if reference:origin.sort(key=lambda i:pulls[i][4]+1!=reference)
    rgb=np.zeros((*inside.shape,3))
    chosen=np.zeros(inside.shape,'u1')
    if not origin:return rgb,chosen>0,chosen,chosen>0,0,0

    def linked(i,j):
        model,agree,bad,ev=edges[max(i,j),min(i,j)]
        if model is not None and i<j:
            # Stored map j(lower index) → i(higher); invert on the other path.
            gain,bias=model
            model=(1./gain,-bias/gain)
        return model,agree,bad,ev

    ref=origin[0]; normalized=0; primary_used=False
    ref_visible=pulls[ref][1]
    for i in origin:
        c,ok,_,_,number,strength,single=pulls[i]
        proven=np.zeros(inside.shape,bool)
        for j in origin:
            if i!=j and (independent is None or independent[number,pulls[j][4]]):proven|=linked(i,j)[1]
        wins=ok&(chosen==0)&(single|proven)
        if i==ref:
            # When two comparable observations disagree and neither is
            # corroborated, leave the texel unobserved (e.g. a transient).
            peers=np.zeros(inside.shape,bool)
            for j in origin[1:]:
                if pulls[j][-1] and pulls[j][-2]*1.40>=strength:
                    if independent is None or independent[number,pulls[j][4]]:
                        peers|=pulls[j][1]
                    else:
                        # Compatible same-direction overlap keeps the sole
                        # best source; divergent overlap still blocks it.
                        peers|=pulls[j][1]&~linked(i,j)[1]
            wins&=~peers|proven|(votes[ref]>=.20)
            rgb[wins]=c[wins]
            primary_used=bool(wins.any())
        else:
            model,agree,near_conflict,_=linked(ref,i)
            if not primary_used:model=None
            wins&=~near_conflict
            # If no trusted overlap explains a contradiction, an alternative
            # cannot replace an already visible reference pixel.
            wins&=~ref_visible|agree|((votes[i]>=.20)&proven&(votes[ref]<.20))
            if model is None:
                rgb[wins]=c[wins]
            else:
                use=wins&unclipped(c)
                rgb[use]=np.clip(c[use]*model[0]+model[1],0,255)
                if use.any():normalized|=1<<number
                # Clipped secondary pixels cannot be recoloured reliably.
                wins&=~halo(ref_visible)|use
                rgb[wins&~use]=c[wins&~use]
        chosen[wins]=1<<number

    # Evidence states which cameras corroborated *this exact texel*. It
    # does not imply that their colours were averaged into the result.
    owners=chosen.copy()
    for (i,j),(_,agree,_,_) in edges.items():
        oi,oj=pulls[i][4],pulls[j][4]
        if independent is not None and not independent[oi,oj]:continue
        a,b=1<<oi,1<<oj
        if independent is None:
            chosen[agree&(owners==a)]|=b
            chosen[agree&(owners==b)]|=a
        else:
            conflicts=lambda cam:sum(1<<k for k,eligible in enumerate(independent[cam]) if not eligible)
            chosen[agree&(owners==a)&((chosen&conflicts(oj))==0)]|=b
            chosen[agree&(owners==b)&((chosen&conflicts(oi))==0)]|=a
    reference=pulls[ref][4]+1 if primary_used else 0
    return rgb,chosen>0,chosen,(chosen&(chosen-1))!=0,reference,normalized

