"""Refine only weak but observable calibrated stereo, in actual pixel space.

This is not super-resolution: no pixel is invented, all correspondences use
independent samples from the two rectified originals. The local curvature,
reciprocal match, image holdout and depth envelope are separate requirements.
"""
import cv2
import numpy as np

def _mean(x):
    return cv2.boxFilter(x,cv2.CV_32F,(7,7),normalize=True,borderType=cv2.BORDER_REFLECT_101)

def _corr(a,avg,energy,b,x,y):
    b0=cv2.remap(b,x,y,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
    avg0=_mean(b0);energy0=np.maximum(0.,_mean(b0*b0)-avg0*avg0)
    return np.clip((_mean(a*b0)-avg*avg0)/np.sqrt(np.maximum(energy*energy0,1.)),-1.,1.)

def _subpix(left,right,d,xx,yy,raw=None):
    a=np.asarray(left,'f4');b=np.asarray(right,'f4')
    avg=_mean(a);energy=np.maximum(0.,_mean(a*a)-avg*avg)
    cov=[]
    for s in (-.5,0.,.5):
        cov.append(_corr(a,avg,energy,b,xx-d+s,yy))
    n0,n1,n2=cov
    k=2*n1-n0-n2
    peak=.25*(n2-n0)/np.maximum(k,.001)
    small=np.abs(peak)<=.43
    # Correlation maximum inside the search bracket rather than at its edge,
    # and directional gradient must be present; repeated/flat patterns do
    # not gain support just because their whole region has similar color.
    score=n1+.5*k*(peak/.5)**2
    grad=_mean(np.abs(cv2.Sobel(a,cv2.CV_32F,1,0,ksize=3)))
    good=(k>.032)&small&(score>=.84)&(energy>=76)&(grad>=20.)&np.isfinite(d)
    good&=(xx-d>=4)&(xx-d<left.shape[1]-5)&(yy>=4)&(yy<left.shape[0]-5)
    if raw is not None:
        # Local gain compression may make otherwise weak sensor noise look
        # strong. Require texture in the raw images independently.
        lr,rr=raw
        lt=_raw_texture(lr);rt=_raw_texture(rr)
        good &= lt & (cv2.remap(rt.astype('f4'),xx-d,yy,cv2.INTER_LINEAR)>=.97)
        good &= (xx>=11)&(xx<left.shape[1]-11)&(xx-d>=11)&(xx-d<left.shape[1]-11)
        if np.any(good):
            # Ambiguity off the central peak still matters, especially on
            # repetitive window patterns that a normalized patch can amplify.
            rival=np.full(d.shape,-1.,'f4')
            for shift in (-7.,-4.,-2.,2.,4.,7.):
                rival=np.maximum(rival,_corr(a,avg,energy,b,xx-d+shift,yy))
            good &= score-rival>.055
    return np.where(good,d-peak,d).astype('f4'),good,score

def _raw_texture(g):
    x=np.asarray(g,'f4');m=_mean(x)
    grad=_mean(np.abs(cv2.Sobel(x,cv2.CV_32F,1,0,ksize=3)))
    # Intensity step in the matching direction, not just colour or darkness.
    return (_mean(x*x)-m*m>=34.)&(grad>=12.)

def _local_gain(g):
    x=cv2.GaussianBlur(np.asarray(g,'f4'),(3,3),.55)
    def box(a):return cv2.boxFilter(a,cv2.CV_32F,(11,11),normalize=True,borderType=cv2.BORDER_REFLECT_101)
    mean=box(x);sigma=np.sqrt(np.maximum(box(x*x)-mean*mean,29.))
    return 128.+43.*np.clip((x-mean)/sigma,-2.4,2.4)

def _reciprocal(left,right,dl,dr,x,y,raw=None):
    L,validL,quality=_subpix(left,right,dl,x,y,raw)
    R,validR,_=_subpix(right,left,dr,x,y,None if raw is None else raw[::-1])
    rx=x-L
    reverse=cv2.remap(R,rx,y,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
    # Require two real support samples for reverse interpolation. A valid
    # sample on just one side of a depth boundary is not sufficient.
    rv=cv2.remap(validR.astype('f4'),rx,y,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
    cycle=np.abs(L+reverse)
    ok=validL&(rv>=.97)&(cycle<=(.30 if raw is not None else .34))
    # Radiometrically recovered pixels carry extra uncertainty; downstream
    # applies the same metric-error and independent-camera checks.
    floor=.165 if raw is not None else .13
    sigma=np.clip(floor+.56*cycle+.19*(1.-quality),floor,.38).astype('f4')
    return L,ok,sigma,cycle

def refine_reciprocal(left,right,dl,dr,*,radiometric=False):
    if dl.shape!=dr.shape or dl.shape!=left.shape or dl.shape!=right.shape or dl.ndim!=2 or dl.size>1_600_000:
        raise ValueError('bounded subpixel arrays')
    y,x=np.indices(dl.shape,dtype='f4')
    primary=_reciprocal(left,right,dl,dr,x,y)
    if not radiometric or np.all(primary[1]):
        return primary
    extra=_reciprocal(_local_gain(left),_local_gain(right),dl,dr,x,y,(left,right))
    add=~primary[1]&extra[1]
    return np.where(add,extra[0],primary[0]),primary[1]|add,np.where(add,extra[2],primary[2]),np.where(add,extra[3],primary[3])
