import numpy as np, scipy.io.wavfile as w, json
SR=48000
S={s['name']:s for s in json.load(open('/home/claude/renders/CLPN_testsignal.json'))['sections']}
def load(n): return w.read(f'/home/claude/renders/{n}.wav')[1].astype(np.float64)
def seg(x,name,t0=0,t1=None):
    s=S[name]; a=int((s['start']+t0)*SR); b=int((s['start']+(t1 if t1 is not None else s['len']))*SR); return x[a:b]
def harm(x,f0,nh=9):
    n=len(x); win=np.blackman(n); X=np.fft.rfft(x*win); fr=np.fft.rfftfreq(n,1/SR); cg=win.sum()/2
    out=[]
    for h in range(1,nh+1):
        k=int(round(h*f0*n/SR)); 
        if h*f0>=SR/2: out.append(0); continue
        out.append(np.sqrt(np.sum(np.abs(X[k-3:k+4])**2)/np.sum(win**2)*2)/np.sqrt(2)*np.sqrt(2))  # approx amplitude
    return np.array(out)
def harm_amp(x,f0,nh=9):
    # least squares fit of sin/cos at harmonics -> exact amplitudes and phases
    t=np.arange(len(x))/SR; cols=[]
    hs=[h for h in range(1,nh+1) if h*f0<SR/2]
    for h in hs: cols+= [np.sin(2*np.pi*h*f0*t), np.cos(2*np.pi*h*f0*t)]
    cols.append(np.ones_like(t))
    M=np.stack(cols,1); c,*_=np.linalg.lstsq(M,x,rcond=None)
    amps=np.hypot(c[0:-1:2],c[1:-1:2]); ph=np.arctan2(c[1:-1:2],c[0:-1:2])
    return amps, ph, c[-1]
