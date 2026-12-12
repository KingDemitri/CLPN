import sys; sys.path.insert(0,'/home/claude/ana')
from common import *
from scipy.signal import fftconvolve
N=96; D=24
def fitfir(O,T,a=int(1*SR),b=int(41*SR)):
    X=np.stack([np.roll(O,k-D)[a:b] for k in range(N)],1); h,*_=np.linalg.lstsq(X[::4],T[a:b][::4],rcond=None); return h
def eq(x,h): y=fftconvolve(x,h)[: len(x)+N]; return y[D:D+len(x)]
names=sys.argv[1] if len(sys.argv)>1 else 'BCDJLI'
secs=['stair_1k','stair_100','sweep_-12','sweep_+6','burst_200','imd_60_2k','asym_150','drumloop']
print('     '+' '.join(f'{s[:9]:>9s}' for s in secs))
for n in names:
    T=load(n)[:,0]; O=w.read(f'/home/claude/ana/ours/{n}.wav')[1][:,0].astype(float)
    # fit on the linear-ish sweep_-12 and stair low steps only
    s=S['sweep_-12']; a=int(s['start']*SR); b=int((s['start']+s['len'])*SR)
    h=fitfir(O,T,a,b); O=eq(O,h)
    print(f'{n}:   '+' '.join(f'{10*np.log10(np.sum((seg(O,s)-seg(T,s))**2)/np.sum(seg(T,s)**2)):9.1f}' for s in secs))
