"""Run against the host render bridge and the unmodified Guitarix reference adapter."""
import ctypes as C
import itertools
import sys
import numpy as np

lib = C.CDLL(sys.argv[1])
ref = C.CDLL(sys.argv[2])
floats = np.ctypeslib.ndpointer(dtype=np.float32, flags="C_CONTIGUOUS")
lib.render.argtypes = [C.c_int, floats, C.c_int]
ref.reference.argtypes = [C.c_float]*3 + [floats, C.c_int]
t = np.arange(44100)/44100

def run(effect, knobs, x):
    lib.setup(effect, (C.c_uint8*len(knobs))(*knobs))
    y = x.astype('f')
    lib.render(effect, y, len(y))
    assert np.isfinite(y).all()
    return y

def rms(x):
    return np.sqrt(np.mean(x*x))

def db(ratio):
    return 20*np.log10(max(1e-15, ratio))

x = .12*np.sin(2*np.pi*31*t) + .08*np.sin(2*np.pi*329*t)
for effect in range(3):
    for knobs in itertools.product([0,100], repeat=6 if effect==2 else 4):
        y = run(effect, knobs, x)
        assert max(abs(y)) < 8  # linear float bus can carry levels above full scale
    for f in [31,82,330,1000,4000]:
        tone=.01*np.sin(2*np.pi*f*t)
        gains=[]
        for control in [0,50,100]:
            q=[50,control,50,100] if effect!=2 else [10,control,60,100,100,67]
            gains.append(round(db(rms(run(effect,q,tone)[22050:])/rms(tone[22050:])),2))
        print(effect, f, 'gain dB', gains)
    if effect==2:
        q=[0,92,100,100,100,100]
        y=run(effect,q,x*20)
        assert np.allclose(y,20*run(effect,q,x),atol=0.001)
        assert np.allclose(y,run(effect,q[:-1]+[67],x*20)*10**.3,atol=0.001)
        print('Mistress linear peak',max(abs(y)))
        continue
    for f in [30.87,41.20,82.41]:
        dry=(.12*np.sin(2*np.pi*f*t)).astype('f')
        wet=run(effect,[100,50,50,100],dry)
        for mix in [0,25,50,75,100]:
            y=run(effect,[100,50,50,mix],dry)
            assert np.allclose(y,(1-mix*.01)*dry+mix*.01*wet,atol=1e-6)
            if mix==50:
                print(effect,f,'sum relative to stronger half dB', db(rms(y[22050:])/(.5*max(rms(wet[22050:]),rms(dry[22050:])))))
# A short static comb with no feedback passes the five-string fundamental.
low_b=.05*np.sin(2*np.pi*30.87*t)
for matrix in [0,100]:
    y=run(2,[0,0,0,matrix,100,67],low_b)
    assert abs(db(rms(y[22050:])/rms(low_b[22050:])))<0.2
# Brightness rises clockwise at settled settings on the same distorted input.
high=.04*np.sin(2*np.pi*3000*t)
rat_levels=[rms(run(0,[60,v,50,100],high)[22050:]) for v in [0,50,100]]
assert rat_levels[0]<rat_levels[1]<rat_levels[2]
for d,tone,vol in itertools.product([0,50,100],repeat=3):
    native=run(1,[d,tone,vol,100],x)
    # 54.2 wraps the unmodified circuit in deterministic input and output trims.
    original=(x * 10**(16*d/100/20)).astype('f')
    ref.reference(d*.01,tone*.01,vol*.01,original,len(x))
    trim=np.interp(d,[0,25,50,75,100],[-9,-18,-23,-25,-25])
    original *= 10**(trim/20)
    error=db(rms(native-original)/rms(original))
    print('reference error dB',d,tone,vol,round(error,1))
    assert error < -40

# Coherent tones: analyse the second half-second, after settling.
def spectrum(y):
    return abs(np.fft.rfft(y[22050:]))/(22050/2)

for effect, q in enumerate(([75,50,35,100],[75,50,35,100],[0,50,75,100,100,67])):
    sig = lambda f: .12*np.sin(2*np.pi*f*t)
    fft = spectrum(run(effect,q,sig(1000)))
    thd = db(np.linalg.norm(fft[1000:10500:500])/fft[500])
    fft = spectrum(run(effect,q,sig(1000)+sig(1200)))
    imd = db(np.linalg.norm(fft[[400,700]])/fft[500])
    fft = spectrum(run(effect,q,sig(5000)))
    aliases = db(np.linalg.norm(fft[[9550,4550,450,5450]])/fft[2500])
    print('spectral dBc',effect, 'THD',round(thd,1),'IM3',round(imd,1),'folded harmonics',round(aliases,1))

# Drive plus the factory amp, EQ/cab and modulation in the engine's normal chain.
lib.chain.argtypes = [floats,C.c_int]
for effect in range(3):
    q=[75,50,50,0] if effect!=2 else [0,33,100,0,0,0]
    lib.setup(effect,(C.c_uint8*len(q))(*q))
    audio=x.astype('f')
    lib.chain(audio,len(x))
    q[-1]=100
    lib.change(effect,(C.c_uint8*len(q))(*q))
    lib.chain(audio,len(x))
    assert np.isfinite(audio).all() and rms(audio)>1e-6

# Measure phase of the fundamental, and the impulse peak (including the filters).
for effect,q in enumerate(([0,0,50,100],[0,50,50,100])):
    pulse=np.zeros(4096); pulse[0]=.001
    response=run(effect,q,pulse)
    print('impulse peak sample', effect, np.argmax(abs(response)))
    for f in [32,82,330]:
        s=.001*np.sin(2*np.pi*f*t)
        y=run(effect,q,s)
        transfer=np.fft.rfft(y[22050:])[f//2]/np.fft.rfft(s[22050:])[f//2]
        print('fundamental phase',effect,f,round(np.angle(transfer,deg=True),1))

from time import thread_time_ns
for effect,q in enumerate(([80,80,50,80],[80,80,50,80],[80,80,80,0,80,100])):
    costs=[]
    lib.setup(effect,(C.c_uint8*len(q))(*q))
    for _ in range(40):
        data=x.astype('f')
        start=thread_time_ns()
        lib.render(effect,data,len(x))
        costs.append((thread_time_ns()-start)/1e6)
    print('host median/max ms per second',effect,round(np.median(costs),3),round(max(costs),3))
