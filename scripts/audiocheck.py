# audiocheck.py <audio.raw> <picture.png> [from s] [to s]: level, clipping and gaps of a dump made with audio_dump=1 (16-bit
# stereo, 44100 Hz), and a picture of its waveform and spectrum (time to the right, 0 to 11 kHz upwards).
import sys, numpy as np
from PIL import Image
R = 44100; a = np.fromfile(sys.argv[1], '<i2'); a = a[:len(a) // 2 * 2].reshape(-1, 2).astype(np.float32) / 32768
t0, t1 = (float(x) for x in (sys.argv[3:5] + ['0', '1e9'])[:2]) if len(sys.argv) > 4 else (0, len(a) / R)
a = a[int(t0 * R):int(min(t1 * R, len(a)))]; n = len(a); m = a.mean(1)
print('%.1f s, peak %.3f, rms %.4f, full scale %d samples' % (n / R, np.abs(a).max(), np.sqrt((a ** 2).mean()), int((np.abs(a) >= 0.9999).sum())))
step = R // 2; print('rms per half second (x1000):', ' '.join('%d' % (1000 * np.sqrt((a[i:i + step] ** 2).mean())) for i in range(0, n - step, step)))
z = (np.abs(a).max(1) < 1e-5).astype(np.int8); e = np.flatnonzero(np.diff(np.concatenate(([0], z, [0])))); runs = [(s, t - s) for s, t in zip(e[::2], e[1::2]) if t - s > R // 100]
print('silent gaps over 10 ms: %d, longest %.2f s at %.2f s' % (len(runs), *(lambda r: (r[1] / R, r[0] / R))(max(runs, key=lambda r: r[1], default=(0, 0)))))
jump = np.abs(np.diff(m)); print('largest step between samples %.3f, steps over 0.4: %d' % (jump.max(), int((jump > 0.4).sum())))
print('left/right balance %.2f, correlation %.2f' % (np.sqrt((a[:, 0] ** 2).mean() / max(1e-12, (a[:, 1] ** 2).mean())), np.corrcoef(a[:, 0], a[:, 1])[0, 1]))
N = 2048; W = 1400; hop = max(1, (n - N) // W); w = np.hanning(N); cols = [np.abs(np.fft.rfft(m[i * hop:i * hop + N] * w))[:512] for i in range(min(W, (n - N) // hop))]
s = 20 * np.log10(np.array(cols).T + 1e-4); s = np.clip((s + 50) / 90, 0, 1)[::-1]; im = Image.fromarray((s * 255).astype(np.uint8)).resize((W, 420))
wave = Image.new('L', (W, 160), 20); px = wave.load(); k = n // W
for x in range(W):
    seg = m[x * k:(x + 1) * k]; lo, hi = int(80 - 78 * seg.max()), int(80 - 78 * seg.min())
    for y in range(max(0, lo), min(159, hi) + 1): px[x, y] = 220
out = Image.new('L', (W, 590), 90); out.paste(wave, (0, 0)); out.paste(im, (0, 170)); out.save(sys.argv[2])
