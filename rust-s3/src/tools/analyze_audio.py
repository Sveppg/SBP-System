
import sys

import numpy as np
import matplotlib.pyplot as plt

from scipy.io import wavfile
from scipy.signal import stft, welch

# read file as .wav -> pass as parameter
path = sys.argv[1]
fs, audio = wavfile.read(path)

# use mono mic -> left side like in mic.rs
if audio.ndim == 2:
    audio = audio[:, 0]

# convert into floating point
if np.issubdtype(audio.dtype, np.integer):
    scale = max(abs(np.iinfo(audio.dtype).min),
                np.iinfo(audio.dtype).max)
    x = audio.astype(np.float64) / scale
else:
    x = audio.astype(np.float64)

x = x - np.mean(x)

print(f"Abtastrate: {fs} Hz")
print(f"Samples: {len(x)}")
print(f"Dauer: {len(x) / fs:.3f} s")

# 
# STFT
# Short time Fourier transformation

#
#

nfft = 2048 #n for fft

f, t, z = stft(
    x,
    fs=fs,
    window="hann",
    nperseg=nfft,
    noverlap=1536,
    boundary=None,
    padded=False,
)

db = 20 * np.log10(np.maximum(np.abs(z), 1e-12))

plt.figure(figsize=(12, 5))
plt.pcolormesh(t, f, db, shading="auto", cmap="magma")
plt.ylim(0, 8000)
plt.xlabel("Zeit [s]")
plt.ylabel("Frequenz [Hz]")
plt.title("SBP - Audio-Spektrogramm")
plt.colorbar(label="Amplitude [dB relativ]")
plt.tight_layout()

# middle power spectrum
freq, psd = welch(
    x,
    fs=fs,
    window="hann",
    nperseg=4096,
    noverlap=2048,
)

plt.figure(figsize=(12, 4))
plt.plot(freq, 10 * np.log10(np.maximum(psd, 1e-20)))
plt.xlim(0, 8000)
plt.xlabel("Frequenz [Hz]")
plt.ylabel("Leistungsdichte [dB/Hz]")
plt.title("SBP - Gemitteltes Audiospektrum")
plt.grid(alpha=0.3)
plt.tight_layout()

plt.show()

