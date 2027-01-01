"""Visibility-gated atlas of native rectified reference-photo pixels.

The input image is already camera-rectified. RGB bytes for accepted pixels
are copied exactly (no exposure changes, smoothing, generated materials, or
atlas resampling). The fourth channel is a binary visibility confidence.
Outside those samples, downstream must keep the measured vertex-color mesh.
"""
import numpy as np

BASIS='rectified-verified-reference-v1'
MIN_FRACTION=.68
MIN_TRIANGLE_PIXELS=16
MIN_FINE_PIXELS=6
MIN_TEXEL_COUNT=200


def with_photo(mesh,positions,camera_depth,image,verified_depth,verified,save_texture):
    if save_texture is None:
        return mesh
    uv=np.asarray(positions,dtype='i4')
    z=np.asarray(camera_depth,dtype='f8')
    im=np.asarray(image)
    h,w=verified.shape
    if (im.shape!=(h,w,3) or im.dtype!=np.uint8 or not 48<=w<=1600 or
        not 48<=h<=1600 or h*w>1_600_000 or verified_depth.shape!=(h,w) or
        not len(uv) or uv.shape!=(len(z),2) or not np.isfinite(z).all() or
        not np.all(z>.2) or not np.all(z<10000.)):
        return mesh
    lo=np.maximum(0,uv.min(axis=0)-2)
    hi=np.minimum([w,h],uv.max(axis=0)+3)
    crop_w,crop_h=hi-lo
    if min(crop_w,crop_h)<8:
        return mesh
    visible=np.zeros((crop_h,crop_w),bool)
    faces=[]
    ids=np.asarray(mesh['triangles'],dtype='i4')
    for k,tri in enumerate(ids):
        points=uv[tri]
        lower=points.min(axis=0)
        upper=points.max(axis=0)
        # Limit each dense witness search independently; malformed large
        # triangles cannot allocate memory proportional to a full-batch RGB.
        if np.prod(upper-lower+1)>24000:
            continue
        a,b,c=points
        p,q=b-a,c-a
        det=p[0]*q[1]-p[1]*q[0]
        if abs(det)<4:
            continue
        yy,xx=np.mgrid[lower[1]:upper[1]+1,lower[0]:upper[0]+1]
        dx,dy=xx-a[0],yy-a[1]
        u=(dx*q[1]-dy*q[0])/det
        v=(p[0]*dy-p[1]*dx)/det
        inside=(u>=-1.e-6)&(v>=-1.e-6)&(u+v<=1.+1.e-6)
        tested=int(np.count_nonzero(inside))
        fine=abs(det)<12 or tested<MIN_TRIANGLE_PIXELS
        if tested<MIN_FINE_PIXELS:
            continue
        xx=xx[inside];yy=yy[inside];u=u[inside];v=v[inside]
        # Pinhole perspective inverse-depth plane; its affine derivatives
        # let us validate a complete one-pixel filter neighborhood as well.
        ia,ib,ic=1./z[tri]
        gradient=np.array([((ib-ia)*q[1]-(ic-ia)*p[1])/det,
                           ((ic-ia)*p[0]-(ib-ia)*q[0])/det])
        inverse=ia+(ib-ia)*u+(ic-ia)*v
        keep=(xx>0)&(xx<w-1)&(yy>0)&(yy<h-1)&(inverse>0)
        # The mesh's coarse geometric checks are looser. Full-resolution
        # transfer is used only where it follows the verified surface.
        tolerance=float(np.clip(.040+.0030*np.mean(z[tri]),.06,.42))
        with np.errstate(divide='ignore',invalid='ignore'):
            for j in (-1,0,1):
                for i in (-1,0,1):
                    xs=np.clip(xx+i,0,w-1);ys=np.clip(yy+j,0,h-1)
                    depth_inv=inverse+i*gradient[0]+j*gradient[1]
                    error=abs(verified_depth[ys,xs]-1./depth_inv)
                    keep&=verified[ys,xs]&(depth_inv>0)&np.isfinite(error)&(error<=tolerance)
        # A small reconstructed fragment can use exact source pixels too,
        # but every interior sample needs all nine independent depth taps.
        # This does not manufacture new color, new geometry, or fringe pixels.
        if fine and not keep.all() or not fine and keep.sum()<max(MIN_TRIANGLE_PIXELS,MIN_FRACTION*len(keep)):
            continue
        visible[yy[keep]-lo[1],xx[keep]-lo[0]]=True
        faces.append(k)
    support=int(visible.sum())
    if len(faces)<4 or support<MIN_TEXEL_COUNT:
        return mesh
    # A separate window preserves all original photograph bytes for proven
    # pixels. No original inputs or existing survey atlas are overwritten.
    photo=np.zeros((*visible.shape,4),dtype=np.uint8)
    view=im[lo[1]:hi[1],lo[0]:hi[0]]
    photo[visible,:3]=view[visible]
    photo[visible,3]=255
    if save_texture(photo) is not True:
        return mesh
    mesh.update(textureBasis=BASIS,textureSize=[int(crop_w),int(crop_h)],
                textureWindow=[int(lo[0]),int(lo[1]),int(crop_w),int(crop_h)],
                sourceSize=[w,h],texturePixels=support,texturedFaces=faces,
                uv=((uv-lo+.5)/np.array([crop_w,crop_h])).tolist(),
                uvDepth=z.tolist())
    return mesh
