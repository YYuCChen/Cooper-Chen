"""本地会话控制。-- 后接已有授权的标准输入输出通道及接收器路径。"""
import json,os,secrets,subprocess as sp,sys,time,select,hashlib
from pathlib import Path
def receive(d,sid,cmd):
    proc=sp.Popen(cmd,stdin=sp.PIPE,stdout=sp.PIPE,bufsize=0)
    seq=gaps=drops=0
    ended=False
    sha=hashlib.sha256()
    business=0
    end=time.monotonic()+7190
    try:
        hello=b''
        while len(hello)<4:
            if not select.select([proc.stdout],[],[],8)[0]:raise TimeoutError('握手超时')
            block=os.read(proc.stdout.fileno(),4-len(hello))
            if not block:raise EOFError('通道关闭')
            hello+=block
        if hello!=b'CC7\n':raise ValueError('版本不符')
        with (d/'raw').open('xb',buffering=0) as f:
            buf=b'';due=0
            stopping=0
            while True:
                if not stopping and (time.monotonic()>=end or (d/'stop').exists()):
                    proc.stdin.write(b'X');stopping=time.monotonic()
                if stopping and time.monotonic()-stopping>6:raise TimeoutError('排空超时')
                if not stopping and time.monotonic()>=due:
                    proc.stdin.write(b'H');due=time.monotonic()+1
                    (d/'live').touch()
                if not select.select([proc.stdout],[],[],.25)[0]:continue
                data=os.read(proc.stdout.fileno(),8192)
                if not data:break
                buf+=data
                while len(buf)>=512:
                    r,buf=buf[:512],buf[512:]
                    tag,key,n,lost,*rest=r.split(b' ',6)
                    if tag!=b'CC7' or int(key)!=sid or int(n)<=seq or len(rest)!=3:raise ValueError('会话或顺序不符')
                    if ended:raise ValueError('结束后仍有记录')
                    payload=rest[-1].rstrip(b'\0')
                    ended=payload==b'END'
                    if payload.split(b' ',1)[0] in (b'C',b'G',b'S',b'F',b'Q',b'H',b'T'):
                        business+=1
                    gaps+=int(n)-seq-1;seq=int(n);drops=int(lost)
                    if f.write(r)!=512:raise OSError('短写')
                    sha.update(r)
            if not stopping:raise EOFError('通道提前关闭')
            if buf:raise ValueError('尾帧残缺')
            proc.wait(6)
    finally:
        proc.stdin.close()
        try:proc.wait(2)
        except sp.TimeoutExpired:proc.kill();proc.wait()
        (d/'live').unlink(missing_ok=True)
        (d/'exit').write_text(json.dumps(dict(code=proc.returncode,gaps=gaps,drops=drops,last=seq,ended=ended,recorded_sha256=sha.hexdigest(),business=business,complete=business>0 and ended and sys.exc_info()[0] is None and proc.returncode==0 and not gaps and not drops and seq>1)))
def main(op,path,*args):
    d=Path(path).absolute();os.umask(0o077)
    if op=='start':
        mask=int(args[0])
        if not (0<mask<32 and args[1]=='--' and args[2:]):raise SystemExit('缺少掩码或授权通道')
        d.mkdir(mode=0o700);sid=secrets.randbelow(2**32-1)+1
        (d/'id').write_text(str(sid))
        with (d/'channel.log').open('xb') as err:
            p=sp.Popen([sys.executable,__file__,'_receive',str(d),str(sid),*args[2:],'CC7',str(sid),str(mask)],stdin=sp.DEVNULL,stdout=err,stderr=err,start_new_session=True)
        for _ in range(95):
            if (d/'live').exists() or p.poll()!=None:break
            time.sleep(.1)
        if not (d/'live').exists():raise SystemExit('启动失败，检查 channel.log')
    elif op=='_receive':return receive(d,int(args[0]),args[1:])
    elif op not in ('stop','status','fetch'):raise SystemExit('start | status | stop | fetch')
    if op=='stop':
        (d/'stop').touch()
        for _ in range(80):
            if (d/'exit').exists():break
            time.sleep(.1)
    f=d/'raw';receipt=d/'exit'
    r=dict(session=(d/'id').read_text(),file=str(f),bytes=f.stat().st_size,active=(d/'live').exists() and time.time()-(d/'live').stat().st_mtime<5)
    if receipt.exists():r.update(json.loads(receipt.read_text()))
    if op=='fetch':
        with f.open('rb') as h:r['sha256']=hashlib.file_digest(h,'sha256').hexdigest()
        r['verified']=bool(receipt.exists() and not r['active'] and
                           r['bytes']==512*r.get('last',-1) and
                           r['sha256']==r.get('recorded_sha256'))
        r['complete']=bool(r.get('complete') and r['verified'])
    print(json.dumps(r))
if __name__=='__main__':main(*sys.argv[1:])
