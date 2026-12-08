import re,collections,subprocess,sys
subprocess.run(['python3','drc.py',sys.argv[1] if len(sys.argv)>1 else 'munink.kicad_pcb','x'],capture_output=True)
s=open('/tmp/drc.rpt').read()
c=collections.Counter()
skip=set(sys.argv[2].split(',')) if len(sys.argv)>2 else {'lib_footprint_issues','silk_overlap','silk_over_copper','silk_edge_clearance'}
for b in s.split('\n[')[1:]:
    kind=b.split(']')[0]
    if kind not in skip:
        items=re.findall(r'@\(([\d.]+) mm, ([\d.]+) mm\): (.*)',b)
        c[(kind,' | '.join(re.sub(r', length.*','',i[2]) for i in items))]+=1
print(collections.Counter(k[0] for k in c.elements()))
for k,v in sorted(c.items()): print(v,k)
