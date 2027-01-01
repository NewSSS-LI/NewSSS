from upstream import ref,limited,root
import sys,random,csv,subprocess
rng=random.Random(20261223)
def predictions(env,g,pairs):
    a=env["PLR"](g).learn(pairs)
    out=[s.get_y(x,False) for s in a for x,y in s._points]
    assert len(out)==len(pairs)
    return len(a),out
batches=[]
for i in range(512):
    base=rng.randrange(32768)*256
    n=[1,8,16,32,64,96,128,256][i%8]
    xs=sorted(base+k for k in rng.sample(range(256),n))
    y=rng.randrange(8,8388608-256)
    batches.append((xs,y))
with (root/'gamma.csv').open("w",newline="") as f:
    w=csv.writer(f)
    w.writerow("gamma,points,upstream_segments,c_segments,packed_bytes,bitmap_bytes,upstream_inexact,c_inexact,upstream_max,c_max,changed_vs_upstream,changed_vs_fp32,above_gamma,unresolved".split(","))
    for g in [0.5,1,2,4,8,16]:
        inp=''.join(f'{g} {len(xs)} {y} '+ ' '.join(map(str,xs))+'\n' for xs,y in batches)
        rows=subprocess.run([sys.argv[1]],input=inp,capture_output=True,text=True,check=True).stdout.splitlines()
        assert len(rows)==len(batches)
        a=b=bp=bits=n=bad=badc=wide=widec=delta=fp=over=lost=0
        for line,(xs,y) in zip(rows,batches):
            pairs=[(x,y+j) for j,x in enumerate(xs)]
            seg,orig=predictions(ref,g,pairs)
            _,rounded=predictions(limited,g,pairs)
            cnt,sz,bitmap,*actual=map(int,line.split())
            assert len(actual)==len(xs)
            a+=seg;b+=cnt;bp+=sz;bits+=bitmap
            for j,(u,v,q) in enumerate(zip(orig,actual,rounded)):
                truth=y+j;n+=1
                e=abs(u-truth);ec=abs(v-truth)
                bad+=e!=0;badc+=ec!=0
                wide=max(wide,e);widec=max(widec,ec)
                delta+=u!=v;fp+=q!=v;over+=ec>g
                # Each batch owns consecutive physical pages; check reverse membership.
                found=[z for z in range(v-4,v+5) if y<=z<y+len(xs) and xs[z-y]==xs[j]]
                lost+=found!=[truth]
        result=[g,n,a,b,bp,bits,bad,badc,wide,widec,delta,fp,over,lost]
        print(result,flush=True);w.writerow(result);f.flush()
        assert lost==0 and widec<=4 and over==0
