"""Verified checkpoints for completed native and UE plugin build stages.
Only reuse a completed stage with exact input identity and all output hashes.
"""
import hashlib
import json
import pathlib
import re
import os
import uuid


def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1024*1024),b''): h.update(b)
    return h.hexdigest()


def inventory(root):
    if not root.is_dir() or root.is_symlink() or getattr(root,'is_junction',lambda:False)(): raise RuntimeError('Checkpoint directory missing or linked')
    result={}
    for p in sorted(root.rglob('*')):
        if p.is_symlink() or getattr(p,'is_junction',lambda:False)(): raise RuntimeError('Linked checkpoint entry: '+str(p))
        if p.is_file(): result[p.relative_to(root).as_posix()]=digest(p)
        elif not p.is_dir(): raise RuntimeError('Invalid checkpoint entry')
    if not result: raise RuntimeError('Empty checkpoint')
    return result


def identity(recipe, engine, raw, compiler, env, instance, cmake, ninja):
    def tool(p):
        p=pathlib.Path(p).resolve()
        return [str(p),digest(p) if p.is_file() else None]
    data=[recipe,str(engine.resolve()),hashlib.sha256(raw).hexdigest(),str(compiler.resolve()),
          tool(compiler/'bin/Hostx64/x64/cl.exe'),tool(compiler/'bin/Hostx64/x64/link.exe'),
          str(instance.resolve()),env.get('WINDOWSSDKDIR'),env.get('WINDOWSSDKVERSION'),env.get('EZVCPKG_BASEDIR'),
          tool(cmake),tool(ninja),tool(engine/'Engine/Binaries/Win64/UnrealEditor.modules'),
          tool(engine/'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll')]
    return hashlib.sha256(json.dumps(data,sort_keys=True).encode()).hexdigest()


def publish(cache,key,work,phase,commit,observed=None):
    if phase not in ('native','package') or not re.fullmatch(r'[0-9a-f]{40}',commit): raise RuntimeError('Invalid checkpoint metadata')
    if work.parent.resolve()!=cache.resolve() or not re.fullmatch(r's-[0-9a-f]{8}-[0-9a-f]{6}',work.name): raise RuntimeError('Invalid checkpoint workspace')
    folder=work/('plugin-input' if phase=='native' else 'package')
    data={'key':key,'work':work.name,'phase':phase,'commit':commit,'observed':observed or [],'files':inventory(folder)}
    target=cache/f'checkpoint-{key}-{phase}.json'; tmp=target.with_name(target.name+'.'+uuid.uuid4().hex+'.tmp')
    try:
        tmp.write_text(json.dumps(data,sort_keys=True),encoding='utf-8'); os.replace(tmp,target)
    finally:
        tmp.unlink(missing_ok=True)


def restore(cache,key,phase):
    try:
        data=json.loads((cache/f'checkpoint-{key}-{phase}.json').read_text(encoding='utf-8'))
        if data['key']!=key or data['phase']!=phase or not re.fullmatch(r's-[0-9a-f]{8}-[0-9a-f]{6}',data['work']) or not re.fullmatch(r'[0-9a-f]{40}',data['commit']): return None
        work=cache/data['work']; folder=work/('plugin-input' if phase=='native' else 'package')
        if work.is_symlink() or getattr(work,'is_junction',lambda:False)() or work.resolve().parent!=cache.resolve(): return None
        if inventory(folder)!=data['files']: return None
        if not isinstance(data.get('observed'),list) or not all(isinstance(x,str) for x in data['observed']): return None
        return folder,data
    except (OSError,ValueError,TypeError,KeyError,RuntimeError): return None
