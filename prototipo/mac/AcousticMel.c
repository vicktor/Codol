/* Entrada local de Whisper tiny. PCM16 mono a 16 kHz, sin relleno adicional
 * de duración. El llamante reserva (count / 160) * 80 valores, por tiempo
 * y luego por banda. No se conserva audio ni estado entre llamadas. */
#include <math.h>
#include <stdint.h>

enum { RATE = 16000, FFT = 400, HOP = 160, BANDS = 80, HALF = FFT / 2 };
typedef struct { double re, im; } Bin;
typedef struct { unsigned edge; double lower, upper; } Weight;

/* FFT de longitud exacta 400 = 2^4 * 5^2. Cada rama trabaja sobre
 * muestras separadas por stride y deja los bins en orden natural. */
static void fft(const double *x, int stride, Bin *out, const Bin *roots)
{
    const int n = FFT / stride;
    if (n == 1) {
        out[0] = (Bin){x[0], 0};
        return;
    }
    const int radix = n % 2 == 0 ? 2 : 5;
    const int m = n / radix;
    for (int j = 0; j < radix; ++j)
        fft(x + j * stride, stride * radix, out + j * m, roots);

    for (int k = 0; k < m; ++k) {
        Bin part[5];
        for (int j = 0; j < radix; ++j) part[j] = out[k + j * m];
        for (int i = k; i < n; i += m) {
            Bin sum = part[0];
            int phase = 0;
            for (int j = 1; j < radix; ++j) {
                phase += i * stride;
                if (phase >= FFT) phase -= FFT;
                Bin w = roots[phase];
                sum.re += part[j].re * w.re - part[j].im * w.im;
                sum.im += part[j].re * w.im + part[j].im * w.re;
            }
            out[i] = sum;
        }
    }
}

/* Banco triangular de Slaney, 0..8000 Hz, normalizado por área.
 * Cada bin aporta potencia a un máximo de dos bandas adyacentes.
 * Los extremos de 0 y 8000 Hz tienen peso cero. */
static void filters(Weight *weights)
{
    const double step = log(6.4) / 27;
    const double top = 15 + log(8.0) / step;
    double hz[BANDS + 2];
    for (int i = 0; i < BANDS + 2; ++i) {
        double mel = i * top / (BANDS + 1);
        hz[i] = mel < 15 ? mel * (200.0 / 3) : 1000 * exp((mel - 15) * step);
    }
    unsigned j = 0;
    for (int k = 1; k < HALF; ++k) {
        const double f = k * (RATE / FFT);
        while (j < BANDS && hz[j + 1] <= f) ++j;
        const double u = (f - hz[j]) / (hz[j + 1] - hz[j]);
        weights[k].edge = j;
        weights[k].lower = j ? 2 * (1 - u) / (hz[j + 1] - hz[j - 1]) : 0;
        weights[k].upper = j < BANDS ? 2 * u / (hz[j + 2] - hz[j]) : 0;
    }
}

int codol_acoustic_mel(const int16_t *pcm, int count, float *mel)
{
    if (!pcm || !mel || count < 1600 || count > 48000 || count % (2 * HOP)) return 0;
    double hann[FFT], x[FFT];
    Bin roots[FFT], spectrum[FFT];
    Weight weights[HALF];
    filters(weights);
    for (int i = 0; i < FFT; ++i) {
        double angle = 6.283185307179586 * i / FFT;
        roots[i] = (Bin){cos(angle), -sin(angle)};
        hann[i] = (1 - roots[i].re) * (0.5 / 32768.0);
    }

    /* STFT centrada con reflexión sin duplicar la muestra del extremo.
     * Whisper omite la última columna, cuyo centro sería count. */
    const int steps = count / HOP;
    float peak = -10.0f;
    for (int t = 0; t < steps; ++t) {
        for (int i = 0; i < FFT; ++i) {
            int p = t * HOP + i - HALF;
            if (p < 0) p = -p;
            if (p >= count) p = 2 * (count - 1) - p;
            x[i] = pcm[p] * hann[i];
        }
        fft(x, 1, spectrum, roots);
        double bands[BANDS] = {0};
        for (int k = 1; k < HALF; ++k) {
            Bin z = spectrum[k];
            double power = z.re * z.re + z.im * z.im;
            Weight w = weights[k];
            if (w.edge) bands[w.edge - 1] += w.lower * power;
            if (w.edge < BANDS) bands[w.edge] += w.upper * power;
        }
        for (int b = 0; b < BANDS; ++b) {
            float value = (float)log10(fmax(1e-10, bands[b]));
            mel[t * BANDS + b] = value;
            if (value > peak) peak = value;
        }
    }
    for (int i = 0; i < steps * BANDS; ++i)
        mel[i] = (fmaxf(mel[i], peak - 8.0f) + 4.0f) * .25f;
    return steps;
}
