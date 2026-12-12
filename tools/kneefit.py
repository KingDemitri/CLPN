import sys; sys.path.insert(0,'.')
from common import *
from scipy.optimize import minimize
t=np.arange(4800*4)/(SR*4)
lv=S['stair_1k']['levels_db']
def kclip(x,k):
    ax=np.abs(x); y=np.minimum(ax,1.0)
    if k>1e-6:
        m=(ax>1-k)&(ax<1+k); y=np.where(m, ax-(ax-(1-k))**2/(4*k), y)
    return np.sign(x)*y
def curve(x,w,k,ew):
    ax=np.abs(x); even=-0.024217*ax**3/(1+(ax/0.9636)**4.889)
    return (1-w)*kclip(x,k)+w*x/np.sqrt(1+x*x)+ew*even
def harms(f,A):
    y=f(A*np.sin(2*np.pi*1000*t)); Y=np.fft.rfft(y)/(len(t)/2); a=np.abs(Y[[100*h for h in (1,2,3,5)]]); return a
def meas(n):
    T=load(n)[:,0]; out=[]
    for i,L in enumerate(lv):
        if L<-24: continue
        y=seg(T,'stair_1k',i*.4+.15,i*.4+.39); a,_,_=harm_amp(y,1000,5); out.append((L,a[0],a[1],a[2],a[4]))
    return out
def cost(p,M,ew):
    w,k=p
    if not (0<=w<=1 and 0<=k<=1): return 1e9
    c=0
    for L,f1,f2,f3,f5 in M:
        a=harms(lambda x:curve(x,w,k,ew),10**(L/20))
        c+= (20*np.log10(a[0]/f1))**2*4 + (20*np.log10(a[2]/f3))**2 + 0.3*(20*np.log10(a[3]/f5))**2*(f5/f1>1e-4)
    return c
if __name__=='__main__':
    for n,kn in [('M',.15),('N',.25),('C',.5),('D',1.0)]:
        M=meas(n); ew=min(1,4*kn)
        best=min((minimize(cost,[w0,k0],args=(M,ew),method='Nelder-Mead') for w0 in [.03,.3,.9] for k0 in [.05,.2,.5]),key=lambda r:r.fun)
        print(n,kn,'w=%.4f k=%.4f  rms err %.2f dB'%(best.x[0],best.x[1],np.sqrt(best.fun/len(M)/5.3)))
