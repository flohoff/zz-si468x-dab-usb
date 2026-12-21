# SPDX-License-Identifier: CC0-1.0
import numpy as np, subprocess, os, sys, math, shutil
H=0.2104; T=0.035; ER=4.4
def lines(pts,mx,ratio=1.35):
    # graded mesh through fixed points
    pts=sorted(set(round(p,5) for p in pts)); out=[]
    for a,b in zip(pts,pts[1:]):
        n=max(1,int(math.ceil((b-a)/mx(0.5*(a+b))))); out+=list(np.linspace(a,b,n,endpoint=False))
    return out+[pts[-1]]
def run(name,w,gap,res=0.03,er=ER,h=H):
    ytot=3.0; ztop=3.0
    g0=w/2+gap if gap else None
    yp=[-ytot,-w/2,0,w/2,ytot]
    fine=w/2+(gap or 0)+.3
    yp+=[-fine,fine]+([-g0,g0] if gap else [])
    my=lambda y: res if abs(y)<fine else .15
    mz=lambda z: (T/2 if h<=z<=h+T else (res if z<h+T+.3 else .2))
    y=lines(yp,my); z=lines([0,h,h+T,h+T+.3,ztop],mz)
    x=list(np.arange(-12,12.01,.2))
    box=lambda p,a,b: f'<Box Priority="{p}"><P1 X="{a[0]}" Y="{a[1]}" Z="{a[2]}"/><P2 X="{b[0]}" Y="{b[1]}" Z="{b[2]}"/></Box>'
    cond=box(10,(-12,-w/2,h),(12,w/2,h+T))
    if gap: cond+=box(10,(-12,g0,h),(12,ytot,h+T))+box(10,(-12,-ytot,h),(12,-g0,h+T))
    m=lambda a,b: (a+b)/2
    yi=lambda v:min(y,key=lambda q:abs(q-v))
    P=lambda n,t,a,b,ex='': f'<ProbeBox Name="{n}" Number="0" Type="{t}" Weight="1" {ex}><Primitives>{box(0,a,b)}</Primitives></ProbeBox>'
    xv=0.0
    # current loop around trace, between trace and pour/edge
    ly=(w/2+(gap/2 if gap else .15)); lz0=h-.5*(h/ max(1,round(h/res)) ) ; lz1=h+T+.06
    s=f'''<?xml version="1.0" encoding="UTF-8"?>
<openEMS><FDTD NumberOfTimesteps="40000" endCriteria="1e-5" f_max="2e10"><Excitation Type="0" f0="1e10" fc="1e10"/>
<BoundaryCond xmin="PML_8" xmax="PML_8" ymin="PEC" ymax="PEC" zmin="PEC" zmax="PEC"/></FDTD>
<ContinuousStructure CoordSystem="0"><RectilinearGrid DeltaUnit="0.001" CoordSystem="0"><XLines>{','.join('%g'%v for v in x)}</XLines><YLines>{','.join('%g'%v for v in y)}</YLines><ZLines>{','.join('%g'%v for v in z)}</ZLines></RectilinearGrid>
<Properties><Material Name="sub"><Property Epsilon="{er}"/><Primitives>{box(1,(-12,-ytot,0),(12,ytot,h))}</Primitives></Material>
<Metal Name="cu"><Primitives>{cond}</Primitives></Metal>
<Excitation Name="exc" Number="0" Type="0" Excite="0,0,-1"><Weight X="1" Y="1" Z="1"/><Primitives>{box(0,(-8,-w/2,0),(-8,w/2,h))}</Primitives></Excitation>
{P('ut',0,(xv,0,0),(xv,0,h))}{P('it',1,(xv+.1,-ly,lz0),(xv+.1,ly,lz1),'NormDir="0"')}</Properties></ContinuousStructure></openEMS>'''
    d=name; shutil.rmtree(d,ignore_errors=True); os.mkdir(d); open(d+'/m.xml','w').write(s)
    r=subprocess.run([os.environ.get('OPENEMS',os.path.expanduser('~/opt/openEMS/bin/openEMS')),'m.xml'],cwd=d,capture_output=True,text=True)
    open(d+'/log','w').write(r.stdout+r.stderr)
    if not os.path.exists(d+'/ut'): print(name,'no probe',r.stdout[-400:],r.stderr[-300:]); return
    ld=lambda f: np.array([[float(v) for v in l.split()] for l in open(d+'/'+f) if l.strip() and l[0]!='%'])
    u,i=ld('ut'),ld('it')
    f=np.array([2e9,4e9,6e9]); ft=lambda a:[np.sum(a[:,1]*np.exp(-2j*np.pi*q*a[:,0]))*(a[1,0]-a[0,0]) for q in f]
    Z=np.array(ft(u))/np.array(ft(i))
    print(name,'cells %dx%dx%d'%(len(x),len(y),len(z)),'Z(2,4,6GHz)=',' '.join('%.1f%+.1fj'%(abs(v.real),v.imag) for v in Z),flush=True)
def hj(w,h,er,t=T):
    we=w+t/math.pi*math.log(4*math.e/math.sqrt((t/h)**2+(1/(math.pi*(w/t+1.1)))**2)); we=w+(we-w)*(1+1/er)/2
    u=we/h; e=(er+1)/2+(er-1)/2*(1+12/u)**-.5
    f=6+(2*math.pi-6)*math.exp(-(30.666/u)**.7528)
    return 60/math.sqrt(e)*math.log(f/u+math.sqrt(1+4/u/u))
if __name__=='__main__':
    print('formula microstrip 0.35: %.1f'%hj(.35,H,ER))
    run('ms35',.35,0); run('cpw35',.35,.15)
