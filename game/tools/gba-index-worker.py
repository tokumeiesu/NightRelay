"""Independent index process. No network. OS lock prevents simultaneous writers.
Only finished SQLite files are visible to the game; restart after interruption is safe.
"""
import os, sys, time, json, traceback
from pathlib import Path
from importlib.util import spec_from_file_location, module_from_spec
spec=spec_from_file_location('nc_source',Path(__file__).with_name('nc-source.py'));nc=module_from_spec(spec);spec.loader.exec_module(nc)
def index(p,h,db):
    db.parent.mkdir(parents=True,exist_ok=True)
    with open(str(db)+'.lock','a+b') as lock:
        lock.seek(0);lock.write(b'0');lock.flush();lock.seek(0)
        try:
            if os.name=='nt':
                import msvcrt;msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
            else:
                import fcntl;fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except OSError:return False
        if db.is_file() and db.stat().st_mtime_ns>=max(p.stat().st_mtime_ns,h.stat().st_mtime_ns):return True
        print('Indexing '+str(p),flush=True);nc.prepare_gba(p,h,db);marker=db.parent/'revision.ready';tmp=db.parent/(db.name+'.ready.tmp');tmp.write_text(str(time.time_ns()));os.replace(tmp,marker);print('Ready '+str(db),flush=True);return True
if __name__=='__main__':
    index(*map(Path,sys.argv[1:4]))
