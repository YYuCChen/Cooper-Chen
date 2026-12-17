#!/usr/bin/env python3
"""Build or independently recheck a JCW EntryNav2 tar using an offline runtime.tar."""
import argparse, hashlib, io, os, re, shutil, struct, subprocess, sys, tarfile, tempfile
from pathlib import Path
from jcw_resources import ROOT, generate

# Copy only regular files. Never unpack paths, follow backup symlinks, or ship OEM libraries.
OEM = {**{f'lib{x}Framework.A.so':f'opt/hmi/lib/lib{x}Framework.A.so' for x in ('App','Core')},
       'libz.so.1':'lib/libz.so.1.2.8', 'libstdc++.so.6':'lib/libstdc++.so.6.0.17',
       'libgcc_s.so.1':'lib/libgcc_s.so.1', **{f'lib{k}.so.{v}':f'lib/lib{k}-2.15.so' for k,v in
       [('pthread',0),('dl',2),('rt',1),('m',6),('c',6)]}}
SO='libCooperChen.so'
SCRIPTS=[]

def need(ok,why):
    if not ok: raise ValueError(why)

def stage(tar, work):
    with tarfile.open(tar) as t:
        for soname,name in OEM.items():
            m=t.getmember(name); need(m.isfile(),f'not a regular OEM library: {name}')
            (work/soname).write_bytes(t.extractfile(m).read())

def elf_tool():
    tool=os.environ.get('READELF') or shutil.which('llvm-readelf') or shutil.which('readelf')
    if not tool: tool=next(iter(sorted(Path('/opt/homebrew/opt').glob('llvm*/bin/llvm-readelf'))),None)
    need(tool,'set READELF to GNU readelf or llvm-readelf'); return str(tool)

def deps(path):
    out=subprocess.check_output([elf_tool(),'-dW',path],text=True)
    need('RPATH' not in out and 'RUNPATH' not in out,'unexpected search path')
    return re.findall(r'\(NEEDED\).*?\[([^]]+)\]',out)

def symbols(path):
    out=subprocess.check_output([elf_tool(),'--dyn-syms','--wide',path],text=True)
    imports=set(); exports=set()
    for line in out.splitlines():
        parts=line.split()
        if len(parts)<8 or not parts[0][:-1].isdigit(): continue
        _,_,_,_,bind,vis,ndx,name=parts[:8]
        if ndx=='UND' and bind!='WEAK': imports.add(name)
        elif ndx!='UND' and bind in ('GLOBAL','WEAK') and vis in ('DEFAULT','PROTECTED'):
            exports.add(name.replace('@@','@'))
            if '@@' in name: exports.add(name.split('@')[0])
    return imports,exports

def verify_so(path,work):
    data=path.read_bytes(); need(data[:7]==b'\x7fELF\x01\x01\x01' and struct.unpack_from('<HH',data,16)==(3,40),'not ARM ELF32 shared object')
    need(b'CooperChen_frames' not in data,'binary still references legacy frame packs')
    flags=struct.unpack_from('<I',data,36)[0]; need(flags>>24==5 and flags&0x600==0x400,'not EABI5 hard-float')
    needed=deps(path); need(set(needed)<=set(OEM) and {'libAppFramework.A.so','libCoreFramework.A.so','libz.so.1'}<=set(needed),f'unexpected NEEDED: {needed}')
    uses,provides=symbols(path); need('pluginAppInfo' in provides,'missing exported pluginAppInfo')
    defs=set().union(*(symbols(work/n)[1] for n in needed))
    need(not uses-defs,'missing strong versioned imports: '+str(sorted(uses-defs)))
    need('_ZTVN3bmw8RunnableE' in defs,'Runnable dlsym target absent')
    print(f'{len(uses)} strong imports resolved ({sum("3bmw" in x for x in uses)} BMW), Runnable vtable present; NEEDED: '+', '.join(needed))

def zheaders(work):
    base=os.environ.get('ZLIB_INCLUDE')
    if not base:
        if sys.platform=='darwin': base=Path(subprocess.check_output(['xcrun','--show-sdk-path'],text=True).strip())/'usr/include'
        else: base='/usr/include'
    hdr=work/'include'; hdr.mkdir()
    for n in ['zlib.h','zconf.h']: shutil.copyfile(Path(base)/n,hdr/n)
    return hdr

def build(work):
    zig=os.environ.get('ZIG','zig'); common=['-target','arm-linux-gnueabihf.2.15','-mcpu=cortex_a15+neon']
    hdr=zheaders(work); objects=[]
    for src in sorted((ROOT/'src').glob('*.cpp')):
        obj=work/(src.stem+'.o'); objects.append(obj)
        subprocess.run([zig,'c++',*common,'-std=gnu++98','-Os','-fstack-usage','-fPIC','-g0','-Wno-builtin-macro-redefined','-D__DATE__="Jan 01 1970"','-D__TIME__="00:00:00"','-fno-exceptions','-fno-rtti',
             '-fvisibility=hidden','-fvisibility-inlines-hidden','-DGAUGE_ENTRYNAV2','-I',hdr,'-c',src,'-o',obj],check=True)
    # Old OEM dynamic tables contain local _edata/_end records beyond sh_info.
    # LLD rejects those binaries. Derive link-only interfaces from the actual exports;
    # verify final imports against the untouched originals, not the interfaces.
    ifs=os.environ.get('LLVM_IFS') or shutil.which('llvm-ifs') or str(Path(elf_tool()).with_name('llvm-ifs'))
    link=[]
    for name in OEM:
        target=work/name
        if 'Framework' in name:
            target=work/('interface-'+name)
            subprocess.run([ifs,'--input-format=ELF','--strip-undefined','--strip-needed','--soname='+name,
                            '--output-elf='+str(target),work/name],check=True)
        link.append(target)
    # No Zig libc++/modern glibc at link time. Target libstdc++ supplies operator new/delete.
    subprocess.run([zig,'cc',*common,'-nostdlib','-shared','-Wl,-soname,'+SO,'-Wl,-z,defs','-Wl,--allow-shlib-undefined',
                    '-Wl,--as-needed','-Wl,--strip-all',*objects,*link,'-lc','-o',work/SO],check=True)

def resources(work):
    res=work/'jcw'; generate(res)
    files={p.name:p.read_bytes() for p in res.iterdir()}
    files['OFL.txt']=(ROOT/'res/jcw-native/OFL.txt').read_bytes()
    return files

def manifest(files): return ''.join(f'{len(files[k])} {k}\n' for k in sorted(files)).encode()
def scripts(): return {n:(ROOT/'package'/n).read_bytes() for n in SCRIPTS}
def mode(name): return 0o755 if name in SCRIPTS+[SO] else 0o644

def pack(path,files):
    files={**files,'FILES':manifest(files),**scripts()}
    with tarfile.open(path,'w',format=tarfile.USTAR_FORMAT) as t:
        for name,data in sorted(files.items()):
            m=tarfile.TarInfo('CooperChen/'+name); m.mode=mode(name); m.size=len(data)
            t.addfile(m,io.BytesIO(data))

def verify(path,work,expected):
    with tarfile.open(path) as t:
        files={}; wanted=set(expected)|{SO,'FILES',*SCRIPTS}
        for m in t:
            name=m.name.removeprefix('CooperChen/')
            need(m.isfile() and name in wanted and m.name=='CooperChen/'+name and name not in files and m.mode==mode(name),f'unexpected member/mode: {m.name}')
            files[name]=t.extractfile(m).read()
        need(files.keys()==wanted,'incomplete package')
    for n,b in {**expected,**scripts()}.items(): need(files[n]==b,'stale or incorrect target member: '+n)
    need(files['FILES']==manifest({**expected,SO:files[SO]}),'FILES mismatch')
    need(files[SO]==(work/SO).read_bytes(),'binary differs from current source/toolchain build')
    (work/'audit.so').write_bytes(files[SO]); verify_so(work/'audit.so',work)
    print(hashlib.sha256(path.read_bytes()).hexdigest(),path)

def main():
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('command',choices=['build','verify'])
    parser.add_argument('--runtime',type=Path,required=True); parser.add_argument('--package',type=Path,default=ROOT/'dist/EntryNav2/JCW-1280x480/CooperChen.tar'); a=parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp); stage(a.runtime,work); expected=resources(work)
        build(work)
        if a.command=='build':
            a.package.parent.mkdir(parents=True,exist_ok=True)
            with tempfile.TemporaryDirectory(dir=a.package.parent) as staging:
                archive=Path(staging)/a.package.name; pack(archive,{**expected,SO:(work/SO).read_bytes()})
                verify(archive,work,expected); os.replace(archive,a.package)
            print('Published:',a.package)
        else: verify(a.package,work,expected)

if __name__=='__main__':
    try: main()
    except (ValueError,KeyError,OSError,tarfile.TarError,subprocess.CalledProcessError) as exc: sys.exit(f'FAIL: {exc}')
