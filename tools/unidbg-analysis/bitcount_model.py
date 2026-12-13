import re,glob,math
SRC='third_party/l2hc-native/src/l2hc_native.c'
TBL='third_party/l2hc-native/src/l2hc_tables.h'
s=open(TBL).read()
def tab(name):
    m=re.search(name+r'\[[^\]]*\]\s*=\s*\{([^}]*)\}',s)
    return [int(x) for x in re.findall(r'-?\d+',m.group(1))]
T1=[tab('HUF_ENC_1TUP_THREE_%d'%i) for i in range(1,5)]
T2=[tab('HUF_ENC_2TUP_TWO_%d'%i) for i in range(1,5)]
T4=[tab('HUF_ENC_4TUP_ONE_%d'%i) for i in range(1,5)]
DIFF=tab('HUF_ENC_DIFF_SF')
src=open(SRC).read()
def arr2(name):
    m=re.search(name+r'\[2\]\[32\]\s*=\s*\{(.*?)\};',src,re.S)
    return [[int(x) for x in re.findall(r'-?\d+',z)] for z in m.group(1).split('},')]
PS,PL,PBDS=arr2('HW_PACK_START'),arr2('HW_PACK_LIMIT'),arr2('HW_PACK_BD')

def sf_diff_bits(sf):
    b=5  # sf0 5bit
    for i in range(1,32):
        d=min(abs(sf[i]-sf[i-1]),6)
        b+=DIFF[d*3+2]+(1 if d>0 else 0)
    return b

def pack_bits(spec,SF,scale,ch):
    # quantize with Huawei formula
    q=[0]*960
    bdarr=[]
    for bnd in range(32):
        sf=SF[bnd];bd=max(sf-scale,0);qs=min(sf,scale)
        bdarr.append(bd)
        if bd<=0:continue
        mx=(1<<bd)-1;rnd=0.375 if bd==1 else 0.5
        step=2.0**qs
        for k in range(PS[ch][bnd],PL[ch][bnd]+1):
            v=int(abs(spec[k])*0.5/step+rnd)
            q[k]=min(v,mx) if mx>0 else 0
    bits=0
    # 1tup MSB+LSB: choose best table (min bits) like select_1tup
    best1=min(range(4),key=lambda t:sum(T1[t][min(q[k]>>(bdarr[bnd]-3),7)*3+2] for bnd in range(32) if bdarr[bnd]>=3 for k in range(PS[ch][bnd],PL[ch][bnd]+1)))
    for bnd in range(32):
        bd=bdarr[bnd]
        if bd<3:continue
        shift=bd-3
        for k in range(PS[ch][bnd],PL[ch][bnd]+1):
            msb=min(q[k]>>shift,7);bits+=T1[best1][msb*3+2]
        bits+=(PL[ch][bnd]-PS[ch][bnd]+1)*shift
    # 2tup
    acc=count=0;best2=0
    for bnd in range(32):
        if bdarr[bnd]!=2:continue
        acc=acc;count=count
    # approximate 2tup/4tup with avg table1 len (fine-tuning later)
    for bnd in range(32):
        if bdarr[bnd]==2:bits+=int((PL[ch][bnd]-PS[ch][bnd]+1)*2.0)
        if bdarr[bnd]==1:bits+=int((PL[ch][bnd]-PS[ch][bnd]+1)*0.96)
    # sign bits for q>0 in bd>=1
    for k in range(960):
        if q[k]>0:bits+=1
    return bits,q,bdarr

def frame_bits(spec0,spec1,SF0,SF1,sc0,sc1):
    b0,_,bd0=pack_bits(spec0,SF0,sc0,0)
    b1,_,bd1=pack_bits(spec1,SF1,sc1,1)
    return 21+sf_diff_bits(SF0)+sf_diff_bits(SF1)+1+6+6+b0+b1+1+1
