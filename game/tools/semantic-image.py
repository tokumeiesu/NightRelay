"""Optional local SegFormer inference; evidence only, never authorizes mesh removal.
Use street-level images; aerial/UV atlases are out-of-domain. No model download on import.
Texture recovery requires a separately registered observation of the same surface.
"""
import argparse, json, math, os, hashlib
from pathlib import Path
import numpy as np
from PIL import Image

MAX_PIXELS=4096*4096
VEHICLES={'car','truck','bus','train','motorcycle','bicycle'}
def candidate_mask(logits,labels,threshold=.98):
    a=np.asarray(logits,dtype=np.float32)
    if a.ndim!=3 or not 1<=a.shape[0]<=256 or a.shape[1]*a.shape[2]>MAX_PIXELS or not np.isfinite(a).all() or not .98<=threshold<=1: raise ValueError('invalid logits')
    winner=a.argmax(axis=0); maximum=a.max(axis=0); denominator=np.exp(a-maximum).sum(axis=0); prob=1/denominator
    classes=[i for i in range(a.shape[0]) if str(labels.get(i,labels.get(str(i),''))).lower() in VEHICLES]
    return np.isin(winner,classes)&(prob>=threshold),prob

class ResidentInference:
    """One model per worker; release all device memory when the worker exits."""
    def __init__(self,model_dir,device='cpu'):
        import torch
        from transformers import AutoImageProcessor,SegformerForSemanticSegmentation
        root=Path(model_dir).resolve(strict=True)
        if not root.is_dir():raise ValueError('local model directory required')
        self.torch=torch;self.device=device
        self.processor=AutoImageProcessor.from_pretrained(str(root),local_files_only=True,trust_remote_code=False)
        self.model=SegformerForSemanticSegmentation.from_pretrained(str(root),local_files_only=True,use_safetensors=True).to(device).eval()
    def __call__(self,image):
        with self.torch.inference_mode():
            inputs=self.processor(images=image,return_tensors='pt')
            result=self.model(**{k:v.to(self.device) for k,v in inputs.items()}).logits[0].float().cpu().numpy()
        return candidate_mask(result,self.model.config.id2label)

def infer(image,model_dir,device='cpu'):
    return ResidentInference(model_dir,device)(image)

def recover_texture(original,reference,vehicle_mask,reference_road_mask,protected_mask,registration):
    """Copy only observed pixels from an independently registered road photograph.
    Registration certificate is input evidence, NOT an estimated transform from this tool.
    """
    if registration.get('independent') is not True or registration.get('sameSurface') is not True or registration.get('rightsConfirmed') is not True: raise ValueError('unverified reference')
    error=registration.get('maxErrorPixels')
    if not isinstance(error,(int,float)) or not math.isfinite(error) or not 0<=error<=.5: raise ValueError('registration uncertainty')
    a,b=np.asarray(original),np.asarray(reference)
    if a.dtype!=np.uint8 or b.dtype!=np.uint8 or a.shape!=b.shape or a.ndim!=3 or a.shape[2]!=3 or a.shape[0]*a.shape[1]>MAX_PIXELS: raise ValueError('image mismatch')
    masks=[np.asarray(x) for x in (vehicle_mask,reference_road_mask,protected_mask)]
    if any(x.shape!=a.shape[:2] or x.dtype!=np.bool_ for x in masks):raise ValueError('mask mismatch')
    selected=masks[0]&masks[1]&~masks[2]
    out=a.copy();out[selected]=b[selected]
    return out,selected

def load_rgb(path):
    with Image.open(path) as im:
        if im.width*im.height>MAX_PIXELS:raise ValueError('image too large')
        return im.convert('RGB')

def main():
    p=argparse.ArgumentParser();p.add_argument('image');p.add_argument('model_dir');p.add_argument('output');p.add_argument('--device',default='cpu',choices=['cpu','cuda','mps']);a=p.parse_args()
    image=load_rgb(a.image);mask,confidence=infer(image,a.model_dir,a.device)
    # Exclusive creation; originals never overwritten. Candidate labels are not certified evidence.
    with open(a.output,'xb') as f:np.savez_compressed(f,candidate=mask,confidence=confidence,sourceShape=np.array([image.height,image.width]),imageSha256=hashlib.sha256(Path(a.image).read_bytes()).hexdigest(),independent=False,driveAuthorized=False)
if __name__=='__main__':main()
