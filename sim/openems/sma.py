# SPDX-License-Identifier: CC0-1.0
from line import *
# SMA centre pad stack: shunt C from Zin of open line with and without pad
ZB=0; Z2=.2104; Z1=Z2+1.065; ZF=Z1+.2104
def sim(name,pad):
    Px=1.15; AP=1.3; w=.35; gap=.15; x0=-6; R=.7
    box=lambda p,a,b: f'<Box Priority="{p}"><P1 X="{a[0]}" Y="{a[1]}" Z="{a[2]}"/><P2 X="{b[0]}" Y="{b[1]}" Z="{b[2]}"/></Box>'
    X=(-8,5.0); Y=(-4.5,4.5); cu=''
    def plane(z,hole=AP):
        return ''.join(box(5,a,b) for a,b in [((X[0],Y[0],z),(-hole,Y[1],z)),((hole,Y[0],z),(X[1],Y[1],z)),((-hole,Y[0],z),(hole,-hole,z)),((-hole,hole,z),(hole,Y[1],z))])
    cu+=plane(Z1)+plane(Z2)+plane(ZB)
    g=w/2+gap
    cu+=box(5,(X[0],g,ZF),(-AP,Y[1],ZF))+box(5,(X[0],Y[0],ZF),(-AP,-g,ZF))+box(5,(AP,Y[0],ZF),(X[1],Y[1],ZF))+box(5,(-AP,AP,ZF),(AP,Y[1],ZF))+box(5,(-AP,Y[0],ZF),(AP,-AP,ZF))
    cu+=box(6,(x0,-w/2,ZF),(-Px,w/2,ZF))
    for sx in(-2.55,2.55):
        for sy in(-2.55,2.55): cu+=box(6,(sx-.7,sy-.7,ZB),(sx+.7,sy+.7,ZF))
    if pad:
        for z in(ZB,Z2,Z1,ZF): cu+=box(6,(-Px,-Px,z),(Px,Px,z))
        cu+=box(6,(-R,-R,ZB),(R,R,ZF))
    res=.075
    my=lambda v: .06 if abs(v)<.5 else (.1 if abs(v)<1.6 else .2)
    y=lines([-4.5,-3.25,-1.85,-1.6,-AP,-Px,-R,-g,-w/2,0,w/2,g,R,Px,AP,1.6,1.85,3.25,4.5],my)
    x=lines([-8,x0-.2,x0,x0+.2,-3.25,-1.85,-AP,-Px,-R,0,R,Px,AP,1.85,3.25,5.0],lambda v:.15 if abs(v)>1.6 else .1)
    z=lines([-2,0,Z2,Z1,ZF,ZF+.3,ZF+3],lambda v:.07 if (Z1<=v<=ZF+.3 or 0<=v<=Z2) else .25)
    zm=min(z,key=lambda q:abs(q-(Z1+.105)))
    P=lambda n,t,a,b,ex='': f'<ProbeBox Name="{n}" Number="0" Type="{t}" Weight="1" {ex}><Primitives>{box(0,a,b)}</Primitives></ProbeBox>'
    s=f'''<?xml version="1.0" encoding="UTF-8"?>
<openEMS><FDTD NumberOfTimesteps="60000" endCriteria="1e-4" f_max="1e10"><Excitation Type="0" f0="2e9" fc="2e9"/>
<BoundaryCond xmin="PEC" xmax="PEC" ymin="PEC" ymax="PEC" zmin="PEC" zmax="PEC"/></FDTD>
<ContinuousStructure CoordSystem="0"><RectilinearGrid DeltaUnit="0.001" CoordSystem="0"><XLines>{','.join('%g'%v for v in x)}</XLines><YLines>{','.join('%g'%v for v in y)}</YLines><ZLines>{','.join('%g'%v for v in z)}</ZLines></RectilinearGrid>
<Properties><Material Name="sub"><Property Epsilon="4.4"/><Primitives>{box(1,(X[0],Y[0],ZB),(X[1],Y[1],ZF))}</Primitives></Material>
<Metal Name="cu"><Primitives>{cu}</Primitives></Metal>
<LumpedElement Name="R" Direction="2" Caps="1" R="50"><Primitives>{box(5,(x0,-w/2,Z1),(x0+.2,w/2,ZF))}</Primitives></LumpedElement>
<Excitation Name="exc" Number="0" Type="0" Excite="0,0,-1"><Weight X="1" Y="1" Z="1"/><Primitives>{box(0,(x0,-w/2,Z1),(x0+.2,w/2,ZF))}</Primitives></Excitation>
{P('ut',0,(x0+.1,0,Z1),(x0+.1,0,ZF))}{P('it',1,(x0-.1,-w/2-.06,zm),(x0+.3,w/2+.06,zm),'NormDir="2"')}</Properties></ContinuousStructure></openEMS>'''
    shutil.rmtree(name,ignore_errors=True); os.mkdir(name); open(name+'/m.xml','w').write(s)
    r=subprocess.run([os.environ.get('OPENEMS',os.path.expanduser('~/opt/openEMS/bin/openEMS')),'m.xml'],cwd=name,capture_output=True,text=True); open(name+'/log','w').write(r.stdout+r.stderr)
    ld=lambda f: np.array([[float(v) for v in l.split()] for l in open(name+'/'+f) if l.strip() and l[0]!='%'])
    u,i=ld('ut'),ld('it'); f=np.array([5e8,1e9,1.5e9]); ft=lambda a:np.array([np.sum(a[:,1]*np.exp(-2j*np.pi*q*a[:,0]))*(a[1,0]-a[0,0]) for q in f])
    Y=ft(i)/ft(u); C=abs(Y.imag)/2/np.pi/f*1e12
    print(name,'cells',len(x),len(y),len(z),'C_pF(0.5,1,1.5GHz)',' '.join('%.2f'%c for c in C),'ReY(mS)',' '.join('%.2f'%(v.real*1e3) for v in Y),flush=True); return C
a=sim('sma_pad',True); b=sim('sma_nopad',False); print('pad stack C pF',a-b)
