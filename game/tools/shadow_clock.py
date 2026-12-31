"""Recover solar time independently of any target building's unknown height."""
import math
import numpy as np

def date_fit(frame, grey, terrain, blocked, span):
    anchors=frame.get('anchors',[])
    clocks=frame.get('clockGrid',[])
    if len(anchors)<3 or not clocks:return None
    left,top,sc=frame['transform']
    hh,ww=grey.shape
    px=max(frame['gsd'],span*sc/min(hh,ww))
    radius=max(px*.9,.38)
    def image(q):
        v=(q-[left,top])/sc
        if np.any(v<.005) or np.any(v>=.995):return None
        x=grey[(v[:,1]*hh).astype(int),(v[:,0]*ww).astype(int)]
        return x if np.isfinite(x).all() else None
    def measure(anchor,d,tan):
        ring=np.array(anchor['ring']);height=anchor['height']
        topidx=np.argmax(ring@d)
        if len(ring)>1:
            a,b=ring[topidx],ring[(topidx+1)%len(ring)]
            c=ring[(topidx-1)%len(ring)]
            if b@d<c@d:b=c
            if abs((a-b)@d)*span>max(1.,px*2):return None
            root=(a+b)/2
            if np.linalg.norm(a-b)*span<px*3:return None
        else:root=ring[0]
        z0=terrain(root)
        if z0 is None:return None
        length=height/tan
        for _ in range(4):
            if not radius*5<length<80:return None
            z1=terrain(root+d*length/span)
            if z1 is None:return None
            length=(height+z0-z1)/tan
        if not radius*5<length<80:return None
        if blocked(root+np.linspace(radius,length+3*radius,12)[:,None]*d/span,anchor['ringIndex']):return None
        # A complete same-ray shadow from the caster to the tip and bright
        # continuation afterwards; two bright side samples break dark-road aliases.
        deltas=np.array([-.0,.20,.45,.68, .88])*length+radius*.8
        ends=np.array([-2.,-1.,0.,1.,2.,3.])*radius+length
        pts=root+np.r_[deltas,ends][:,None]*d/span
        expected=height+z0-tan*np.r_[deltas,ends]
        for dd,ex in zip(deltas[1:4],expected[1:4]):
            g=terrain(root+dd*d/span)
            if g is None or g>ex+max(.3,px*tan):return None
        values=image(pts)
        if values is None:return None
        low=float(np.median(values[:5])); edge=values[5:]; hi=float(np.median(edge[-2:]))
        contrast=hi-low
        if contrast<max(20.,.22*hi) or np.max(values[:5])>low+.64*contrast:return None
        j=next((i for i in range(1,5) if edge[i-1]<low+.50*contrast and edge[i]>=low+.50*contrast),None)
        if j is None:return None
        offset=(ends[j]+ends[j-1])/2-length
        if abs(offset)>radius*1.55:return None
        side=np.array([-d[1],d[0]])
        width=max(px*4.5,float(np.ptp(ring@side))*span*.66)
        flank=image(root+np.array([length*.55,length*.75])[:,None]*d/span+width*side/span)
        opposite=image(root+np.array([length*.55,length*.75])[:,None]*d/span-width*side/span)
        if flank is None or opposite is None or max(float(np.median(flank)),float(np.median(opposite)))<low+.42*contrast:return None
        return .70*max(0.,1.-abs(offset)/(radius*1.8))+.30*min(1.,contrast/75.)
    # Holdout is selected in JS from immutable IDs, never chosen post-score.
    train=[a for a in anchors if not a['holdout']]
    review=[a for a in anchors if a['holdout']]
    if len(train)<2 or not review:return None
    eligible=[];evaluated=0
    for m,az,el in clocks:
        theta=math.radians(az);d=np.array([-math.sin(theta), math.cos(theta)])
        tan=math.tan(math.radians(el))
        vals=[measure(a,d,tan) for a in train]
        witnessed=[v for v in vals if v is not None]
        if len(witnessed)<max(2,math.ceil(.57*len(train))):continue
        evaluated+=1
        eligible.append((len(witnessed),round(float(np.mean(witnessed)),5),m,az,el))
    if not eligible:return {'state':'no-consensus','anchors':len(anchors),'trainingCandidates':evaluated}
    best=max(eligible)
    similar=sorted(v for v in eligible if v[0]>=best[0] and v[1]>=best[1]-.13)
    lo,hi=min(x[2] for x in similar),max(x[2] for x in similar)
    # Do not let the holdout select the winning interval; it can only reject.
    if hi-lo>18:return {'state':'ambiguous','anchors':len(anchors),'minutes':[lo,hi],'trainingCandidates':evaluated}
    _,_,m,az,el=best
    theta=math.radians(az);d=np.array([-math.sin(theta),math.cos(theta)])
    checks=[measure(a,d,math.tan(math.radians(el))) for a in review]
    passed=sum(int(q is not None and q>=.42) for q in checks)
    if passed<max(1,math.ceil(len(review)*.5)):
        return {'state':'held-out-rejected','anchors':len(anchors),'minutes':[lo,hi],'trainingCandidates':evaluated,'heldOut':len(review),'heldOutPassed':passed}
    return {'state':'held-out-verified','anchors':len(anchors),'minutes':[lo,hi],'minute':m,'sun':[az,el],
            'trainingMatches':best[0],'heldOut':len(review),'heldOutPassed':passed}
