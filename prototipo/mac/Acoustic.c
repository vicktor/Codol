// Codificador acústico Whisper tiny, solo para el simulador de macOS.
#if __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ >= 130300
#define ACCELERATE_NEW_LAPACK
#endif
#include "Acoustic.h"
#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MEL = 80, WIDTH = 384, HEAD = 64, QKV = 3 * WIDTH, FF = 4 * WIDTH };

// Cada proyección consume la matriz [salida, entrada] y después el sesgo.
static const float *project(const float *w, const float *x, float *y,
                            int n, int in, int out, int residual) {
    const float *bias = w + out * in;
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, out, in,
                1.f, x, in, w, in, residual ? 1.f : 0.f, y, out);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < out; ++j) y[i * out + j] += bias[j];
    return bias + out;
}

static void gelu(float *x, int count) {
    for (int i = 0; i < count; ++i)
        x[i] = 0.5f * x[i] * (1.f + erff(x[i] * 0.7071067811865475f));
}

// Ventanas de tres muestras, con ceros en los bordes. El orden de los
// pesos de la convolución es [canal de salida, canal de entrada, tiempo].
static const float *conv(const float *w, const float *x, float *y, float *cols,
                         int frames, int channels, int stride) {
    int n = frames / stride;
    for (int i = 0; i < n; ++i) {
        int t = i * stride;
        const float *p = x + t * channels;
        float *row = cols + i * channels * 3;
        for (int j = 0; j < channels; ++j) {
            row[3*j] = t > 0 ? (p - channels)[j] : 0.f;
            row[3*j + 1] = p[j];
            row[3*j + 2] = t + 1 < frames ? p[channels + j] : 0.f;
        }
    }
    w = project(w, cols, y, n, 3 * channels, WIDTH, 0);
    gelu(y, n * WIDTH);
    return w;
}

static void add_positions(float *x, int n) {
    const int half = WIDTH / 2;
    for (int j = 0; j < half; ++j) {
        float freq = expf(-logf(10000.f) * j / (half - 1));
        for (int i = 0; i < n; ++i) {
            x[i * WIDTH + j] += sinf(i * freq);
            x[i * WIDTH + half + j] += cosf(i * freq);
        }
    }
}

static const float *normalize(const float *w, const float *x, float *y, int n) {
    for (int i = 0; i < n; ++i, x += WIDTH, y += WIDTH) {
        float mean = 0, variance = 0;
        for (int j = 0; j < WIDTH; ++j) mean += x[j];
        mean /= WIDTH;
        for (int j = 0; j < WIDTH; ++j) {
            y[j] = x[j] - mean;
            variance += y[j] * y[j];
        }
        float scale = 1.f / sqrtf(variance / WIDTH + 1.e-5f);
        for (int j = 0; j < WIDTH; ++j)
            y[j] = y[j] * scale * w[j] + w[WIDTH + j];
    }
    return w + 2 * WIDTH;
}

static void softmax(float *scores, int n) {
    for (int i = 0; i < n; ++i) {
        float *row = scores + i * n;
        float peak = row[0];
        for (int j = 1; j < n; ++j) peak = fmaxf(peak, row[j]);
        for (int j = 0; j < n; ++j) row[j] -= peak;
    }
    int total = n * n;
    vvexpf(scores, scores, &total);
    for (int i = 0; i < n; ++i) {
        float *row = scores + i * n;
        float sum = 0;
        for (int j = 0; j < n; ++j) sum += row[j];
        float inv = 1.f / sum;
        for (int j = 0; j < n; ++j) row[j] *= inv;
    }
}

static void attention(const float *qkv, float *scores, float *y, int n) {
    // Se reutiliza el espacio de puntuaciones entre las seis cabezas.
    for (int h = 0; h < WIDTH; h += HEAD) {
        const float *q = qkv + h, *k = q + WIDTH, *v = k + WIDTH;
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, n, HEAD,
                    0.125f, q, QKV, k, QKV, 0.f, scores, n);
        softmax(scores, n);
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, n, HEAD, n,
                    1.f, scores, n, v, QKV, 0.f, y + h, WIDTH);
    }
}

// El llamante aporta 7 633 152 pesos FP32, mel [steps, 80] y espacio para
// [5, steps/2, 384]. La capa 0 se conserva sin codificación de posición.
int codol_acoustic_encode(const float *weights, const float *mel, int steps, float *embeddings) {
    if (!weights || !mel || !embeddings || steps < 2 || steps > 300 || (steps & 1))
        return 0;
    for (int i = 0; i < steps * MEL; ++i) if (!isfinite(mel[i])) return 0;
    int n = steps / 2, count = n * WIDTH;
    float *work = malloc(sizeof(float) * n * (FF + QKV + WIDTH + n));
    if (!work) return 0;
    float *qkv = work + n * FF, *x = qkv + n * QKV, *scores = x + count;

    const float *w = conv(weights, mel, qkv, work, steps, MEL, 1);
    w = conv(w, qkv, embeddings, work, steps, WIDTH, 2);
    for (int block = 0; block < 4; ++block) {
        float *state = embeddings + (block + 1) * count;
        memcpy(state, state - count, count * sizeof(float));
        if (block == 0) add_positions(state, n);
        w = normalize(w, state, x, n);
        w = project(w, x, qkv, n, WIDTH, QKV, 0);
        attention(qkv, scores, x, n);
        w = project(w, x, state, n, WIDTH, WIDTH, 1);
        w = normalize(w, state, x, n);
        w = project(w, x, work, n, WIDTH, FF, 0);
        gelu(work, n * FF);
        w = project(w, work, state, n, FF, WIDTH, 1);
    }
    free(work);
    for (int i = 0; i < 5 * count; ++i) if (!isfinite(embeddings[i])) return 0;
    return 1;
}
