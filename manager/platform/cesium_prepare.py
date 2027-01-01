"""Unified setup with durable diagnostics. Never equate regional fallback with measured world."""
import json
import os
import pathlib
import sys
import cesium_setup
import cesium_source


def prepare(engine, cache, diagnostic, release=cesium_setup.setup, source=cesium_source.setup):
    diagnostic.parent.mkdir(parents=True, exist_ok=True)
    attempts = []
    def record(phase, result):
        attempts.append({'phase': phase, **result})
        # Publish incrementally; the Manager's existing log export includes this file.
        with diagnostic.open('a', encoding='utf-8') as f:
            f.write(json.dumps(attempts[-1], ensure_ascii=False) + '\n')
            if result.get('log'):
                try:
                    with pathlib.Path(result['log']).open('rb') as raw:
                        raw.seek(0, 2); raw.seek(max(0, raw.tell()-65536))
                        f.write(raw.read().decode('utf-8', errors='replace')+'\n')
                except OSError as e:
                    f.write('Cannot read native log: '+str(e)+'\n')
    diagnostic.write_text('Night Relay measured-world dependency preparation\n', encoding='utf-8')
    try:
        binary = release(engine, cache)
    except Exception as e:
        binary = {'status':'release-check-failed','note':str(e)}
    record('official release', binary)
    if binary.get('status') in ('installed','existing'):
        # Existing is independently verified by the Node runtime probe; do not overwrite.
        return {'status':'ready','method':'binary-or-existing','attempts':attempts}
    if os.environ.get('NIGHTRELAY_DISABLE_CESIUM_SOURCE') == '1':
        return {'status':'blocked','note':'Source build disabled; '+str(binary.get('note','')),'attempts':attempts}
    try:
        built = source(engine, cache)
    except Exception as e:
        built = {'status':'source-build-failed','note':str(e)}
    record('official source', built)
    if built.get('status') in ('source-installed','existing'):
        return {'status':'ready','method':'source','attempts':attempts}
    return {'status':'blocked','note':str(built.get('note',built.get('status','unknown'))),'attempts':attempts}


if __name__=='__main__':
    if len(sys.argv)!=4: raise SystemExit('usage: cesium_prepare.py ENGINE CACHE DIAGNOSTIC')
    try:
        print(json.dumps(prepare(*(pathlib.Path(x).resolve() for x in sys.argv[1:]))))
    except Exception as exc:
        print(json.dumps({'status':'blocked','note':str(exc)}))
