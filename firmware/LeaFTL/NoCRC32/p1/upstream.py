"""Compare cache states and packed records with pinned upstream code."""
import sys,struct,types,itertools,hashlib,subprocess,random
from pathlib import Path
from collections import OrderedDict,defaultdict,Counter
from bisect import bisect_left
import numpy as np
import bitarray,bitarray.util
if not hasattr(bitarray.util,"rindex"):
    bitarray.util.rindex=lambda bits,x: bits.index(x,0,len(bits),True)
root=Path(__file__).parent
def source(name,sha):
    b=(root/name).read_bytes()
    assert hashlib.sha256(b).hexdigest()==sha
    return b.decode()
src=source("learnedftl.py","e1ba7c0d6d1c4cf026b52089f718ce32642baceafb2f965a785c6437accea1f4")
lru=source("datacache.py","199651473f38aee9601685846dfb4fbc9183d700051d98066c7f975a1418ba35")
def classes(fp32):
    env=dict(OrderedDict=OrderedDict,defaultdict=defaultdict,bisect_left=bisect_left,
        bitarray=bitarray,zip=lambda *a:list(zip(*a)),LPN_TO_DEBUG=-1,LPN_BYTES=4,
        SUBLPN_BYTES=1,PPN_BYTES=4,FLOAT16_BYTES=2,LENGTH_BYTES=1,
        np=types.SimpleNamespace(float16=lambda v:float(np.float16(v)),unique=np.unique,diff=np.diff))
    exec(lru[lru.index("class LRUCache"):lru.index('"""',lru.index("class LRUCache"))],env)
    code=src[src.index("class SimpleSegment"):src.index("class PFTL")]
    if fp32:
        expr="intercept = -self.sint[0] * avg_slope + self.sint[1]"
        assert code.count(expr)==1
        code=code.replace(expr,expr+"\n            intercept = fp32(intercept)")
        env["fp32"]=lambda b:float(np.float32(b))
    exec(code,env)
    return env
ref=classes(False)
limited=classes(True)
