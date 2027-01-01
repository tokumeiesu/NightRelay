"""Windows source-build fallback for a UE version lacking an official binary.
Build the upstream checkout, never modify/relabel a prebuilt plugin. All output
stays under the NR build cache until UAT produces a matching plugin package.
"""
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
import uuid
import cesium_toolchain as tc
import cesium_checkpoint as cp

REPO = 'https://github.com/CesiumGS/cesium-unreal.git'
RECIPE = 'nr352-short-path-resume'


def progress(phase, log):
    p = os.environ.get('NIGHTRELAY_PROGRESS_FILE')
    if p:
        try:
            dst = pathlib.Path(p)
            tmp = dst.with_name(dst.name + '.tmp')
            tmp.write_text(json.dumps({'phase': phase, 'log': str(log)}), encoding='utf-8')
            tmp.replace(dst)
        except OSError:
            pass


def command(args, cwd, log, phase):
    progress(phase, log)
    args = [str(x) for x in args]
    with log.open('a', encoding='utf-8') as out:
        out.write('\n[' + phase + '] ' + json.dumps(args) + '\n')
        out.flush()
        # RunUAT is a batch file on Windows. Refuse paths with shell metacharacters.
        if args[0].lower().endswith('.bat'):
            if any(re.search(r'[&|<>^%!\r\n"]', x) for x in args):
                raise RuntimeError('Unsupported shell characters in RunUAT arguments')
            # Pass a raw command line; CRT escaping of embedded quotes is not cmd syntax.
            invocation = '"' + os.environ.get('COMSPEC', 'cmd.exe') + '" /d /s /c "' + ' '.join('"'+x+'"' for x in args) + '"'
        else:
            invocation = args
        result = subprocess.run(invocation, cwd=cwd, stdout=out, stderr=subprocess.STDOUT, check=False)
        if result.returncode:
            raise RuntimeError(f'{phase} failed ({result.returncode}); log: {log}')


def installed_compilers(instance):
    try:
        return sorted((p for p in (instance/'VC/Tools/MSVC').iterdir()
                       if re.fullmatch(r'\d+\.\d+\.\d+', p.name)
                       and (p/'bin/Hostx64/x64/cl.exe').is_file()
                       and (p/'bin/Hostx64/x64/link.exe').is_file()),
                      key=lambda p: tuple(map(int,p.name.split('.'))), reverse=True)
    except OSError:
        return []


def discover_vs(where, engine, log, query=subprocess.check_output):
    # Include Insider/Preview, and inspect every installed instance, not just latest.
    args = [str(where), '-all', '-prerelease', '-products', '*', '-format', 'json', '-utf8']
    candidates = []
    with log.open('a', encoding='utf-8') as out:
        for extra in (['-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'], []):
            try:
                vs = json.loads(query(args+extra, encoding='utf-8-sig'))
            except (OSError, subprocess.SubprocessError, ValueError) as exc:
                out.write('vswhere query failed: '+str(exc)+'\n'); continue
            for item in vs:
                try:
                    instance = pathlib.Path(item['installationPath'])
                    version = tuple(map(int,item['installationVersion'].split('.')))
                    major = version[0]
                except (KeyError, ValueError, TypeError):
                    continue
                generator = {17:'Visual Studio 17 2022',18:'Visual Studio 18 2026'}.get(major)
                compilers = installed_compilers(instance)
                has_env = (instance/'VC/Auxiliary/Build/vcvars64.bat').is_file() or (instance/'VC/Auxiliary/Build/vcvarsall.bat').is_file()
                out.write(json.dumps({'vs':str(instance),'version':item['installationVersion'],'prerelease':item.get('isPrerelease',False),'compilers':[p.name for p in compilers],'vcvars':has_env})+'\n')
                if generator and compilers and has_env:
                    preferred = preferred_toolset(engine, instance) if engine else None
                    candidates.append((bool(preferred),version,instance,generator))
            if candidates: break
    if not candidates:
        raise RuntimeError('No usable Visual Studio 2022/2026 x64 compiler (including Insiders/Preview); check cl.exe, link.exe and vcvars in the setup log')
    _,_,instance,generator = max(candidates,key=lambda x:(x[0],x[1]))
    return instance,generator


def cmake_supports(exe, generator, query=subprocess.check_output):
    if not exe: return False
    try:
        cap = json.loads(query([str(exe),'-E','capabilities'],encoding='utf-8-sig'))
        return any(g.get('name') == generator for g in cap.get('generators',[]))
    except (OSError,subprocess.SubprocessError,ValueError):
        return False


def tools(log, engine=None):
    pf = pathlib.Path(os.environ.get('ProgramFiles', r'C:\Program Files'))
    pf86 = pathlib.Path(os.environ.get('ProgramFiles(x86)', str(pf)))
    where = pf86 / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if not where.is_file():
        raise RuntimeError('Visual Studio Installer / C++ toolchain not detected')
    instance,generator = discover_vs(where,engine,log)
    git = shutil.which('git') or next((str(p) for p in [pf/'Git/cmd/git.exe', instance/'Common7/IDE/CommonExtensions/Microsoft/TeamFoundation/Team Explorer/Git/cmd/git.exe'] if p.is_file()), None)
    def find_cmake():
        paths = [shutil.which('cmake'), str(instance/'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'), str(pf/'CMake/bin/cmake.exe')]
        return next((p for p in dict.fromkeys(paths) if p and cmake_supports(p,'Ninja')),None)
    cmake = find_cmake()
    for name, package_id, fallback in [('git','Git.Git',pf/'Git/cmd/git.exe'),('cmake','Kitware.CMake',pf/'CMake/bin/cmake.exe')]:
        if (git if name=='git' else cmake): continue
        winget=shutil.which('winget')
        if not winget: raise RuntimeError(name+' missing or incompatible with '+generator+' and winget unavailable')
        command([winget,'install','--id',package_id,'--exact','--source','winget','--silent','--accept-package-agreements','--accept-source-agreements','--disable-interactivity'],log.parent,log,'Install or update '+package_id)
        exe=(shutil.which(name) or (str(fallback) if fallback.is_file() else None)) if name=='git' else find_cmake()
        if not exe: raise RuntimeError(name+' installation completed but compatible executable not found; required generator: Ninja')
        if name=='git': git=exe
        else: cmake=exe
    with log.open('a',encoding='utf-8') as out:
        out.write(json.dumps({'selectedVisualStudio':str(instance),'visualStudioGenerator':generator,'generator':'Ninja','cmake':cmake,'git':git})+'\n')
    return git, cmake, generator, instance


def preferred_toolset(engine, instance):
    """Select the installed UE-preferred MSVC family if the SDK declares one.
    Do not modify global UBT configuration or pretend that an unavailable compiler exists.
    """
    sdk = engine/'Engine/Config/Windows/Windows_SDK.json'
    try:
        text = sdk.read_text(encoding='utf-8-sig')
        found = re.search(r'"PreferredVisualCppVersions"\s*:\s*\[(.*?)\]', text, re.S)
        preferred = re.findall(r'14\.\d{2}', found.group(1)) if found else []
        installed = installed_compilers(instance)
        for family in dict.fromkeys(preferred):
            if any(p.name.startswith(family+'.') and (p/'bin/Hostx64/x64/cl.exe').is_file() for p in installed):
                return family
    except OSError:
        pass
    return None


def source_commands(git, cmake, ninja, compiler, engine, checkout, package):
    extern = checkout / 'extern'
    native = checkout.parent / 'native'
    return [
        ('Cesium upstream source and submodules', [git, '-c', 'core.longpaths=true', 'clone', '--depth', '1', '--branch', 'main', '--recurse-submodules', REPO, checkout], checkout.parent),
        ('Cesium Native CMake configure', tc.configure_args(cmake,ninja,compiler,extern,native,engine), checkout),
        ('Cesium Native compile and install', [cmake, '--build', native, '--config', 'Release', '--target', 'install', '--parallel', str(min(8,max(1,os.cpu_count() or 4)))], checkout),
        ('Cesium UE BuildPlugin Win64', [engine/'Engine/Build/BatchFiles/RunUAT.bat', 'BuildPlugin', '-Plugin='+str(checkout.parent/'plugin-input/CesiumForUnreal.uplugin'), '-Package='+str(package), '-TargetPlatforms=Win64', '-Rocket', '-unattended', '-utf8output'], checkout.parent),
    ]


def select_compiler(engine, instance):
    candidates=installed_compilers(instance)
    family=preferred_toolset(engine,instance)
    if family:
        return next(p for p in candidates if p.name.startswith(family+'.'))
    # UE 5.9's known compatible family is 14.44; avoid choosing a newer
    # toolset solely because its folder sorts first when SDK metadata is absent.
    for p in candidates:
        if p.name.startswith('14.44.'):return p
    raise RuntimeError('No installed UE-preferred MSVC family or MSVC 14.44; refusing to mix compiler versions')


def stage_plugin_input(checkout):
    """Do not copy the recursive git checkout, vcpkg downloads or build tree into UAT."""
    target=checkout.parent/'plugin-input'; target.mkdir()
    for item in checkout.iterdir():
        if item.name in ('Source','Content','Config','Resources','Shaders') and item.is_dir():
            shutil.copytree(item,target/item.name)
        elif item.name in ('CesiumForUnreal.uplugin','ThirdParty.json','README.md','CHANGES.md') or item.name.upper().startswith(('LICENSE','NOTICE','COPYING')):
            if item.is_file(): shutil.copy2(item,target/item.name)
    if not (target/'CesiumForUnreal.uplugin').is_file() or not (target/'Source/ThirdParty').is_dir():
        raise RuntimeError('Native install did not produce the expected plugin input')
    native=target/'Source/ThirdParty'
    if not any(p.is_file() and p.stat().st_size for p in native.rglob('*.lib')):
        raise RuntimeError('Native install produced no nonempty Windows static libraries')
    return target


def validate_package(package, major, minor):
    d = json.loads((package/'CesiumForUnreal.uplugin').read_text(encoding='utf-8-sig'))
    if not re.fullmatch(rf'{major}\.{minor}\.\d+', str(d.get('EngineVersion', ''))):
        raise RuntimeError('BuildPlugin output does not declare the selected UE version')
    if not any(m.get('Name') == 'CesiumRuntime' for m in d.get('Modules', [])):
        raise RuntimeError('Built plugin has no CesiumRuntime module')
    if not any(p.is_file() and p.stat().st_size>0 for p in (package/'Binaries/Win64').glob('*CesiumRuntime.dll')):
        raise RuntimeError('Built plugin has no Win64 CesiumRuntime DLL')
    if not (package/'Source/CesiumRuntime/Public/Cesium3DTileset.h').is_file():
        raise RuntimeError('Built plugin is missing public C++ headers')
    return d


def resume_checkout(workspace,previous,key,git):
    """Resume only our previous workspace with identical toolchain and a clean pinned checkout."""
    try:
        if previous.get('stage') not in ('native-configure','native-build') or previous.get('key')!=key: return None
        name=previous['work']; commit=previous['commit']
        if not re.fullmatch(r's-[0-9a-f]{8}-[0-9a-f]{6}',name) or not re.fullmatch(r'[0-9a-f]{40}',commit):return None
        work=workspace/name; checkout=work/'upstream'
        for folder in (work,checkout):
            if not folder.is_dir() or folder.is_symlink() or getattr(folder,'is_junction',lambda:False)():return None
        def query(*args):return subprocess.check_output([git,*args],cwd=checkout,encoding='utf-8',timeout=60).strip()
        if query('remote','get-url','origin')!=REPO or query('rev-parse','HEAD')!=commit:return None
        if query('status','--porcelain','--untracked-files=no','--ignore-submodules=none'):return None
        if any(line[:1] in ('-','+','U') for line in query('submodule','status','--recursive').splitlines()):return None
        return work
    except (OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError):return None


def configured_native(work):
    """Reuse a completed Ninja configure only in the same verified workspace.
    Ninja itself reruns CMake when build inputs change. A missing/inconsistent
    cache always goes through the normal configure path.
    """
    build = work/'native'
    source = work/'upstream/extern'
    try:
        for f in (build/'CMakeCache.txt', build/'build.ninja', build/'CMakeFiles/rules.ninja'):
            if not f.is_file() or f.is_symlink() or not f.stat().st_size:
                return False
        values = {}
        for line in (build/'CMakeCache.txt').read_text(encoding='utf-8', errors='replace').splitlines():
            if line.startswith(('#','//')) or '=' not in line: continue
            k,v=line.split('=',1); values[k.split(':',1)[0]]=v
        def same(a,b):
            return os.path.normcase(os.path.abspath(a)) == os.path.normcase(os.path.abspath(b))
        return (values.get('CMAKE_GENERATOR')=='Ninja'
                and values.get('CMAKE_BUILD_TYPE')=='Release'
                and same(values['CMAKE_HOME_DIRECTORY'],source)
                and same(values['CMAKE_CACHEFILE_DIR'],build))
    except (OSError,ValueError,KeyError):
        return False


WINDOWS = os.name == "nt"

def setup(engine, cache):
    if not WINDOWS:
        raise RuntimeError('Windows-only source builder')
    raw = (engine/'Engine/Build/Build.version').read_bytes()
    version = json.loads(raw.decode('utf-8-sig'))
    major, minor = int(version['MajorVersion']), int(version['MinorVersion'])
    if (major, minor) != (5, 9):
        return {'status': 'unsupported-source-target', 'note': 'Source fallback currently limited to UE 5.9'}
    plugins = engine/'Engine/Plugins'
    target = plugins/'Marketplace/CesiumForUnreal'
    if target.exists() or (plugins/'CesiumForUnreal').exists():
        return {'status': 'existing', 'note': 'Existing plugin not overwritten'}
    cache.mkdir(parents=True, exist_ok=True)
    with tc.short_workspace(cache) as workspace:
        return build_source(engine,cache,workspace,raw,version,major,minor,plugins,target)


def build_source(engine,cache,workspace,raw,version,major,minor,plugins,target):
    identity = hashlib.sha256(raw + str(engine.resolve()).encode() + RECIPE.encode()).hexdigest()[:16]
    state = cache/f'source-{identity}.json'
    previous={}
    try:
        previous = json.loads(state.read_text())
        if previous.get('status') == 'source-build-failed' and previous.get('stage') == 'source-build' and time.time()-previous['checked'] < 60 and os.environ.get('NIGHTRELAY_RETRY_CESIUM_SOURCE') != '1':
            return {**previous, 'status': 'source-build-cooldown'}
    except (OSError, ValueError, KeyError, TypeError):
        pass
    work = workspace/('s-'+identity[:8]+'-'+uuid.uuid4().hex[:6]); work.mkdir()
    log = work/'build.log'; log.write_text('Night Relay Cesium source build '+RECIPE+'\n',encoding='utf-8'); checkout = work/'upstream'; package = work/'package'
    commit = None
    key = None
    stage = 'tool-discovery'
    original_env=dict(os.environ)
    try:
        git, cmake, generator, instance = tools(log,engine)
        compiler=select_compiler(engine,instance)
        ninja=tc.find_ninja(instance,cmake,log,command)
        stage='toolchain-preflight'
        env=tc.developer_environment(instance,compiler,log)
        env=tc.dependency_environment(env,cache,engine,compiler,instance,workspace)
        env['PATH']=os.pathsep.join([str(pathlib.Path(git).parent),str(pathlib.Path(cmake).parent),str(pathlib.Path(ninja).parent),env['PATH']])
        os.environ.clear();os.environ.update(env)
        key=cp.identity(RECIPE,engine,raw,compiler,env,instance,cmake,ninja)
        force=os.environ.get('NIGHTRELAY_RETRY_CESIUM_SOURCE')=='1'
        saved=None if force else cp.restore(workspace,key,'package')
        if saved:
            package,receipt=saved
            commit=receipt['commit']; observed=receipt['observed']
            validate_package(package,major,minor)
            progress('Reusing verified Cesium UE plugin package',log)
            with log.open('a',encoding='utf-8') as out: out.write('Verified UE package checkpoint: '+commit+'\n')
        else:
            steps=source_commands(git,cmake,ninja,compiler,engine,checkout,package)
            saved=None if force else cp.restore(workspace,key,'native')
            if saved:
                folder,receipt=saved;commit=receipt['commit']
                shutil.copytree(folder,work/'plugin-input')
                progress('Reusing verified Cesium Native libraries',log)
                with log.open('a',encoding='utf-8') as out: out.write('Verified Native checkpoint: '+commit+'\n')
            else:
                resumed=None if force else resume_checkout(workspace,previous,key,git)
                if resumed:
                    # The prior configure/build had a verified source checkout and successful toolchain probe.
                    shutil.rmtree(work)  # newly created empty workspace, contains only our log
                    work=resumed; log=work/'build.log'; checkout=work/'upstream'; package=work/'package'
                    steps=source_commands(git,cmake,ninja,compiler,engine,checkout,package)
                    commit=previous['commit']
                    progress('Resuming Cesium source / dependency build',log)
                    with log.open('a',encoding='utf-8') as out: out.write('\nVerified checkout reused: '+commit+'\n')
                else:
                    tc.probe(cmake,ninja,compiler,work,log,command)
                    stage='source-build'
                    phase,args,cwd=steps[0]; command(args,cwd,log,phase)
                    commit=subprocess.check_output([git,'rev-parse','HEAD'],cwd=checkout,encoding='ascii').strip()
                if not re.fullmatch(r'[0-9a-f]{40}',commit): raise RuntimeError('Invalid upstream commit')
                changes=(checkout/'CHANGES.md').read_text(encoding='utf-8')
                if 'Unreal Engine 5.9' not in changes: raise RuntimeError('Upstream checkout does not document UE 5.9 support/fixes')
                stage='native-configure'
                if resumed and previous.get('stage')=='native-build' and configured_native(work):
                    progress('Reusing completed Cesium CMake configuration',log)
                    with log.open('a',encoding='utf-8') as out: out.write('Verified same-workspace Ninja configuration; skipping explicit configure. Ninja checks build inputs.\n')
                else:
                    phase,args,cwd=steps[1]; command(args,cwd,log,phase)
                stage='native-build'
                phase,args,cwd=steps[2]; command(args,cwd,log,phase)
                stage='native-checkpoint'
                stage_plugin_input(checkout)
                cp.publish(workspace,key,work,'native',commit)
            stage='plugin-build'
            phase,args,cwd=steps[3]; command(args,cwd,log,phase)
            observed=tc.verify_ubt_compiler(log.read_text(encoding='utf-8',errors='replace'),compiler)
            validate_package(package,major,minor)
            cp.publish(workspace,key,work,'package',commit,observed)
        stage='plugin-install'
        # Copy to a sibling staging path for atomic installation on the engine volume.
        target.parent.mkdir(parents=True,exist_ok=True)
        staged = target.parent/('.nr-source-'+uuid.uuid4().hex)
        try:
            shutil.copytree(package,staged)
            validate_package(staged,major,minor)
            (staged/'NightRelaySourceBuild.json').write_text(json.dumps({'repository':REPO,'commit':commit,'engine':version,'compiler':compiler.name,'ubtObserved':observed,'recipe':RECIPE},indent=2),encoding='utf-8')
            if target.exists() or (plugins/'CesiumForUnreal').exists(): raise RuntimeError('Plugin appeared during source build; not overwritten')
            staged.rename(target)
        finally:
            if staged.exists(): shutil.rmtree(staged)
        result = {'status':'source-installed','commit':commit,'path':str(target),'log':str(tc.short_cache_root(cache)/work.name/'build.log'),'checked':time.time()}
    except Exception as exc:
        with log.open('a',encoding='utf-8') as out: out.write('\nSETUP FAILURE: '+str(exc)+'\n')
        diagnostics=[]
        try:
            for line in log.read_text(encoding='utf-8',errors='replace').splitlines():
                if re.search(r'CMake Error|error MSB\d+|error C\d+|fatal error|error LNK\d+|error:|failed to (?:download|build|configure)',line,re.I):
                    line=line.strip()[:600]
                    if line not in diagnostics: diagnostics.append(line)
        except OSError: pass
        result = {'status':'source-build-failed','stage':stage,'commit':commit,'key':key,'work':work.name,'note':str(exc)+(' | '+next((d for d in reversed(diagnostics) if re.search(r'fatal error C\d+|error LNK\d+|error MSB\d+',d,re.I)),diagnostics[-1]) if diagnostics else ''),'diagnostics':diagnostics[-12:],'log':str(tc.short_cache_root(cache)/work.name/'build.log'),'checked':time.time()}
    finally:
        os.environ.clear();os.environ.update(original_env)
    state.write_text(json.dumps(result),encoding='utf-8')
    return result


if __name__ == '__main__':
    if len(sys.argv)!=3: raise SystemExit('usage: cesium_source.py ENGINE CACHE')
    try:
        result=setup(pathlib.Path(sys.argv[1]).resolve(),pathlib.Path(sys.argv[2]).resolve())
    except Exception as exc:
        result={'status':'source-build-failed','note':str(exc)}
    print(json.dumps(result))
    if result['status']=='source-build-failed': raise SystemExit(1)
