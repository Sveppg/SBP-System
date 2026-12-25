% SBP-System: FFT und Spektrogramm der kontinuierlich erfassten ADC-Daten.
% Keine Signal Processing Toolbox noetig.
% Erst verwenden, wenn SBE2, Samplezahl und Ueberlaufindikatoren OK sind.
clear; clc; close all;
[file, folder] = uigetfile('*_vibration.csv', 'ADC-CSV auswaehlen');
if isequal(file, 0), error('Keine Datei gewaehlt.'); end
T = readtable(fullfile(folder, file));
fs = 8000;
idx = double(T.sample_index);
x = double(T.adc_raw);
if any(diff(idx) ~= 1)
    error('Sampleluecken erkannt. FFT ueber die gesamte Reihe ist unzulaessig.');
end
x = x - mean(x);  % DC-Bias entfernen
N = 2048;
hop = 512;
win = 0.5 - 0.5*cos(2*pi*(0:N-1)'/N);
if numel(x) < N, error('Zu wenige Samples.'); end
starts = 1:hop:(numel(x)-N+1);
f = (0:N/2)'*fs/N;
P = zeros(N/2+1, 1);
S = zeros(N/2+1, numel(starts));
for j = 1:numel(starts)
    segment = x(starts(j):starts(j)+N-1);
    X = fft(segment .* win, N);
    X = X(1:N/2+1);
    psd = abs(X).^2 / (fs*sum(win.^2));
    psd(2:end-1) = 2*psd(2:end-1);
    P = P + psd;
    S(:, j) = 20*log10(max(abs(X)/sum(win), 1e-12));
end
P = P/numel(starts);
t = ((starts-1) + (N-1)/2)/fs;

figure('Name','Vibration: FFT (Welch)');
plot(f, 10*log10(max(P, 1e-20)));
xlabel('Frequenz [Hz]'); ylabel('PSD [dB (ADC counts)^2/Hz]');
title('SBP - Vibration, 8 kHz, ADC-Rohwerte'); grid on;

figure('Name','Vibration: STFT');
imagesc(t, f, S); axis xy; colorbar;
xlabel('Zeit relativ zum ADC-Start [s]'); ylabel('Frequenz [Hz]');
title('SBP - Vibration Spektrogramm');

fprintf('Samples: %d, Dauer nominell: %.3f s\n', numel(x), numel(x)/fs);
