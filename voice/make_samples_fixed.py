import pyopenjtalk, numpy as np, wave, os, math
outdir=os.path.expanduser('~/workspace/mahjong-3ds/voice-preview')
os.makedirs(outdir, exist_ok=True)
text="リーチ、ピンフ、タンヤオ、イーペーコー、ドラ。マンガン。"
local="ツバメガエシ、ダイシャリン、ヘーイーソー、トーホクシンカンセン。"
def make(name, txt, half_tone, speed=1.05, peak_db=-3.0):
    x, sr = pyopenjtalk.tts(txt, speed=speed, half_tone=half_tone)
    x=np.asarray(x, dtype=np.float64)  # already int16-scale amplitude, NOT -1..1
    peak=np.max(np.abs(x))
    target=32767*(10**(peak_db/20))
    y=x*(target/peak)
    # short fade in/out 5ms to avoid clicks
    n=int(sr*0.005)
    if len(y)>2*n:
        y[:n]*=np.linspace(0,1,n); y[-n:]*=np.linspace(1,0,n)
    pcm=np.clip(np.round(y),-32768,32767).astype('<i2')
    path=os.path.join(outdir,name)
    with wave.open(path,'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(pcm.tobytes())
    rms=float(np.sqrt(np.mean(pcm.astype(float)**2)))
    print(name, f"dur={len(pcm)/sr:.2f}s sr={sr} peak={np.max(np.abs(pcm))} ({20*math.log10(np.max(np.abs(pcm))/32768):.1f}dBFS) rms={rms:.0f} ({20*math.log10(rms/32768):.1f}dBFS) clipped={int(np.sum(np.abs(pcm)>=32767))}")
make('sample5_mei_high_fixed.wav', text, 5)
make('sample6_mei_mid_fixed.wav', text, 3)
make('sample7_mei_normal_fixed.wav', text, 0)
make('sample8_mei_high_local_fixed.wav', local, 5)
