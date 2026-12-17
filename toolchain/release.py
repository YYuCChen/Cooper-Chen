"""Offline F56 bundle. OEM libraries and legacy application never enter the output."""
import hashlib,io,json,os,struct,subprocess,sys,tarfile,tempfile,zipfile
from pathlib import Path as P
from xml.etree import ElementTree as ET
import jcw_arm as arm
out=P('out')
stage=P(sys.argv[1])
def sha(data):return hashlib.sha256(data).hexdigest()
def manifest(files):return ''.join(f'{sha(v)}  {k}\n' for k,v in sorted(files.items())).encode()
def add(path,files):
    with tarfile.open(path,'w',format=tarfile.USTAR_FORMAT) as t:
        for k,v in sorted(files.items()):
            info=tarfile.TarInfo(k);info.size=len(v)
            info.mode=0o755 if k.endswith(('.sh','.so','cooper-worker','cc7-receiver')) else 0o644
            t.addfile(info,io.BytesIO(v))
def regular(t,path):
    m=t.getmember(path);assert m.isfile()
    return t.extractfile(m).read()
def load(data):
    assert data[:7]==b'\x7fELF\1\1\1' and struct.unpack_from('<H',data,18)[0]==40
    assert struct.unpack_from('<I',data,36)[0]&0xff000600==0x05000400
    off=struct.unpack_from('<I',data,28)[0]
    size,num=struct.unpack_from('<HH',data,42)
    seq=[struct.unpack_from('<8I',data,off+i*size) for i in range(num)]
    seg=[s for s in seq if s[0]==1];assert seg and all((x[6]&3)!=3 for x in seg)
    return dict(file=len(data),load=sum(x[5] for x in seg),zero=sum(x[5]-x[4] for x in seg))
def front(path,app):
    with tarfile.open(path) as t:
        def get(n):return regular(t,app+'/'+n)
        report=load(get('lib'+app+'.so'))
        report.update(tar=path.stat().st_size,installed=sum(len(get(l.split()[1])) for l in get('FILES').decode().splitlines()))
        for n in ('Texts','Images'):
            with zipfile.ZipFile(io.BytesIO(get(app+'_ALL_'+n+'.zip'))) as z:
                report[n]=sum(i.file_size for i in z.infolist())
                if app=='CooperChen' and n=='Texts':
                    for entry in z.namelist():
                        b=z.read(entry).decode()
                        assert '1=Cooper Chen\n' in b and not any(k in b for k in ('JCW','设置','TAO','MiniStats'))
                        for s in names:assert '='+s+'\n' in b
        return report
names='日常驾驶 热车与润滑 操控与车身动态 油耗与行程 燃油修正与三元温度 保养管理 故障检查'.split()
with tarfile.open(out/'frontend.tar') as t:
    files={m.name:t.extractfile(m).read() for m in t if m.isfile() and not m.name.endswith('/FILES')}
assert len(files)==6 and all('/' in n for n in files)
root=ET.fromstring(files['CooperChen/CooperChen.xml'])
states={int(s.get('id')):s for s in root.iter('hmiState')}
assert not list(root.iter('toolbarHmiState')) and not list(root.iter('toolbarComponents'))
assert not root.findall(".//list/properties/property[@id='9']")
assert len(states)==9 and states[10].get('text')=='Cooper Chen'
assert [s.get('text') for s in states[10].findall('optionComponents/button')]==names
assert len(root.findall('.//optionComponents'))==1
for i,id in enumerate([10,15,16,17,18]):
    assert int(states[id].find('components/image').get('model'))==99+1000*i
    if i:assert states[id].get('parentId')=='10'
assert states[23].get('parentId')=='10' and states[24].get('parentId')=='23'
assert [x.tag for x in states[23].find('components')]==['button','list','checkbox']
assert states[23].find('components/list').get('action')=='31'
assert root.find(".//raListModel[@id='106']").get('modelType')=='HeaderAndDetail'
assert states[24].find('components/list').get('model')=='106'
assert not any(x in files['CooperChen/libCooperChen.so'] for x in [b'TEST_SOCKET',b'probeLoad',b'JCW Gauge'])
lib={**arm.OEM,**{f'lib{k}.so.1':f'usr/local/lib/lib{k}.so.1.6.0' for k in ['vmost','vmostclient']}}
with tarfile.open(stage/'runtime.tar') as t:
    runtime={n:regular(t,n) for n in lib.values()}
worker=out/'cooper-worker'
def read(*args):
    return subprocess.check_output([os.environ['READELF'],*args,worker],text=True)
assert '/lib/ld-linux-armhf.so.3' in read('-l')
dyn=read('-d')
needed=[l.split('[')[1].split(']')[0] for l in dyn.splitlines() if 'NEEDED' in l]
assert set(needed)<=set(lib) and 'libvmostclient.so.1' in needed
with tempfile.TemporaryDirectory(dir='work') as d:
    exports=set()
    for name in needed:
        p=P(d)/name;p.write_bytes(runtime[lib[name]])
        exports.update(arm.symbols(p)[1])
    imports=arm.symbols(worker)[0]
    assert not imports-exports,imports-exports
print('worker ARM strong imports',len(imports),'resolved',needed)
files['cooper-worker']=worker.read_bytes()
files['cc7-receiver']=(out/'cc7-receiver').read_bytes()
files['cooper-chen.service']=P('deploy/cooper-chen.service').read_bytes()
installed={('opt/hmi/data/ro/Plugins/'+k if '/' in k else ('usr/local/bin/' if k in ('cooper-worker','cc7-receiver') else 'etc/systemd/system/')+k):v for k,v in files.items()}
files.update({'FILES':arm.manifest(files),'installed.sha':manifest(installed),
              'runtime.sha':manifest(runtime)})
for n in ('sample.sh','hu.sh','seed.sh'):files[n]=P('deploy',n).read_bytes()
for n in ('NOTICE','LICENSE'):files[n]=P(n).read_bytes()
files['SHA256SUMS']=manifest(files)
target=out/'Cooper-Chen-F56-V1.0.tar'
add(target,files)
with tarfile.open(target) as t:
    assert {m.name:regular(t,m.name) for m in t}==files
digest=sha(target.read_bytes())
(out/(target.name+'.sha256')).write_text(digest+'  '+target.name+'\n')
report={'plugin':front(out/'frontend.tar','CooperChen'),'worker':load(files['cooper-worker']),
        'package':dict(tar=target.stat().st_size,installed=sum(map(len,installed.values())),unpacked=sum(map(len,files.values())),sha256=digest)}
(out/'resources.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))

