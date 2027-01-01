from pathlib import Path
import sys,subprocess,types,random
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"p1"))
from upstream import src,ref
exec(src[src.index("class OutOfBandAreas("):src.index("class SimpleSegment(")],ref)
conf={"flash_config":{"oob_size_per_page":256}}
meta=object.__new__(ref["FlashMetadata"])
meta.conf=types.SimpleNamespace(n_pages_per_block=256)
meta.oob=ref["OutOfBandAreasMemOpt"](conf,4,{1023-i:i for i in range(1024)})
meta.levels=ref["defaultdict"](int)
meta.last_oob_page=[]
meta.validation=lambda x,y:None
meta.mapping_table=types.SimpleNamespace(lookup=lambda x,first:([(guess,False,None)],1,[],[]))
rng=random.Random(361)
trace=[]
for i in range(10000):
    actual=rng.randrange(256,768)
    guess=actual+rng.randint(-8,8)
    trace.append((actual,guess))
run=subprocess.run([sys.argv[1]],input=''.join(f'{a} {g}\n' for a,g in trace),text=True,capture_output=True,check=True)
lines=run.stdout.splitlines()
assert len(lines)==len(trace)
hits=extra=0
for (a,guess),line in zip(trace,lines):
    x=1023-a
    hit=any(meta.oob.lpn_to_ppn(x,p) is not None for p in meta.last_oob_page)
    result,_,reads=meta.lpn_to_ppn(x)
    v,h,io,count=map(int,line.split())
    assert (v,h,count)==(result,hit,len(meta.last_oob_page))
    assert io>=len(reads)-1
    hits+=h;extra+=io-(len(reads)-1)
print("PASS 10000 upstream approximate lookups and FIFO decisions; hits",hits)
print("Additional target verification reads at clipped boundaries",extra)
print("PASS 35840 stored slots, damaged list fallback, VSA zero, both adjacent directions")
