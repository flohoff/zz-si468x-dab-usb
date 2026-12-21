# SPDX-License-Identifier: CC0-1.0
# Antenna network AC sweep; chip input and Q are assumptions
import math, os, subprocess
os.chdir(os.path.dirname(os.path.abspath(__file__)))
os.makedirs('out', exist_ok=True)
W = 2*math.pi*205e6
def L(n, a, b, l): return f"L{n} {a} {n}x {l*1e9:g}n\nR{n} {n}x {b} {W*l/25:g}\n"
def run(net, sw, cin, rin):
    if net == 'ours':
        c = "Cd a 0 0.8p\nCpad a 0 2p\nC1 a b 33p\n"+L('s','b','v',18e-9)+"C5 v 0 2.7p\n"+L('p','v','0',120e-9)+L('k','v','sw',22e-9)
    else:
        c = "C1 a v 100p\n"+L('p','v','0',120e-9)+L('k','v','sw',36e-9)
    c += "Rsw sw 0 5\n" if sw else "Rsw sw 0 1e7\nCsw sw 0 0.5p\n"
    n = f"{net}_{'closed' if sw else 'open'}_c{cin}_r{rin}"
    open(f'out/{n}.cir','w').write(f"* {n}\nV1 s 0 dc 0 ac 1\nRsrc s a 50\n{c}Cin v 0 {cin}p\nRin v 0 {rin}\n.ac lin 73 168e6 240e6\n.control\nrun\nwrdata out/{n}.txt vdb(v)\nquit 0\n.endc\n.end\n")
    subprocess.run(['ngspice','-b',f'out/{n}.cir'], capture_output=True)
    d = [[float(x) for x in l.split()] for l in open(f'out/{n}.txt')]
    v = [min(d, key=lambda q: abs(q[0]-f*1e6))[1]+6.02 for f in (174,205,240)]
    print(n, ' '.join('%.1f' % x for x in v))
print('# dB rel. to matched 50R load voltage at 174 205 240 MHz')
for net in ('ours','ds'):
    for sw in (0,1):
        for cin, rin in ((1,300),(1,2000),(2,300),(2,2000),(4,300),(4,2000),(10,2000),(20,2000),(30,2000)): run(net, sw, cin, rin)
