import pcbnew, sys, re, collections
b=pcbnew.LoadBoard(sys.argv[1])
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.WriteDRCReport(b,'/tmp/drc.rpt',pcbnew.EDA_UNITS_MILLIMETRES,True)
s=open('/tmp/drc.rpt').read()
kinds=collections.Counter(re.findall(r'^\[(\w+)\]',s,re.M))
print(kinds)
if len(sys.argv)>2:
    for blk in s.split('\n[')[1:]:
        if any(k in blk.split(']')[0] for k in sys.argv[2].split(',')):
            print('['+blk.strip()[:300]); print()
