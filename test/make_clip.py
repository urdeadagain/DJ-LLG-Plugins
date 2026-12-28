# Writes a 40-second synthetic synth part for the test harness: python3 test/make_clip.py clip.wav
import math, random, struct, sys, wave
R = 44100; random.seed(1); n = R * 40; x = [0.0] * n; step = 60 / 128 / 4
for i in range(int(39 / step)):
    root = [45, 41, 48, 43][(i // 16) % 4]
    for k in ((0, 7, 12) if i % 4 == 0 else ([12, 15, 19, 24][i % 4],)):
        f = 440 * 2 ** ((root + 12 + k - 69) / 12); a = int(i * step * R)
        for j in range(int(step * R * 0.8)):
            t = j / R; e = min(1, t / .003) * math.exp(-t * 9)
            x[a + j] += e * sum(math.sin(2 * math.pi * f * h * t) / h for h in (1, 2, 3, 4, 5))
p = max(map(abs, x))
with wave.open(sys.argv[1], 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(R)
    w.writeframes(b''.join(struct.pack('<hh', *(int(v / p * 26000 + random.uniform(-3, 3)),) * 2) for v in x))
