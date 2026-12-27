import sys
import numpy as np
import pandas as pd
df=pd.read_csv(sys.argv[1])
x=np.fromfile(sys.argv[2],np.float32).reshape(len(df),-1)
rows=[]
for i,row in df.iterrows():
    if row.signal!=1 or row['mode'] not in (0,1): continue
    # Coherent 7 kHz input / 48 kHz, 0.2 s. The only genuine in-band
    # harmonics are DC, 7, 14, 21 kHz. Other coherent lines are aliases
    # (finite settle/numerical floor included). No phase-null claim.
    spec=np.fft.rfft(x[i].astype(float))/x.shape[1]
    allowed=[0,1400,2800,4200]
    alias=spec.copy(); alias[allowed]=0
    val=20*np.log10(np.linalg.norm(alias)/max(abs(spec[1400]),1e-20))
    thd=20*np.log10(np.linalg.norm(spec[[2800,4200]])/max(abs(spec[1400]),1e-20))
    rows.append([int(row['filter']),int(row.factor),int(row['mode']),val,thd,20*np.log10(abs(spec[1400])*2)])
out=pd.DataFrame(rows,columns=['filter','factor','mode','alias_dbc','inband_thd_dbc','fundamental_dbfs'])
out.to_csv(sys.argv[3],index=False)
print(out.to_string(index=False))
