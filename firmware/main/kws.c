/* Còdol. Local, speaker-dependent phrase templates. Single caller, no heap.
 * Quantized log-mel spectra compared by band-limited dynamic time warping.
 */
#include "kws.h"
#include <math.h>
#include <string.h>

enum {
    WINDOW = 400, HOP = 320, FFT = 512, BANDS = 16,
    MAX_FRAMES = 1 + (CODOL_KWS_MAX_SAMPLES - WINDOW) / HOP,
    MIN_FRAMES = 8, NORM = 120, UNIT = 2 * NORM * NORM,
    HEADER = 8, TRAILER = 4
};
_Static_assert(MAX_FRAMES < 256, "The format uses a single-byte frame count");
_Static_assert(HEADER + TRAILER + CODOL_KWS_MAX_TAKES * (1 + BANDS * MAX_FRAMES)
               == CODOL_KWS_MAX_BLOB, "Update the storage format");

typedef struct {
    uint8_t frames;
    int8_t band[MAX_FRAMES][BANDS];
} phrase_t;

static phrase_t bank[CODOL_KWS_MAX_TAKES];
static unsigned used;
static float calibrated = CODOL_KWS_THRESHOLD, second;
static enum codol_sensitivity sensitivity;

#ifdef CODOL_KWS_INTERACTIVE
/* Only the Mac allocates these. Use separate FIFO queues so that correcting
 * a false activation never displaces a positive example or a training take. */
enum { KEEP = 4 };
static struct {
    phrase_t last, extra[2][KEEP];
    unsigned cursor[2];
    bool excluded;
    float minimum[KEEP], last_cutoff, last_best;
} review;

bool codol_kws_can_review(void) { return review.last.frames != 0; }
bool codol_kws_excluded(void) { return review.excluded; }
float codol_kws_comparison_threshold(void)
{
    return review.last.frames ? review.last_cutoff : codol_kws_threshold();
}
void codol_kws_discard_review(void)
{
    memset(&review.last, 0, sizeof review.last);
    review.excluded = false;
    review.last_best = 0;
}
#endif

/* Keep DSP and DP scratch outside the audio task stack. */
static struct {
    phrase_t query;
    float real[FFT], imag[FFT];
    float energy[MAX_FRAMES];
    uint32_t path[2][MAX_FRAMES + 1];
} work;

static struct {
    float hann[WINDOW], cosine[FFT/2], sine[FFT/2];
    float fraction[FFT/2 + 1];
    uint8_t edge[FFT/2 + 1];
    bool ready;
} tables;

static void prepare(void)
{
    if (tables.ready) return;
    const float tau = 6.28318530718f;
    for (int i = 0; i < WINDOW; ++i)
        tables.hann[i] = 0.5f - 0.5f * cosf(tau * (float)i / (WINDOW - 1));
    for (int i = 0; i < FFT/2; ++i) {
        float a = -tau * (float)i / FFT;
        tables.cosine[i] = cosf(a);
        tables.sine[i] = sinf(a);
    }
    /* Each FFT bin contributes to at most two neighbouring mel triangles. */
    const float low = logf(1.0f + 100.0f/700.0f);
    const float high = logf(1.0f + 7000.0f/700.0f);
    for (int i = 0; i <= FFT/2; ++i) {
        float hz = (float)i * CODOL_KWS_RATE_HZ / FFT;
        float pos = (BANDS + 1) * (logf(1.0f + hz/700.0f) - low) / (high - low);
        if (pos <= 0.0f || pos >= BANDS + 1) {
            tables.edge[i] = 255;
        } else {
            tables.edge[i] = (uint8_t)pos;
            tables.fraction[i] = pos - tables.edge[i];
        }
    }
    tables.ready = true;
}

static void fft(void)
{
    float *x = work.real, *y = work.imag;
    /* Input is real, so the imaginary components are all zero at this point. */
    for (int i = 1, j = 0; i < FFT; ++i) {
        int bit = FFT/2;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j) {
            float t = x[i];
            x[i] = x[j];
            x[j] = t;
        }
    }
    for (int len = 2; len <= FFT; len *= 2) {
        for (int base = 0; base < FFT; base += len) {
            for (int j = 0; j < len/2; ++j) {
                int a = base + j, b = a + len/2, k = j * (FFT/len);
                float c = tables.cosine[k], s = tables.sine[k];
                float re = x[b]*c - y[b]*s, im = x[b]*s + y[b]*c;
                x[b] = x[a] - re;
                y[b] = y[a] - im;
                x[a] += re;
                y[a] += im;
            }
        }
    }
}

static void analyze(const int16_t *pcm, size_t start, float *mel)
{
    float prev = pcm[start ? start - 1 : 0];
    memset(work.imag, 0, sizeof work.imag);
    for (int i = 0; i < WINDOW; ++i) {
        float v = pcm[start + (size_t)i];
        work.real[i] = (v - 0.65f * prev) * tables.hann[i];
        prev = v;
    }
    memset(work.real + WINDOW, 0, (FFT-WINDOW) * sizeof(float));
    fft();

    memset(mel, 0, BANDS*sizeof(float));
    for (int k = 1; k <= FFT/2; ++k) {
        int b = tables.edge[k];
        if (b > BANDS) continue;
        float p = work.real[k]*work.real[k] + work.imag[k]*work.imag[k];
        float f = tables.fraction[k];
        if (b > 0) mel[b-1] += p * (1.0f - f);
        if (b < BANDS) mel[b] += p * f;
    }
}
static void spectrum(const int16_t *pcm, size_t start, int8_t *out,const float *noise)
{
    float mel[BANDS];
    analyze(pcm,start,mel);
    for (int b=0;b<BANDS;++b) mel[b]=fmaxf(0,mel[b]-1.5f * noise[b]);
    float peak = 0.0f;
    for (int b = 0; b < BANDS; ++b)
        if (mel[b] > peak) peak = mel[b];
    if (peak <= 0.0f) return;
    float mean = 0.0f;
    for (int b = 0; b < BANDS; ++b) {
        /* A relative floor limits sensitivity to noise in very weak bands. */
        mel[b] = logf(mel[b] / peak + 0.03f);
        mean += mel[b];
    }
    float sq = 0.0f;
    for (int b = 0; b < BANDS; ++b) {
        mel[b] -= mean / BANDS;
        sq += mel[b] * mel[b];
    }
    if (sq < 0.01f) return;
    float gain = NORM / sqrtf(sq);
    for (int b = 0; b < BANDS; ++b)
        out[b] = (int8_t)lroundf(mel[b] * gain);
}

static bool valid_phrase(const phrase_t *p)
{
    if (p->frames < MIN_FRAMES || p->frames > MAX_FRAMES) return false;
    int active = 0, sum[BANDS] = {0};
    for (int f = 0; f < p->frames; ++f) {
        int sq = 0, dc = 0;
        for (int b = 0; b < BANDS; ++b) {
            int v = p->band[f][b];
            sq += v*v;
            dc += v;
            sum[b] += v;
        }
        if (!sq) continue;  /* short internal pause */
        if (sq < 118*118 || sq > 122*122 || dc < -8 || dc > 8) return false;
        ++active;
    }
    if (active < MIN_FRAMES) return false;
    /* Reject essentially stationary spectra, including a sustained test tone. */
    int32_t energy = 0;
    for (int b = 0; b < BANDS; ++b) energy += sum[b]*sum[b];
    return energy < (int32_t)active * active * (NORM * NORM * 95 / 100);
}

/* Suppress the spectral envelope shared by the whole utterance (microphone,
 * channel, and voice). Center the active frames only, excluding pauses.
 * Do this once per candidate, before DTW or persistence. */
static bool emphasize_changes(phrase_t *p)
{
    if (!valid_phrase(p)) return false;
    float mean[BANDS] = {0};
    int active = 0;
    for (int f = 0; f < p->frames; ++f) {
        bool nonzero = false;
        for (int b = 0; b < BANDS; ++b) {
            mean[b] += p->band[f][b];
            if (p->band[f][b]) nonzero = true;
        }
        active += nonzero;
    }
    for (int b = 0; b < BANDS; ++b) mean[b] *= 1.0f / active;
    for (int f = 0; f < p->frames; ++f) {
        float v[BANDS], avg = 0.0f, sq = 0.0f;
        bool nonzero = false;
        for (int b = 0; b < BANDS; ++b) {
            if (p->band[f][b]) nonzero = true;
            v[b] = p->band[f][b] - mean[b];
            avg += v[b];
        }
        if (!nonzero) continue;
        for (int b = 0; b < BANDS; ++b) {
            v[b] -= avg / BANDS;
            sq += v[b]*v[b];
        }
        if (sq < 1.0f) return false;
        float gain = NORM / sqrtf(sq);
        for (int b = 0; b < BANDS; ++b)
            p->band[f][b] = (int8_t)lroundf(v[b] * gain);
    }
    return valid_phrase(p);
}

static bool extract(const int16_t *pcm, size_t n)
{
    if (!pcm || n < CODOL_KWS_MIN_SAMPLES || n > CODOL_KWS_MAX_SAMPLES)
        return false;
    size_t clipped = 0;
    for (size_t i = 0; i < n; ++i)
        clipped += pcm[i] >= 32760 || pcm[i] <= -32760;
    if (clipped * 100 > n) return false;

    const int frames = 1 + (int)(n - WINDOW) / HOP;
    float peak = 0.0f;
    for (int f = 0; f < frames; ++f) {
        int32_t sum = 0;
        int64_t sq = 0;
        for (int i = 0; i < WINDOW; ++i) {
            int32_t v = pcm[f*HOP+i];
            sum += v;
            sq += (int64_t)v*v;
        }
        int64_t ac = sq - (int64_t)sum*sum/WINDOW;
        work.energy[f] = (float)ac / WINDOW;
        if (work.energy[f] > peak) peak = work.energy[f];
    }
    if (peak < 64.0f*64.0f) return false;
    prepare();
    /* Estimate weak background bands from up to eight quiet windows.
     * Gate at frame level before applying spectral subtraction. */
    float noise[BANDS]={0}, floor=0;
    int count=0;
    for (int f=0;f<frames && count<8;++f) {
        if(work.energy[f]>peak*0.012f) continue;
        float values[BANDS];
        analyze(pcm,(size_t)f*HOP,values);
        for(int b=0;b<BANDS;++b) noise[b]+=values[b];
        floor+=work.energy[f];
        ++count;
    }
    if(count>=3) {
       for(int b=0;b<BANDS;++b) noise[b]/=count;
       floor/=count;
    } else {
       memset(noise,0,sizeof noise);
       floor=0;
    }
    float gate = fmaxf(peak * 0.0025f, floor * 1.8f);
    int first = 0, last = frames - 1;
    while (first < last && work.energy[first] < gate) ++first;
    while (last > first && work.energy[last] < gate) --last;
    if (last - first + 1 < MIN_FRAMES) return false;

    memset(&work.query, 0, sizeof work.query);
    work.query.frames = (uint8_t)(last - first + 1);
    for (int f = first; f <= last; ++f) {
        if (work.energy[f] >= gate)
            spectrum(pcm, (size_t)f*HOP, work.query.band[f-first],noise);
    }
    return emphasize_changes(&work.query);
}

static uint32_t distance(const int8_t *x, const int8_t *y)
{
    uint32_t d = 0;
    for (int i = 0; i < BANDS; ++i) {
        int diff = x[i] - y[i];
        d += (uint32_t)(diff*diff);
    }
    /* A large local mismatch may be a changed consonant. Penalize the
     * excess while preserving the original cost of smaller variations. */
    const uint32_t knee = 2 * UNIT / 5;
    if (d > knee) d += d - knee;
    return d;
}

/* Keep a pause marker but give a long break between words the same
 * alignment weight as a short one. Stored features stay untouched. */
static int compact(const phrase_t *p, uint8_t *map)
{
    int count = 0, gap = 0;
    for (int i = 0; i < p->frames; ++i) {
        bool signal = false;
        for (int k = 0; k < BANDS; ++k)
            if (p->band[i][k]) { signal = true; break; }
        gap = signal ? 0 : gap + 1;
        if (gap <= 2) map[count++] = (uint8_t)i;
    }
    return count;
}

static float similarity(const phrase_t *p, const phrase_t *q)
{
    uint8_t a[MAX_FRAMES], b[MAX_FRAMES];
    const int m = compact(p, a), n = compact(q, b);
    if (3*m > 5*n || 3*n > 5*m) return 0.0f;
    /* Local squared distances approximate 2*NORM^2*(1-cosine).
     * Diagonal steps count twice to normalize by a fixed m+n path length.
     */
    const uint32_t inf = UINT32_MAX / 4, extra = UNIT / 10;
    uint32_t *prev = work.path[0], *curr = work.path[1];
    prev[0] = 0;
    for (int j = 1; j <= n; ++j) prev[j] = inf;
    const int width = 2 + n * 18 / 100;
    for (int i = 1; i <= m; ++i) {
        int center = (i*n + m/2)/m;
        for (int j = 0; j <= n; ++j) curr[j] = inf;
        for (int j = 1; j <= n; ++j) {
            if (j < center - width || j > center + width) continue;
            uint32_t d = distance(p->band[a[i-1]], q->band[b[j-1]]);
            uint32_t diag = prev[j-1] + 2*d;
            uint32_t side = (prev[j] < curr[j-1] ? prev[j] : curr[j-1]) + d + extra;
            curr[j] = diag < side ? diag : side;
        }
        uint32_t *swap = prev;
        prev = curr;
        curr = swap;
    }
    float value = 1.0f - (float)prev[n] / (float)(UNIT*(m+n));
    return value > 0.0f ? value : 0.0f;
}

static void calibrate(void)
{
    calibrated = CODOL_KWS_THRESHOLD;
    if (used != CODOL_KWS_MAX_TAKES) return;
    const float a = similarity(bank, bank+1);
    const float b = similarity(bank, bank+2);
    const float c = similarity(bank+1, bank+2);
    float median = a + b + c - fminf(a, fminf(b,c)) - fmaxf(a, fmaxf(b,c));
    /* Never learn an arbitrarily permissive cutoff from mismatched examples. */
    if (median < 0.60f) return;
    /* A consistent training session can still precede a change of room. */
    const float upper = fminf(CODOL_KWS_THRESHOLD, 0.785f);
    calibrated = fminf(upper, fmaxf(0.74f, median - 0.075f));
}

void codol_kws_sensitivity(enum codol_sensitivity mode)
{
    sensitivity = mode;
#ifdef CODOL_KWS_INTERACTIVE
    codol_kws_discard_review();
#endif
}
float codol_kws_runner_up(void) { return second; }
float codol_kws_threshold(void)
{
    if (sensitivity == CODOL_STRICT || used < CODOL_KWS_MAX_TAKES) return CODOL_KWS_THRESHOLD;
    if (sensitivity == CODOL_SENSITIVE) return 0.72f;
    return calibrated;
}

bool codol_kws_train(const int16_t *pcm, size_t n)
{
    if (used == CODOL_KWS_MAX_TAKES) return false;
    bool ok = extract(pcm, n);
    if (ok && used) {
        float nearest = 0;
        for (unsigned i = 0; i < used; ++i)
            nearest = fmaxf(nearest, similarity(&work.query, &bank[i]));
        if (nearest < 0.60f) ok = false;
    }
    if (ok) {
        bank[used++] = work.query;
        calibrate();
    }
    memset(&work, 0, sizeof work);
    return ok;
}

#ifdef CODOL_KWS_INTERACTIVE
bool codol_kws_correct(bool intended)
{
    if (!codol_kws_can_review()) return false;
    int group = intended ? 1 : 0;
    for (int i = 0; i < KEEP; ++i) {
        phrase_t *prev = &review.extra[1-group][i];
        if (prev->frames && similarity(&review.last,prev) >= 0.995f)
            memset(prev,0,sizeof *prev);
    }
    unsigned slot = review.cursor[group]++ % KEEP;
    review.extra[group][slot] = review.last;
    if (intended) {
        /* Only the confirmed variant can use this tolerance. Old training
         * examples keep their original decision boundary. */
        review.minimum[slot] = fmaxf(0.74f, review.last_best - 0.035f);
    }
    codol_kws_discard_review();
    memset(&work, 0, sizeof work);
    return true;
}
#endif

static void consider(float value, float *best)
{
    if (value > *best) { second = *best; *best = value; }
    else if (value > second) second = value;
}

bool codol_kws_match(const int16_t *pcm, size_t n, float *score)
{
    float best = 0.0f;
    second = 0;
    float cutoff = codol_kws_threshold();
    bool valid = used && extract(pcm, n);
#ifdef CODOL_KWS_INTERACTIVE
    codol_kws_discard_review();
#endif
    if (valid) {
        for (unsigned i = 0; i < used; ++i)
            consider(similarity(&work.query, &bank[i]), &best);
#ifdef CODOL_KWS_INTERACTIVE
        if (used == CODOL_KWS_MAX_TAKES) {
            float other = 0;
            for (int i = 0; i < KEEP; ++i) {
                if (review.extra[1][i].frames) {
                    float value = similarity(&work.query,&review.extra[1][i]);
                    consider(value, &best);
                    if (sensitivity == CODOL_AUTO && value >= review.minimum[i])
                        cutoff = fminf(cutoff, review.minimum[i]);
                }
                if (review.extra[0][i].frames)
                    other = fmaxf(other,similarity(&work.query,&review.extra[0][i]));
            }
            review.last = work.query;
            review.last_best = best;
            review.last_cutoff = cutoff;
            review.excluded = other >= 0.68f && other >= best - 0.015f;
            if (review.excluded) valid = false;
        }
#endif
    }
    memset(&work, 0, sizeof work);
    if (score) *score = best;
    /* Borderline matches need evidence from a second training take. */
    const float slack = sensitivity == CODOL_AUTO ? 0.04f : 0.08f;
    return valid && best >= cutoff &&
        (best >= CODOL_KWS_THRESHOLD || second >= cutoff - slack);
}

int codol_kws_count(void)
{
    return (int)used;
}

void codol_kws_clear(void)
{
#ifdef CODOL_KWS_INTERACTIVE
    memset(&review, 0, sizeof review);
#endif
    used = 0;
    calibrated = CODOL_KWS_THRESHOLD;
    second = 0;
    memset(bank, 0, sizeof bank);
    memset(&work, 0, sizeof work);
}

/* Versioned bytes with CRC-32 (accidental corruption only). */
static uint32_t crc32_bytes(const uint8_t *bytes, size_t len)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < len; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return ~crc;
}

size_t codol_kws_export(void *dst, size_t cap)
{
    size_t total = HEADER + TRAILER;
    for (unsigned i = 0; i < used; ++i)
        total += 1u + (size_t)bank[i].frames*BANDS;
    if (!dst) return total;
    if (cap < total) return 0;
    uint8_t *p = dst;
    memcpy(p, "CKWS", 4);
    p[4] = 2;  /* Revised spectral features. Retrain v1 profiles. */
    p[5] = (uint8_t)used;
    p[6] = BANDS;
    p[7] = 0;
    size_t at = HEADER;
    for (unsigned i = 0; i < used; ++i) {
        p[at++] = bank[i].frames;
        for (int f = 0; f < bank[i].frames; ++f)
            for (int b = 0; b < BANDS; ++b)
                p[at++] = (uint8_t)(bank[i].band[f][b] + 128);
    }
    uint32_t crc = crc32_bytes(p, at);
    for (int i = 0; i < TRAILER; ++i)
        p[at++] = (uint8_t)(crc >> (8*i));
    return at;
}

static bool parse(const uint8_t *p, size_t end, bool commit)
{
    size_t at = HEADER;
    for (unsigned i = 0; i < p[5]; ++i) {
        if (at >= end) return false;
        uint8_t frames = p[at++];
        if (frames < MIN_FRAMES || frames > MAX_FRAMES ||
            (size_t)frames * BANDS > end - at) return false;
        memset(&work.query, 0, sizeof work.query);
        work.query.frames = frames;
        for (int f = 0; f < frames; ++f)
            for (int b = 0; b < BANDS; ++b)
                work.query.band[f][b] = (int8_t)((int)p[at++] - 128);
        if (!valid_phrase(&work.query)) return false;
        if (commit) bank[i] = work.query;
    }
    return at == end;
}

bool codol_kws_import(const void *src, size_t len)
{
    if (!src || len < HEADER+TRAILER || len > CODOL_KWS_MAX_BLOB) return false;
    const uint8_t *p = src;
    if (memcmp(p, "CKWS", 4) || p[4] != 2 || p[5] > CODOL_KWS_MAX_TAKES ||
        p[6] != BANDS || p[7] != 0) return false;
    size_t end = len - TRAILER;
    uint32_t crc = crc32_bytes(p, end);
    for (int i = 0; i < TRAILER; ++i)
        if (p[end + (size_t)i] != (uint8_t)(crc >> (8*i))) return false;
    /* Validate the entire immutable input before replacing the live bank. */
    bool ok = parse(p, end, false);
    if (ok) {
        codol_kws_clear();
        ok = parse(p, end, true);
        if (ok) { used = p[5]; calibrate(); }
    }
    memset(&work, 0, sizeof work);
    return ok;
}
