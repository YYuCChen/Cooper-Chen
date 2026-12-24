"""Only a temporary root and mocked OS operations. No legacy lifecycle."""
import hashlib,os,subprocess,tempfile,sys,tarfile
from pathlib import Path as P
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
stage=P(sys.argv[1])
mock=r'''
BASE=$(cd ../fake && pwd)
[ "$BASE" = "$FIXTURE" ] && [ -f "$BASE/proc/mounts" ] || exit 91
uname(){ case "$1" in -s)echo Linux;;-m)echo armv7l;; esac; }
id(){ echo 0; }
df(){ [ "$1" = -Pk ] || exit 89; echo "a 1 1 $FREE"; }
sleep(){ if [ -L "$BASE/proc/4/maps" ] && [ "$FAILAT" = transient ];then unlink "$BASE/proc/4/maps"; touch "$BASE/proc/4/maps"; fi; }
stat(){
 [ "$1" != -f ] || { echo "10000 5000";return; }
 case "$2" in
 %i) echo 333;;
 %d) echo 1;;
 %u:%g:%a) case "$3" in */run/cooper-chen.sock) echo 1:2:600;; *) echo "0:0:$(/usr/bin/stat -f %Lp "$3")";; esac;;
 *) echo 1:2;;
 esac
}
chown(){ :; }
mount(){ case "$2" in remount,rw)mode=rw;;remount,ro)mode=ro;;*)exit 90;;esac;echo "root / ext4 $mode,relatime" > "$BASE/proc/mounts";echo 'x /var/local ext4 rw,noexec' >> "$BASE/proc/mounts"; }
sync(){ :; }
mv(){ if [ "$FAILAT" = "$1" ];then exit 45;fi;command mv "$@"; }
pidof(){ if [ "$1" = HmiMain3D ];then echo 2;else echo 3;fi; }
systemctl(){
 case "$*" in
 'show HmiMain3D.service -p MainPID') echo MainPID=2;;
 'show cooper-chen.service -p MainPID') echo MainPID=3;;
 'start cooper-chen.service') python3 -c 'import socket,os;s=socket.socket(socket.AF_UNIX);s.bind("../fake/run/cooper-chen.sock");os.chmod("../fake/run/cooper-chen.sock",0o600)';ln -s /usr/local/bin/cooper-worker "$BASE/proc/3/exe";;
 'stop cooper-chen.service') rm -f "$BASE/run/cooper-chen.sock" "$BASE/proc/3/exe";;
 esac
}
'''
with tempfile.TemporaryDirectory(dir='work') as tmp:
    w=P(tmp).resolve();root=w/'fake'
    def file(n,b=b''):
        f=root/n;f.parent.mkdir(parents=True,exist_ok=True);f.write_bytes(b);return f
    for n in ['opt/hmi/data/ro/Plugins','usr/local/bin','etc/systemd/system/multi-user.target.wants','run','tmp']:
        (root/n).mkdir(parents=True)
    data=[file('var/local/data/CooperChen/'+n,n.encode()) for n in ('settings.txt','pause.pending','fuel-cal.txt','gauge-app.log','max.txt')]
    data.append(file('var/local/data/MiniStatsApp/log',b'keep'))
    data[3].write_text("onInit: base onInit -> 1\nstable for 120 s: crash guard reset\n")
    uptime=file("proc/uptime",b"130 200")
    initial=[sha(x) for x in data]
    maps=file('proc/2/maps');file('proc/2/comm',b'HmiMain3D\n');file('proc/2/status',b'Uid: 1 1\nGid: 2 2\n')
    for i in ('2','3'):file('proc/'+i+'/stat',b'1 '*23)
    file('proc/3/maps')
    mounts=file('proc/mounts',b'rootfs / rootfs rw 0 0\nroot / ext4 ro,relatime\nx /var/local ext4 rw,noexec\n')
    sh=P('deploy/hu.sh').read_text().replace('command df "$@"','mockdf "$@"')
    mock=mock.replace('df(){','mockdf(){')
    assert sh.count('\nop=$1')==1
    for v in ('7',):
        d=w/v;d.mkdir()
        package=P('out/Cooper-Chen-F56-V1.1.tar')
        with tarfile.open(package) as t:
            for m in t:
                assert m.isfile() and '..' not in m.name and not m.name.startswith('/')
                p=d/m.name;p.parent.mkdir(exist_ok=True);p.write_bytes(t.extractfile(m).read())
    runner=sh.replace('cd "$(dirname "$0")"',':').replace('\nop=$1','\n'+mock+'\nop=$1').encode()
    with tarfile.open(stage/'runtime.tar') as t:
        for line in (w/'7/runtime.sha').read_text().splitlines():
            n=line.split()[1];file(n,t.extractfile(n).read())
    def run(v,action,err='',free=99999,fail=''):
        d=w/str(v)
        r=subprocess.run(['/bin/sh','-s','--',action,action,'F56-PARKED',sha(d/'SHA256SUMS')],cwd=d,input=runner,env=dict(os.environ,COPYFILE_DISABLE='1',FREE=str(free),FAILAT=str(fail),FIXTURE=str(root)),capture_output=True,timeout=20)
        print(v,action,r.returncode,r.stderr.decode().strip())
        assert (r.returncode!=0 and (err=='*' or err.encode() in r.stderr)) if err else r.returncode==0,r.stderr
        if not folder.with_name("kept").exists(): assert initial==[sha(x) for x in data]
        assert ' ro,' in mounts.read_text()
    exe=root/'usr/local/bin/cooper-worker'
    lib=root/'opt/hmi/data/ro/Plugins/CooperChen/libCooperChen.so'
    mapped='4000-5000 r-xp 00000000 00:01 333 '+str(lib)
    folder=data[0].parent
    folder.rename(folder.with_name('kept'))
    run('7','preflight');run('7','prepare');run('7','empty')
    assert (folder/'settings.txt').read_bytes() == b'0\n'
    (folder/'settings.txt').unlink()
    folder.rmdir();folder.with_name('kept').rename(folder)
    run('7','empty')
    run('7','install','space',1)
    run('7','install','*',fail=root/'etc/systemd/system/cooper-chen.service.new')
    assert exe.exists()
    unknown=file('opt/hmi/data/ro/Plugins/CooperChen.new/.unknown',b'untouched')
    run('7','recover-parts','unknown component');assert unknown.read_bytes()==b'untouched'
    unknown.unlink();run('7','recover-parts');run('7','empty')
    service=data[0].parent
    def migrate():
        sh=P('deploy/seed.sh').read_text().replace('/var/local/data/CooperChen',str(service)).replace('dir='+str(service),'dir="'+str(service)+'"').replace('\nsync\n','\n:\n')
        subprocess.run(['/bin/sh','-s','--','work/fixture.seed'],input=sh.encode(),check=True)
    assert not list(service.glob('service.*'))
    P('work/fixture.seed').write_text('fixture')
    migrate();migrate()
    assert (service/'service.seed').read_bytes()==P('work/fixture.seed').read_bytes()
    data.extend([service/'service.seed',file('var/local/data/CooperChen/service.v1',b'manual'),file('var/local/data/CooperChen/service.bak',b'previous')])
    initial[:]=[sha(x) for x in data];migrate()
    rx=root/'usr/local/bin/cc7-receiver'
    run('7','install');assert sha(rx)==sha(w/'7/cc7-receiver');maps.write_text(mapped);uptime.write_bytes(b'20 30');run('7','verify','short uptime');uptime.write_bytes(b'130 200');run('7','verify')
    maps.write_text(mapped+' (deleted)');run('7','verify','mapping')
    run('7','park');run('7','unpark','mapping')
    maps.write_text('');run('7','unpark');run('7','ready');run('7','remove');assert not rx.exists()
    run('7','empty')
    print('PASS install, verify, interrupted install, remove, low space, mappings and data retention')
