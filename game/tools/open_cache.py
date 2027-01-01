"""Cross-release public source cache. Stored under Data/World, never BuildWork.

A release, an import cursor and a source entity are independent. Legacy downloads
have no receipt. Adopt them on first access and revalidate without a body.
"""
from __future__ import annotations
from contextlib import contextmanager
from pathlib import Path
import os,json,time,uuid
from urllib.request import Request
from urllib.error import HTTPError
from open_tile import dumps,write

def facts(path):
    try:
        if path.stat().st_size<4096:return json.loads(path.read_bytes())
    except (OSError,ValueError):pass
    return {}

def side(path):
    return path.with_name(path.name+'.entity')

def safe_stamp(value):
    if not isinstance(value,str) or len(value)>512 or not value.isascii():return ''
    return value if all(32<=ord(c)<127 for c in value) else ''

def store(path,headers):
    size=path.stat().st_size
    note=dict(length=size,checked=int(time.time()),etag=safe_stamp(headers.get('ETag')),
              modified=safe_stamp(headers.get('Last-Modified')))
    try:write(side(path),dumps(note))
    except OSError:pass

def _touch_lru(path,tag=None):
    # Windows NTFS DisableLastAccess can freeze st_atime; bump entity.checked
    # at most once per hour so open_lru.py sees real read recency.
    try:
        now=int(time.time())
        meta=tag if isinstance(tag,dict) else facts(side(path))
        if now-int(meta.get('checked',0) or 0)<3600:return
        s=path.stat()
        note=dict(length=s.st_size,checked=now,etag=safe_stamp(meta.get('etag')),
                  modified=safe_stamp(meta.get('modified')))
        write(side(path),dumps(note))
    except (OSError,ValueError,TypeError):pass

def known(path,limit,meta):
    try:
        s=path.stat()
        if not 0<s.st_size<=limit:return False,False
        age=time.time()-s.st_mtime
        tag=facts(side(path))
        if age<(43200 if meta else 30*86400):
            if not meta:_touch_lru(path,tag)
            return True,True
        if tag.get('length',s.st_size)!=s.st_size:return False,False
        fresh=time.time()-int(tag.get('checked',0))<(43200 if meta else 30*86400)
        if fresh and not meta:_touch_lru(path,tag)
        return True,fresh
    except (OSError,ValueError,TypeError):return False,False

def current(net,url,path,meta):
    """Return True when an existing file is current or the server is unavailable."""
    previous=facts(side(path))
    headers={'User-Agent':'NightRelay local geodata reader/0.3','Accept-Encoding':'identity'}
    etag=safe_stamp(previous.get('etag'))
    date=safe_stamp(previous.get('modified'))
    if etag:headers['If-None-Match']=etag
    elif date:headers['If-Modified-Since']=date
    net.hits+=1
    left=min(net.tile.end,net.tile.deadline)-time.monotonic()
    try:
        with net.opener.open(Request(url,headers=headers,method='HEAD'),timeout=max(.3,min(4.,left))) as r:
            size=int(r.headers.get('Content-Length') or 0)
            if size and size!=path.stat().st_size:return False
            if etag and r.headers.get('ETag'):
                if r.headers.get('ETag')!=etag:return False
            elif date and r.headers.get('Last-Modified'):
                if r.headers.get('Last-Modified')!=date:return False
            elif meta:return False
            elif not etag and not date and r.headers.get('Last-Modified'):
                import email.utils
                if email.utils.parsedate_to_datetime(r.headers['Last-Modified']).timestamp()>path.stat().st_mtime+2:return False
            store(path,r.headers)
    except HTTPError as ex:
        if ex.code==304:
            previous['checked']=int(time.time())
            write(side(path),dumps(previous))
        elif ex.code in (405,501) and meta:return False
        else:net.tile.incomplete=True
    except (OSError,ValueError,TypeError):net.tile.incomplete=True
    return True

@contextmanager
def exclusive(path):
    # The LOD1 decoder in Node and the full city decoder in Python share this key.
    lock=path.with_name(path.name+'.claim')
    owner=uuid.uuid4().hex
    try:
        if lock.exists() and time.time()-lock.stat().st_mtime>21630:
            lock.rename(lock.with_suffix('.old-'+owner))
        with lock.open('x',encoding='ascii') as out:out.write(owner)
    except OSError as exc:
        raise TimeoutError('another reader is acquiring this item') from exc
    try:yield
    finally:
        try:
            if lock.read_text('ascii')==owner:lock.unlink()
        except OSError:pass
