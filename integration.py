"""Headless smoke test for the native binary, launcher and IPC."""
import os,socket,threading,subprocess,time,struct,tempfile,pathlib
from pathlib import Path
run=tempfile.TemporaryDirectory(dir='.')
base=Path(run.name).resolve()
os.environ.update(HOME=str(base),XDG_RUNTIME_DIR=str(base),WAYLAND_DISPLAY='fake',HYPRLAND_INSTANCE_SIGNATURE='test')
subprocess.run(['make','install'],check=True)
code=Path("main.c").read_text()
a=code.index("static int ipc(")
b=code.index("static Json query(")
code=code[:a]+"""
static int ipc(const char *file){
    static int idx=0;
    if(strstr(file,"socket2"))return 11;
    return 12+idx++;
}
"""+code[b:]
(base/"test.c").write_text(code)
subprocess.run(["cc","-O2","-I.",str(base/"test.c"),"-o",str(base/".local/lib/hyprcats/app"),"-l:libwayland-client.so.0","-l:libjson-c.so.5","-lm"],check=True)
pairs=[socket.socketpair() for _ in range(12)]
os.environ["WAYLAND_SOCKET"]="10"
state=[1,0]
def query():
    for c,_ in pairs[2:]:
        with c:
            r=c.recv(128)
            if r==b'j/monitors':c.sendall(b'[{"activeWorkspace":{"id":%d},"specialWorkspace":{"id":0}}]'%state[0])
            elif r==b'j/workspaces':c.sendall(b'[{"id":1,"windows":%d}]'%state[1])
            else:raise ValueError(r)
def u(i):return struct.pack('I',i)
def string(s):
    v=s.encode()+b'\0'
    return u(len(v))+v+b'\0'*(-len(v)%4)
def num(b,i=0):return struct.unpack_from('I',b,i)[0]
counts=[0,0,0]
def wayland():
    c=pairs[0][0]
    def event(o,k,p=b''): c.sendall(u(o)+u(((len(p)+8)<<16)+k)+p)
    r=c.makefile('rb')
    obj={1:'display'}
    gl=['wl_compositor','wl_shm','wl_subcompositor','wl_seat','zwlr_layer_shell_v1','wp_viewporter']
    while True:
        h=r.read(8)
        if not h:return
        i=num(h);k=num(h,4)&65535
        p=r.read((num(h,4)>>16)-8)
        typ=obj[i]
        if typ=='display' and k==1:
            obj[num(p)]='registry'
            for j,g in enumerate(gl): event(num(p),0,u(j+1)+string(g)+u(1))
        elif typ=='display':
            event(num(p),0,u(0));event(1,1,p)
        elif typ=='registry':
            obj[num(p,len(p)-4)]=gl[num(p)-1]
            if gl[num(p)-1]=='wl_seat':event(num(p,len(p)-4),0,u(1))
        elif typ=='wl_shm':obj[num(p)]='pool'
        elif typ=='pool' and k==0:obj[num(p)]='buf'
        elif typ=='wl_compositor':obj[num(p)]='region' if k else 'surf'
        elif typ=='wl_subcompositor':obj[num(p)]='sub'
        elif typ=='wp_viewporter':obj[num(p)]='vp'
        elif typ=='wl_seat':obj[num(p)]='ptr'
        elif typ=='zwlr_layer_shell_v1':
            obj[num(p)]='layer';counts[0]+=1
            event(num(p),0,u(123)+u(1280)+u(720))
        elif typ=='layer' and k==7:counts[1]+=1
        elif typ=='surf' and k==1:
            counts[2]+=1;event(num(p),0)
for f in query,wayland:threading.Thread(target=f,daemon=True).start()
def mapfds():
    import fcntl
    fds=[fcntl.fcntl(c.fileno(),fcntl.F_DUPFD,50) for _,c in pairs]
    for i,fd in enumerate(fds):os.dup2(fd,10+i)
def ctl(arg):
    subprocess.run([base/'.local/bin/hyprcats',arg],check=True,timeout=6,close_fds=False,preexec_fn=mapfds)
try:
    ctl('on');ctl('on')
    sock=pairs[1][0]
    time.sleep(2)
    print(counts)
    assert counts[0]==1 and counts[2]>=3
    app=base/".local/lib/hyprcats/app"
    processes=[p.parent for p in Path('/proc').glob('[0-9]*/exe') if p.resolve()==app]
    assert len(processes)==1
    proc=processes[0]
    print([x for x in (proc/"status").read_text().splitlines() if 'VmRSS' in x])
    def ticks():
        return sum(map(int,(proc/'stat').read_text().split()[13:15]))
    start=ticks()
    time.sleep(2)
    print("idle CPU seconds",(ticks()-start)/os.sysconf("SC_CLK_TCK"))
    state[1]=1
    sock.sendall(b'openwindow>>test\n')
    time.sleep(.65)
    assert counts[1]==1,counts
    before=counts[2]
    time.sleep(.25)
    assert before==counts[2]
    state[0]=2
    sock.sendall(b'workspacev2>>2,2\n')
    time.sleep(.25)
    assert counts[0]==2,counts
finally:
    print((base/'hyprcats/log').read_text())
    ctl('off');ctl('off')
assert not (proc/'exe').exists()
print('OK',counts)
