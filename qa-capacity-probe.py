"""Read-only native Windows verification of one exact retired QA header."""
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
import time

ROOT = Path(r'C:\Users\addve\Documents\ChatGPT')
GIT = r'C:\Program Files\Git\cmd\git.exe'
HEADS = {
    'f48c304': 'f48c3047c2a64c3b94b6e4c111f31047220da151',
    '18341cb': '18341cb349480c65f0d8576d31bb07742743e426',
    'v11-base': '0a1d3f787620fbbb87a150a78a8de89e9a3b8570',
    'v11-ad69': '85e523c88e27b979390de33428bffc836c1990ca',
}
REL = 'Intermediate/Build/Win64/x64/ShieldbreakEditor/Development/UnrealEd/SharedPCH.UnrealEd.Project.ValApi.ValExpApi.Cpp20.h.pch'
K = C.WinDLL('kernel32', use_last_error=True)


def output(**fields):
    row = dict(epoch=time.time(), **fields)
    print(json.dumps(row), flush=True)
    return row


def space():
    a, total, free = [C.c_ulonglong() for _ in range(3)]
    if not K.GetDiskFreeSpaceExW('C:\\', C.byref(a), C.byref(total), C.byref(free)):
        raise C.WinError(C.get_last_error())
    return {'available_bytes': a.value, 'total_free_bytes': free.value}


def target(suffix, post):
    repo = ROOT / ('Shieldbreak-qa-' + suffix)
    path = repo / REL
    for ancestor in (path, *path.parents):
        s = ancestor.lstat()
        if s.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError('reparse: ' + str(ancestor))
        if ancestor != path and not stat.S_ISDIR(s.st_mode):
            raise ValueError('not directory: ' + str(ancestor))
    s = path.lstat()
    if not stat.S_ISREG(s.st_mode) or s.st_file_attributes & (stat.FILE_ATTRIBUTE_ENCRYPTED | stat.FILE_ATTRIBUTE_SPARSE_FILE | stat.FILE_ATTRIBUTE_OFFLINE | stat.FILE_ATTRIBUTE_DEVICE):
        raise ValueError('not an ordinary unencrypted file')
    if bool(s.st_file_attributes & stat.FILE_ATTRIBUTE_COMPRESSED) != post:
        raise ValueError('unexpected compression attribute')

    def git(*args, codes=(0,)):
        p = subprocess.run([GIT, '--no-optional-locks', '-C', str(repo), *args], capture_output=True, timeout=15, env=dict(os.environ, GIT_OPTIONAL_LOCKS='0'))
        if p.returncode not in codes:
            raise RuntimeError(f'git {args[0]} exit {p.returncode}: {p.stderr!r}')
        return p

    head = git('rev-parse', 'HEAD').stdout.strip().decode('ascii')
    if head != HEADS[suffix]:
        raise ValueError('unexpected HEAD: ' + head)
    status = git('status', '--porcelain=v1', '-z', '--untracked-files=all').stdout.hex()
    ignored = git('check-ignore', '-v', '--', REL).stdout.decode('utf-8', 'backslashreplace').strip()
    if not ignored or git('ls-files', '--error-unmatch', '--', REL, codes=(0, 1)).returncode != 1:
        raise ValueError('not verified ignored and untracked')
    K.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE]
    K.CreateFileW.restype = W.HANDLE
    K.CloseHandle.argtypes = [W.HANDLE]
    class Info(C.Structure):
        _fields_ = [('attrs', W.DWORD), ('times', W.FILETIME * 3), ('volume', W.DWORD), ('hi', W.DWORD), ('lo', W.DWORD), ('links', W.DWORD), ('idx_hi', W.DWORD), ('idx_lo', W.DWORD)]
    class StandardInfo(C.Structure):
        _fields_ = [('allocation', C.c_longlong), ('size', C.c_longlong), ('links', W.DWORD), ('delete_pending', C.c_ubyte), ('directory', C.c_ubyte)]
    K.GetFileInformationByHandleEx.argtypes = [W.HANDLE, C.c_int, C.c_void_p, W.DWORD]
    K.GetFileInformationByHandle.argtypes = [W.HANDLE, C.POINTER(Info)]
    K.ReadFile.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p]
    h = K.CreateFileW(str(path), 0x80000000, 0, None, 3, 0x08200000, None)
    if h == C.c_void_p(-1).value:
        raise C.WinError(C.get_last_error())
    try:
        info = Info()
        if not K.GetFileInformationByHandle(h, C.byref(info)):
            raise C.WinError(C.get_last_error())
        size = (info.hi << 32) | info.lo
        if info.links != 1 or info.attrs != s.st_file_attributes or size != s.st_size or not size:
            raise ValueError('link count, attributes, or length failed verification')
        standard = StandardInfo()
        if not K.GetFileInformationByHandleEx(h, 1, C.byref(standard), C.sizeof(standard)):
            raise C.WinError(C.get_last_error())
        if standard.size != size or standard.links != 1 or standard.directory or standard.delete_pending or standard.allocation <= 0:
            raise ValueError('unexpected standard file information')
        digest = hashlib.sha256()
        chunk, count = C.create_string_buffer(1024 * 1024), W.DWORD()
        read = 0
        while True:
            if not K.ReadFile(h, chunk, len(chunk), C.byref(count), None):
                raise C.WinError(C.get_last_error())
            if not count.value:
                break
            digest.update(chunk.raw[:count.value])
            read += count.value
        if read != size:
            raise ValueError('hashed byte count mismatch')
    finally:
        K.CloseHandle(h)
    # For an ordinary uncompressed file this API reports logical size; for
    # an NTFS-compressed file it reports the disk bytes used by its data.
    high = W.DWORD()
    K.GetCompressedFileSizeW.argtypes = [W.LPCWSTR, C.POINTER(W.DWORD)]
    K.GetCompressedFileSizeW.restype = W.DWORD
    C.set_last_error(0)
    low = K.GetCompressedFileSizeW(str(path), C.byref(high))
    if low == 0xffffffff and C.get_last_error():
        raise C.WinError(C.get_last_error())
    return output(**space(), path=str(path), head=head, status_porcelain_hex=status, ignored=ignored,
           links=info.links, attributes=info.attrs, logical_bytes=size,
           standard_allocation_bytes=standard.allocation, compressed_size_api_bytes=(high.value << 32) | low, sha256=digest.hexdigest(),
           identity=[info.volume, info.idx_hi, info.idx_lo], exclusive_open_and_read=True,
           rollback=f'compact.exe /U "{path}"')


def file_claims():
    lease = (ROOT / 'shieldbreak-desktop.lease').read_text(encoding='utf-8-sig').splitlines()
    if sorted(line for line in lease if line.startswith(('released=', 'holder='))) != ['holder=none', 'released=1']:
        raise ValueError('desktop lease not released')
    claims = sorted(path for path in ROOT.iterdir() if 'claim' in path.name.lower())
    if [p.name for p in claims] != ['DESKTOP_QA_CLAIM_t_3771c960.txt', 'DESKTOP_QA_CLAIM_t_7c22b59a.txt']:
        raise ValueError('desktop claim inventory changed')
    for path in claims:
        if not path.read_text(encoding='utf-8-sig').splitlines()[0] == 'released: shieldbreak-qa task ' + path.stem[-10:]:
            raise ValueError('desktop claim not released: ' + path.name)
    output(lease='released', claims=[p.name for p in claims])


def occupancy():
    probe = Path(__file__).with_name('qa-capacity-processes.vbs')
    result = subprocess.run([r'C:\Windows\System32\cscript.exe', '//Nologo', '//T:8', str(probe)], capture_output=True, timeout=12)
    process_out = result.stdout.decode('utf-8', 'backslashreplace')
    output(cim_exit=result.returncode, cim=process_out, diagnostics=result.stderr.decode('utf-8', 'backslashreplace'))
    if result.returncode or 'checked process count ' not in process_out or result.stderr:
        raise ValueError('Windows build/process inventory not clear')
    file_claims()


def compress_one(suffix, cutoff):
    if time.time() + 160 > cutoff:
        raise ValueError('insufficient time to compress and verify one file')
    occupancy()
    if space()['available_bytes'] >= 26 * 2**30:
        raise ValueError('capacity threshold met; do not compress')
    before = target(suffix, False)
    if time.time() + 105 > cutoff:
        raise ValueError('insufficient window after pre-probe')
    occupancy()
    immediate = output(stage='immediately before', **space())
    if immediate['available_bytes'] >= 26 * 2**30:
        raise ValueError('capacity threshold met; do not compress')
    argv = [r'C:\Windows\System32\compact.exe', '/C', before['path']]
    output(stage='invoking', argv=argv)
    try:
        run = subprocess.run(argv, capture_output=True, timeout=50)
        output(stage='compact exited', code=run.returncode, stdout=run.stdout.decode('utf-8', 'backslashreplace'), stderr=run.stderr.decode('utf-8', 'backslashreplace'), **space())
        success = run.returncode == 0 and not run.stderr
    except subprocess.TimeoutExpired as err:
        output(stage='compact timed out', stdout=(err.stdout or b'').decode('utf-8', 'backslashreplace'), stderr=(err.stderr or b'').decode('utf-8', 'backslashreplace'), **space())
        success = False
    after = target(suffix, True)
    equal = ('path', 'head', 'status_porcelain_hex', 'ignored', 'links', 'logical_bytes', 'sha256', 'identity')
    mismatch = [key for key in equal if after[key] != before[key]]
    if after['attributes'] != before['attributes'] | stat.FILE_ATTRIBUTE_COMPRESSED:
        mismatch.append('attributes')
    freed = before['standard_allocation_bytes'] - after['compressed_size_api_bytes']
    if not 0 < after['compressed_size_api_bytes'] < before['logical_bytes'] or freed <= 0:
        mismatch.append('allocation')
    output(stage='verification', success=success and not mismatch, mismatch=mismatch, file_allocation_saved_bytes=freed,
           observed_volume_delta_bytes=after['available_bytes'] - immediate['available_bytes'])
    if not success or mismatch:
        sys.exit(1)


if __name__ == '__main__':
    if sys.argv[1:] == ['space']:
        output(**space())
    elif sys.argv[1:] == ['occupancy']:
        occupancy()
    elif sys.argv[1:] == ['claims']:
        file_claims()
    elif len(sys.argv) == 4 and sys.argv[1] == 'compress-one' and sys.argv[2] in HEADS:
        compress_one(sys.argv[2], int(sys.argv[3]))
    else:
        mode, suffix = sys.argv[1:]
        if mode not in ('before', 'after') or suffix not in HEADS:
            sys.exit(2)
        target(suffix, mode == 'after')
