from pathlib import Path
import runpy
import numpy as np
s=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
raw,contrast=s['coherent_fold'],s['contrast_fold']
weak=np.full((18,9,3),90.);weak[:,4:]+=8
unchanged=weak.copy()
assert raw(weak)<7<=contrast(weak)
assert np.array_equal(weak,unchanged)
noisy=90+np.random.default_rng(424).normal(0,2,weak.shape)
assert contrast(noisy)<7
shadow=np.broadcast_to(np.linspace(90,98,9)[None,:,None],weak.shape)
assert contrast(shadow)<7
short=weak.copy();short[:6]=90;short[12:]=90
assert contrast(short)<7
print('PASS weak continuous fold, original pixels unchanged; short mark, broad shadow and random noise rejected')

