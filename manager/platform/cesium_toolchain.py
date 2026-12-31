"""Explicit x64 MSVC environment for CMake/Ninja; no Visual Studio project generator.
The selected compiler directory, not just the Visual Studio instance, is validated.
"""
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
from contextlib import contextmanager


def parse_environment(text):
    env = {}
    for line in text.splitlines():
        if '=' in line and not line.startswith('='):
            k, v = line.split('=', 1)
            env[k.upper()] = v
    return env


def validate_environment(env, compiler, which=shutil.which):
    compiler = pathlib.Path(compiler)
    expected = compiler/'bin/Hostx64/x64'
    for name in ('cl.exe', 'link.exe'):
        resolved = which(name, path=env.get('PATH',''))
        if not resolved or pathlib.Path(resolved).resolve() != (expected/name).resolve():
            raise RuntimeError('MSVC environment selected a different '+name+'; expected '+str(expected/name))
    if env.get('VCTOOLSVERSION','').rstrip('\\/') != compiler.name:
        raise RuntimeError('vcvars selected a different MSVC version: '+env.get('VCTOOLSVERSION','missing'))
    for key in ('INCLUDE','LIB','WINDOWSSDKDIR','WINDOWSSDKVERSION'):
        if not env.get(key): raise RuntimeError('vcvars did not initialize '+key)
    if env.get('VSCMD_ARG_TGT_ARCH','x64').lower() not in ('x64','amd64'):
        raise RuntimeError('vcvars did not initialize the x64 target')
    return env


def developer_environment(instance, compiler, log, execute=subprocess.run):
    base = instance/'VC/Auxiliary/Build'
    # Request the exact installed directory first, then its family for vcvars versions
    # that only accept a prefix. Neither attempt may silently select another compiler.
    errors=[]
    for bat in (base/'vcvarsall.bat',base/'vcvars64.bat'):
        if not bat.is_file(): continue
        if re.search(r'[&|<>^%!\r\n"]', str(bat)):
            raise RuntimeError('Unsupported shell characters in vcvars path')
        arch=' x64' if bat.name=='vcvarsall.bat' else ''
        for version in (compiler.name,'.'.join(compiler.name.split('.')[:2])):
            # /u makes CMD's SET output UTF-16LE; discard vcvars chatter, not the exit status.
            script=f'call "{bat}"{arch} -vcvars_ver={version} >nul && set'
            invocation='"'+os.environ.get('COMSPEC','cmd.exe')+'" /d /u /s /c "'+script+'"'
            r=execute(invocation,stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=False)
            if r.returncode:
                errors.append(f'{bat.name} {version}: exit {r.returncode}'); continue
            env=parse_environment(r.stdout.decode('utf-16-le',errors='replace'))
            try:
                validate_environment(env,compiler)
            except RuntimeError as e:
                errors.append(str(e));continue
            with log.open('a',encoding='utf-8') as out:
                out.write(json.dumps({'vcvars':str(bat),'compiler':str(compiler),'sdk':env['WINDOWSSDKVERSION'],'arch':env.get('VSCMD_ARG_TGT_ARCH','x64')})+'\n')
            return env
    raise RuntimeError('Cannot initialize the selected x64 MSVC/Windows SDK: '+'; '.join(errors))


def find_ninja(instance, cmake, log, command):
    pf=pathlib.Path(os.environ.get('ProgramFiles',r'C:\Program Files'))
    def locate():
        candidates=[shutil.which('ninja'),str(instance/'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe'),str(pathlib.Path(cmake).parent/'ninja.exe'),str(pf/'Ninja/ninja.exe')]
        local=os.environ.get('LOCALAPPDATA')
        if local:
            links=pathlib.Path(local)/'Microsoft/WinGet/Links/ninja.exe'
            candidates.append(str(links))
            candidates.extend(str(p) for p in (pathlib.Path(local)/'Microsoft/WinGet/Packages').glob('Ninja-build.Ninja*/*/ninja.exe'))
            candidates.extend(str(p) for p in (pathlib.Path(local)/'Microsoft/WinGet/Packages').glob('Ninja-build.Ninja*/ninja.exe'))
        for p in dict.fromkeys(candidates):
            if not p or not pathlib.Path(p).is_file(): continue
            try:
                r=subprocess.run([p,'--version'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=False)
                if r.returncode==0 and re.match(rb'\d+\.\d+',r.stdout):return p
            except OSError:pass
        return None
    ninja=locate()
    if not ninja:
        winget=shutil.which('winget')
        if not winget:raise RuntimeError('Ninja unavailable and winget not detected')
        command([winget,'install','--id','Ninja-build.Ninja','--exact','--source','winget','--silent','--accept-package-agreements','--accept-source-agreements','--disable-interactivity'],log.parent,log,'Install Ninja')
        ninja=locate()
    if not ninja:raise RuntimeError('Ninja installed but executable not found')
    return ninja


def configure_args(cmake,ninja,compiler,source,build,engine=None):
    cl=(compiler/'bin/Hostx64/x64/cl.exe').as_posix()
    args=[cmake,'-S',source,'-B',build,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_OBJECT_PATH_MAX=180',
          '-DCMAKE_MAKE_PROGRAM:FILEPATH='+pathlib.Path(ninja).as_posix(),
          '-DCMAKE_C_COMPILER:FILEPATH='+cl,'-DCMAKE_CXX_COMPILER:FILEPATH='+cl]
    if engine is not None:
        args += ['-DUNREAL_ENGINE_ROOT:PATH='+engine.as_posix(),'-DVCPKG_TRIPLET=x64-windows-unreal']
    return args


def short_cache_root(cache, local=None):
    """Use a real short writable path, not a global long-path registry change.
    Keep independent Night Relay installations isolated; downloads and ABI cache stay in Data.
    """
    if local is None and os.name != 'nt':
        return cache
    override=os.environ.get('NIGHTRELAY_CESIUM_SHORT_CACHE')
    base=pathlib.Path(override) if override else pathlib.Path(local or os.environ.get('LOCALAPPDATA',''))/'NR'
    if not base.is_absolute():
        raise RuntimeError('Cesium needs an absolute short local cache directory')
    key=hashlib.sha256(str(cache.resolve()).casefold().encode()).hexdigest()[:12]
    dest=base/key
    dest.mkdir(parents=True,exist_ok=True)
    return dest.resolve()


@contextmanager
def short_workspace(cache):
    """A scoped drive alias prevents nested vcpkg object paths exceeding MAX_PATH.
    No existing drive is replaced, and the alias is removed even on failure.
    """
    dest=short_cache_root(cache)
    if os.name!='nt':
        yield dest
        return
    import ctypes
    subst=pathlib.Path(os.environ.get('SystemRoot',r'C:\Windows'))/'System32/subst.exe'
    if not subst.is_file():raise RuntimeError('Windows subst.exe not found')
    drive=None
    for letter in 'RSTUVWXYZQPONMLKJIHGFED':
        if ctypes.windll.kernel32.GetLogicalDrives() & (1 << (ord(letter)-65)):continue
        candidate=letter+':'
        r=subprocess.run([str(subst),candidate,str(dest)],capture_output=True,check=False)
        if r.returncode==0:
            drive=candidate
            break
    if drive is None:raise RuntimeError('No available temporary drive alias for short Cesium paths')
    root=pathlib.Path(drive+'\\')
    try:
        if not root.is_dir() or not os.path.samefile(root,dest):raise RuntimeError('Cesium drive alias verification failed')
        yield root
    finally:
        try:
            if os.path.samefile(root,dest):subprocess.run([str(subst),drive,'/d'],capture_output=True,check=False)
        except OSError:pass


def dependency_environment(env, cache, engine, compiler, instance, workspace=None):
    family='.'.join(compiler.name.split('.')[:2])
    # Avoid silently consuming packages built with a different compiler or UE's OpenSSL.
    key=hashlib.sha256((str(engine.resolve())+'\0'+str(compiler.resolve())+'\0'+env.get('WINDOWSSDKVERSION','')).encode()+(engine/'Engine/Build/Build.version').read_bytes()).hexdigest()[:12]
    dep=cache/('dep-'+key);dep.mkdir(parents=True,exist_ok=True)
    binaries=dep/'bin';binaries.mkdir(exist_ok=True)
    result=dict(env)
    for k in ('CC','CXX','CMAKE_GENERATOR','CMAKE_GENERATOR_PLATFORM','CMAKE_GENERATOR_TOOLSET','CMAKE_GENERATOR_INSTANCE','CMAKE_TOOLCHAIN_FILE','VCPKG_ROOT','VCPKG_DEFAULT_TRIPLET','VCPKG_DEFAULT_HOST_TRIPLET','VCPKG_TRIPLET','VCPKG_TARGET_TRIPLET','VCPKG_HOST_TRIPLET','VCPKG_OVERLAY_PORTS','VCPKG_OVERLAY_TRIPLETS','VCPKG_PLATFORM_TOOLSET','CI'):
        result.pop(k,None)
    short=workspace if workspace is not None else short_cache_root(cache); ez=short/'e'/key; ez.mkdir(parents=True,exist_ok=True)
    temp=short/'t';temp.mkdir(exist_ok=True)
    result.update({'UNREAL_ENGINE_ROOT':str(engine),'VCPKG_VISUAL_STUDIO_PATH':str(instance),'VCPKG_PLATFORM_TOOLSET_VERSION':family,
                   'EZVCPKG_BASEDIR':str(ez),'TEMP':str(temp),'TMP':str(temp),'VCPKG_MAX_CONCURRENCY':str(min(8,max(1,os.cpu_count() or 4))),'VCPKG_DEFAULT_BINARY_CACHE':str(binaries),'VCPKG_BINARY_SOURCES':'clear;default,readwrite',
                   'VCPKG_DOWNLOADS':str(cache/'downloads')})
    (cache/'downloads').mkdir(exist_ok=True)
    return result


def probe(cmake,ninja,compiler,work,log,command):
    source=work/'probe';source.mkdir()
    (source/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.15)\nproject(NRToolchain LANGUAGES C CXX)\nadd_executable(nrprobe main.cpp check.c)\n',encoding='ascii')
    (source/'main.cpp').write_text('#include <windows.h>\n#include <string>\nextern "C" int nr_check(void);\nint main(){std::string s="ok"; return nr_check()+int(s.size()!=2)+int(sizeof(void*)!=8);}\n',encoding='ascii')
    (source/'check.c').write_text('#include <windows.h>\nint nr_check(void){return GetCurrentProcessId()==0;}\n',encoding='ascii')
    build=work/'pbuild'
    command(configure_args(cmake,ninja,compiler,source,build),work,log,'MSVC x64 C/C++ configure probe')
    command([cmake,'--build',build,'--config','Release'],work,log,'MSVC x64 link probe')
    command([build/'nrprobe.exe'],work,log,'MSVC x64 executable probe')


def verify_ubt_compiler(text, compiler):
    # UE may select a different toolchain even with vcvars initialized. Reject an
    # observed family mismatch before installing the plugin; no global UBT edits.
    expected='.'.join(compiler.name.split('.')[:2])
    found=re.findall(r'Using Visual Studio[^\r\n]*?\b(14\.\d+\.\d+)\s+toolchain',text,re.I)
    for version in found:
        if '.'.join(version.split('.')[:2])!=expected:
            raise RuntimeError('UBT selected '+version+' while Cesium Native used '+compiler.name+'; refusing mixed compiler families')
    return found
