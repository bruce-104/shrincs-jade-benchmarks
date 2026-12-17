"""Host-side Jade comparison. Inputs are public deterministic synthetic fixtures."""
import ctypes as T, hashlib, os, struct, subprocess, sys, tempfile, csv
from pathlib import Path
if not __debug__: raise RuntimeError('Assertions required')
HERE=Path(__file__).resolve().parent
OUT=HERE/'results'
PIN='6e334caaed9d0fa5177aed60881fbdacde7a9081'
PR='2c0c8fded43a42bea6d64300a1cc95f6a6f805b4'
sys.path.insert(0,str(HERE/'pr59'))
from impl import shrincs as R, caches as C
from gen_test_vectors import SIGNATURES_VALID_TEST_VEC_INPUTS,KEYGEN_TEST_VEC_INPUTS
assert Path(R.__file__).resolve()==HERE/'pr59/impl/shrincs.py'
assert hashlib.sha256(Path(C.__file__).read_bytes()).hexdigest()=='43fe81b0109f3f455f512b360e0eba4e829e924cfe96ecd4ecad1e46ee005b7b'
assert hashlib.sha256(Path(R.__file__).read_bytes()).hexdigest()=='d8667220c12ebc861b8c3c0711ac366c7ed8417e743dfb8349d86422763c0995'
DEPTHS=(31,255)
NAMES=('none','stock','pr59','ram16','stored16','cut16','half','near')
MSG=bytes(range(32))
P,U,Q=T.c_void_p,T.c_uint,T.c_uint64
buf=T.create_string_buffer
at=T.byref

class M(T.Structure):
    _fields_=[(x,Q) for x in ('cpu','wall','sha','parents','leaves')]

class Public(T.Structure):
    _fields_=[('data',T.c_ubyte*4352),('d',U),('cover',U),('mode',U)]


def lib(name):
    x=T.CDLL(str(HERE/'build'/(name+'.so')))
    x.keygen.argtypes=[P,U,P,P,P,P,P]
    x.pack.argtypes=[U,U,P,P,P,P]
    x.load_record.argtypes=[P,U,U,P,P,P]
    x.checked.argtypes=[P,P,P,P,Q,P,Q,P,Q,P,P]
    x.verify_msg.argtypes=[P,Q,P,Q,P,P,Q,P]
    assert x.public_bytes()==T.sizeof(Public)
    assert x.pad_size()==(8 if name=='parity' else 4)
    return x


def methods(d):
    return NAMES if d==255 else NAMES[:6]


def limit(d,name):
    return min(d,{'cut16':16,'half':(d+1)//2,'near':max(1,d-15)}.get(name,d))


def payload(d,name):
    return 0 if name=='none' else 16*(limit(d,name)+1+((d-1)//16 if name=='stored16' else 0))


def seed(t):
    # Jade RPC passes a SHA-512 digest of the 32-byte input to shr_keygen.
    return hashlib.sha512(bytes([t])*32).digest()[:48]


def gen(x,d,t=0,custom=None):
    sk,pk,raw,sl=map(buf,(82,48,4112,8208))
    m=M()
    assert x.keygen(seed(t) if custom is None else custom,d,sk,pk,raw,sl,at(m))
    assert sk.raw[64:66]==bytes((0,d)) and sk.raw[32:64]+sk.raw[66:]==pk.raw
    assert sl.raw[:16]==pk.raw[16:32] and raw.raw[:16]==pk.raw[32:]
    return (sk.raw,pk.raw,raw.raw[:16*(d+2)],sl.raw),m


def pack(x,key,v):
    sk,pk,raw,_=key
    d=sk[65]
    p=Public()
    m=M()
    k=x.pack(d,NAMES.index(v),raw,pk,at(p),at(m))
    assert k==(payload(d,v)+16 if v!='none' else 0)
    return bytes(p.data[:k]),m


def store_file(x,key,v,folder):
    record,m=pack(x,key,v)
    path=Path(folder)/v
    if v!='none': path.write_bytes(record)
    return path,m


def load(x,key,v,path,success=True):
    sk,pk,_,_=key
    p=Public()
    m=M()
    ok=x.load_record(os.fsencode(path),sk[65],NAMES.index(v),pk,at(p),at(m))
    assert bool(ok)==success
    return p,m


def call(x,key,p,i,next_ctr=None,msg=MSG,ctx=b'',success=True):
    sk,pk,_,_=key
    nxt=Q(i) if next_ctr is None else next_ctr
    m=(M*3)()
    output=buf(4619)
    n=x.checked(at(p),sk,pk,msg,len(msg),ctx,len(ctx),at(nxt),i,output,m)
    assert bool(n)==success,(i,p.d,p.mode,n)
    if success:
        k=min(i+1,sk[65])
        assert nxt.value==i+1 and n==531+(min(k,64)+7)//8+16*k
    return output.raw[:n],m[0],m[1],m[2]


def cold(key,v,path,i):
    sk,pk,_,_=key
    out=subprocess.check_output([str(HERE/'build/cold'),str(sk[65]),str(NAMES.index(v)),str(path)],
       input=sk+pk+MSG+struct.pack('=Q',i))
    obs=(M*5).from_buffer_copy(out)
    off=T.sizeof(obs)
    rss=struct.unpack_from('=Q',out,off)[0]
    return out[off+8:],list(obs),rss


def write(name,rows):
    with (OUT/name).open('w',newline='') as f:
        w=csv.DictWriter(f,list(rows[0]))
        w.writeheader()
        w.writerows(rows)
