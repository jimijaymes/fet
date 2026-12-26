import csv,itertools,sys,numpy as np
samples=np.fromfile(sys.argv[1],dtype='float64');off=0
with open(sys.argv[2],'w') as f:
 w=csv.writer(f);w.writerow(['pad_V_per_FS','alpha','GR','rate','alias_error_relative_dB'])
 for pad,a,gr in itertools.product([.01,.03,.1],[0,.5],[1,3,6]):
  waves={}
  for sr in [48000,192000,384000,768000]:
   n=sr//10; waves[sr]=samples[off:off+n];off+=n
  def host(x):
   X=np.fft.rfft(x);Y=X[:2401].copy()*4800/len(x);Y[-1]=Y[-1].real;return np.fft.irfft(Y,n=4800)
  ref=host(waves[768000])
  for sr in [48000,192000,384000]:
   err=np.linalg.norm(host(waves[sr])-ref)/max(1e-30,np.linalg.norm(ref))
   w.writerow([pad,a,gr,sr,20*np.log10(max(1e-30,err))])
assert off==len(samples)
