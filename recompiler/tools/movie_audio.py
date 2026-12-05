# movie_audio.py CAPTURE.wav FFMPEG_s16le_stereo_44100.raw : where the movie's sound sits in a capture and how close it is
import sys, wave, numpy as np
w=wave.open(sys.argv[1]); cap=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,2).astype(np.float64)
ref=np.frombuffer(open(sys.argv[2],'rb').read(),dtype='<i2').reshape(-1,2).astype(np.float64)
n=1<<int(np.ceil(np.log2(len(cap)+len(ref))))
c=np.fft.irfft(np.fft.rfft(cap[:,0],n)*np.conj(np.fft.rfft(ref[:,0],n)),n)
lag=int(c.argmax()); lag = lag-n if lag>n//2 else lag
m=min(len(ref),len(cap)-lag); d=cap[lag:lag+m]-ref[:m]
print('ffmpeg sample 0 = capture sample %d (frame boundary %.2f); compared %.2f s: rms difference %.2f, signal rms %.1f, largest %d' % (
    lag,(lag-3675)/735.0,m/44100.0,np.sqrt((d**2).mean()),np.sqrt((ref[:m]**2).mean()),np.abs(d).max()))
