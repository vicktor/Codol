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
static float consistency = -1.f;
float codol_kws_consistency(void) { return consistency; }
static enum codol_sensitivity sensitivity;
static enum codol_kws_reason reason;
static bool recovered;
static float last_score = -1.0f, last_cutoff = -1.0f;

enum codol_kws_reason codol_kws_last_reason(void) { return reason; }
float codol_kws_last_score(void) { return last_score; }
float codol_kws_last_cutoff(void) { return last_cutoff; }
bool codol_kws_pending(void) { return used == 1 && bank[1].frames != 0; }
bool codol_kws_recovered(void) { return recovered; }

static void reset_result(void)
{
    reason = CODOL_KWS_OK;
    recovered = false;
    last_score = last_cutoff = -1.0f;
    second = 0;
}

#ifdef CODOL_KWS_INTERACTIVE
/* Only the Mac allocates these. Use separate FIFO queues so that correcting
 * a false activation never displaces a positive example or a training take. */
enum { KEEP = 16 };
static struct review_state {
    phrase_t last, extra[2][KEEP];
    uint64_t serial, stamp[2][KEEP];
    bool excluded, applied;
    float anchor[KEEP], pair[KEEP][KEEP], last_cutoff, last_base;
} review;

/* Only the winner retains a feature vector. The other profile needs just
 * its original training score and decision for a directed correction. */
static struct {
    bool pending, other_hit;
    float other_base;
} dual;

int codol_kws_corrections(bool intended)
{
    int count = 0;
    for (int i = 0; i < KEEP; ++i)
        if (review.extra[intended][i].frames) ++count;
    return count;
}
bool codol_kws_review_used(void) { return review.applied; }
bool codol_kws_can_review(void) { return review.last.frames != 0; }
bool codol_kws_excluded(void) { return review.excluded; }
float codol_kws_comparison_threshold(void)
{
    return review.last.frames ? review.last_cutoff : codol_kws_threshold();
}
void codol_kws_discard_review(void)
{
    memset(&dual, 0, sizeof dual);
    memset(&review.last, 0, sizeof review.last);
    review.excluded = false;
    review.applied = false;
    review.last_base = 0;
}
#endif

/* Keep DSP and DP scratch outside the audio task stack. */
static struct {
    phrase_t query;
    /* FFT and comparison never overlap. Reuse this memory for smoothing. */
    union {
        struct { float real[FFT], imag[FFT]; };
        phrase_t smooth[2];
    };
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

/* Speech formants persist over adjacent 20 ms frames. Random broadband
 * noise can otherwise pass the non-stationarity test on the very first take.
 * Ignore pauses. Apply only to new input, never to stored CKWS 2 templates. */
static bool coherent(const phrase_t *p)
{
    int32_t correlation = 0;
    int pairs = 0;
    bool previous = false;
    for (int i = 0; i < p->frames; ++i) {
        bool active = false;
        int dot = 0;
        for (int j = 0; j < BANDS; ++j) {
            int v = p->band[i][j];
            if (v) active = true;
            if (previous) dot += v * p->band[i-1][j];
        }
        if (previous && active) {
            correlation += dot;
            ++pairs;
        }
        previous = active;
    }
    return pairs >= 4 && correlation > pairs * (NORM * NORM / 8);
}

static enum codol_kws_reason extract(const int16_t *pcm, size_t n)
{
    if (!pcm || n < CODOL_KWS_MIN_SAMPLES || n > CODOL_KWS_MAX_SAMPLES)
        return CODOL_KWS_LENGTH;
    size_t clipped = 0;
    for (size_t i = 0; i < n; ++i)
        clipped += pcm[i] >= 32760 || pcm[i] <= -32760;
    if (clipped * 100 > n) return CODOL_KWS_CLIPPED;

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
    if (peak < 64.0f*64.0f) return CODOL_KWS_QUIET;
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
    if (last - first + 1 < MIN_FRAMES) return CODOL_KWS_SHORT_VOICE;

    memset(&work.query, 0, sizeof work.query);
    work.query.frames = (uint8_t)(last - first + 1);
    for (int f = first; f <= last; ++f) {
        if (work.energy[f] >= gate)
            spectrum(pcm, (size_t)f*HOP, work.query.band[f-first],noise);
    }
    if (!emphasize_changes(&work.query) || !coherent(&work.query))
        return CODOL_KWS_NO_SPEECH;
    return CODOL_KWS_OK;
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

#ifdef CODOL_KWS_EMBEDDED
bool codol_kws_features(const int16_t *pcm, size_t n, int8_t out[256])
{
    if (!out || extract(pcm,n) != CODOL_KWS_OK) return false;
    uint8_t map[MAX_FRAMES];
    int count = compact(&work.query,map);
    if (count < MIN_FRAMES) return false;
    /* Area resampling: integrate 16 equal time bins, including fractional
     * frames. Each input frame has width 16 and each output bin width count. */
    for (int t=0; t<16; ++t) {
        int sums[BANDS] = {0};
        for (int p=t*count; p<(t+1)*count; ) {
            int end = (p/16+1)*16;
            if (end > (t+1)*count) end = (t+1)*count;
            for (int k=0; k<BANDS; ++k)
                sums[k] += (end-p)*work.query.band[map[p/16]][k];
            p = end;
        }
        for (int k=0; k<BANDS; ++k) out[t*BANDS+k]=(int8_t)(sums[k]/count);
    }
    return true;
}
#endif

/* Short symmetric 1:4:1 smoothing reduces sensitivity to small shifts of
 * the analysis window. Preserve silent frames and normalize back to NORM.
 * Both persisted and new phrases are filtered only for comparison. */
static void smooth(const phrase_t *src, phrase_t *dst)
{
    dst->frames = src->frames;
    for (int i = 0; i < src->frames; ++i) {
        int v[BANDS], sq = 0;
        bool active = false;
        for (int j = 0; j < BANDS; ++j) {
            int x = src->band[i][j];
            if (x) active = true;
            int before = i ? src->band[i-1][j] : x;
            int after = i+1 < src->frames ? src->band[i+1][j] : x;
            v[j] = before + 4*x + after;
            sq += v[j]*v[j];
        }
        float scale = active && sq ? NORM / sqrtf((float)sq) : 0.0f;
        for (int j = 0; j < BANDS; ++j)
            dst->band[i][j] = (int8_t)lroundf(v[j] * scale);
    }
}

static float similarity(const phrase_t *left, const phrase_t *right)
{
    uint8_t a[MAX_FRAMES], b[MAX_FRAMES];
    phrase_t *p = &work.smooth[0], *q = &work.smooth[1];
    smooth(left, p);
    smooth(right, q);
    const int m = compact(p, a), n = compact(q, b);
    if (m > 2*n || n > 2*m) return 0.0f;
    /* Local squared distances approximate 2*NORM^2*(1-cosine).
     * Diagonal steps count twice to normalize by a fixed m+n path length.
     */
    const uint32_t inf = UINT32_MAX / 4, extra = UNIT / 10;
    uint32_t *prev = work.path[0], *curr = work.path[1];
    prev[0] = 0;
    /* Allow up to 40 ms of onset uncertainty at a nonzero cost. */
    for (int j = 1; j <= n; ++j) prev[j] = j <= 2 ? UNIT*j/4u : inf;
    const int width = 2 + n * 22 / 100;
    for (int i = 1; i <= m; ++i) {
        int center = (i*n + m/2)/m;
        for (int j = 0; j <= n; ++j) curr[j] = inf;
        if (i <= 2) curr[0] = UNIT*i/4u;
        int lo = center-width > 1 ? center-width : 1;
        int hi = center+width < n ? center+width : n;
        for (int j = lo; j <= hi; ++j) {
            uint32_t d = distance(p->band[a[i-1]], q->band[b[j-1]]);
            /* A shared greeting must not drown out a different ending. */
            if (i > 9*m/10 && j > 9*n/10) d *= 2;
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
    consistency = -1.f;
    if (used != CODOL_KWS_MAX_TAKES) return;
    const float a = similarity(bank, bank+1);
    const float b = similarity(bank, bank+2);
    const float c = similarity(bank+1, bank+2);
    float median = a + b + c - fminf(a, fminf(b,c)) - fmaxf(a, fmaxf(b,c));
    consistency = median;
    /* Never learn an arbitrarily permissive cutoff from mismatched examples. */
    if (median < 0.60f) return;
    /* A consistent training session can still precede a change of room. */
    const float upper = fminf(CODOL_KWS_THRESHOLD, 0.785f);
    /* With three examples the median is the lowest best match obtained
     * when each training take is tested against its two peers. A fixed
     * floor of .74 was stricter than the user's own training evidence.
     * Limit the allowance for variable profiles; never go below .64. */
    const float usual = fmaxf(0.74f, median - 0.075f);
    calibrated = fminf(upper,fmaxf(0.64f, fminf(usual,median-0.035f)));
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
    if (sensitivity == CODOL_SENSITIVE) return fminf(0.72f, calibrated);
    return calibrated;
}

bool codol_kws_train(const int16_t *pcm, size_t n)
{
    reset_result();
#ifdef CODOL_KWS_INTERACTIVE
    codol_kws_discard_review();
#endif
    reason = used == CODOL_KWS_MAX_TAKES ? CODOL_KWS_FULL : extract(pcm, n);
    if (reason == CODOL_KWS_OK && used) {
        last_score = 0;
        for (unsigned i = 0; i < used; ++i)
            last_score = fmaxf(last_score, similarity(&work.query, &bank[i]));
        last_cutoff = 0.60f;
        if (last_score < last_cutoff) {
            /* The unused second slot can hold one provisional candidate.
             * It is outside [0,used), so it cannot vote, calibrate or persist.
             * Require stronger agreement before replacing the sole reference. */
            if (codol_kws_pending()) {
                float agreement = similarity(&work.query, &bank[1]);
                if (agreement >= 0.72f) {
                    bank[0] = bank[1];
                    recovered = true;
                    last_score = agreement;
                    last_cutoff = 0.72f;
                }
            }
            if (!recovered) {
                if (used == 1) bank[1] = work.query;
                reason = CODOL_KWS_MISMATCH;
            }
        }
    }
    if (reason == CODOL_KWS_OK) {
        bank[used++] = work.query;
        calibrate();
    }
    memset(&work, 0, sizeof work);
    return reason == CODOL_KWS_OK;
}

#ifdef CODOL_KWS_INTERACTIVE
bool codol_kws_correct(bool intended)
{
    if (!codol_kws_can_review()) return false;
    int group = intended ? 1 : 0;
    int slot = 0, duplicate = -1;
    for (int i = 0; i < KEEP; ++i) {
        phrase_t *prev = &review.extra[1-group][i];
        if (prev->frames && similarity(&review.last,prev) >= 0.995f) {
            memset(prev,0,sizeof *prev);
            review.stamp[1-group][i] = 0;
        }
        const phrase_t *same = &review.extra[group][i];
        if (same->frames && similarity(&review.last,same) >= 0.995f)
            duplicate = i;
        if (review.stamp[group][i] < review.stamp[group][slot]) slot = i;
    }
    /* Replaying a recording refreshes it, but never gives it two votes. */
    if (duplicate >= 0) slot = duplicate;
    review.stamp[group][slot] = ++review.serial;
    review.extra[group][slot] = review.last;
    if (intended) {
        /* Measure against the original bank, never a previous correction.
         * Compute pair agreement once, outside the recognition path. */
        review.anchor[slot] = review.last_base;
        for (int i = 0; i < KEEP; ++i) {
            if (i == slot || !review.extra[1][i].frames) continue;
            float agreement = similarity(&review.last, &review.extra[1][i]);
            review.pair[i][slot] = review.pair[slot][i] = agreement;
        }
    }
    codol_kws_discard_review();
    memset(&work, 0, sizeof work);
    return true;
}

static bool review_hit(float score, float cutoff)
{
    float slack = sensitivity == CODOL_AUTO ? 0.04f : 0.08f;
    return score >= cutoff && (score >= CODOL_KWS_THRESHOLD || second >= cutoff - slack);
}

/* Two individually confirmed variants can corroborate an unfamiliar cadence.
 * The query must match both at roughly their mutual similarity and still
 * resemble the original training at least as well as the weaker variant,
 * allowing some variation. Unrelated confirmations cannot raise the cutoff. */
static float local_threshold(float cutoff, const float scores[KEEP], float base)
{
    for (int i = 0; i < KEEP; ++i) {
        if (scores[i] < 0.58f) continue;
        float single = fmaxf(0.74f, review.anchor[i] - 0.035f);
        if (scores[i] >= single) cutoff = fminf(cutoff, single);
        if (review.anchor[i] > 0.74f) continue;
        for (int j = 0; j < i; ++j) {
            if (scores[j] < 0.58f || review.anchor[j] > 0.74f ||
                review.pair[i][j] < 0.60f) continue;
            if (base < fminf(review.anchor[i],review.anchor[j]) - 0.05f) continue;
            float limit = fmaxf(0.62f, review.pair[i][j] - 0.03f);
            if (fmaxf(scores[i],scores[j]) >= limit &&
                fminf(scores[i],scores[j]) >= limit - 0.04f)
                cutoff = fminf(cutoff, limit);
        }
    }
    return cutoff;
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
    reset_result();
    float cutoff = codol_kws_threshold();
    reason = used ? extract(pcm, n) : CODOL_KWS_EMPTY;
#ifdef CODOL_KWS_INTERACTIVE
    codol_kws_discard_review();
#endif
    if (reason == CODOL_KWS_OK) {
        for (unsigned i = 0; i < used; ++i)
            consider(similarity(&work.query, &bank[i]), &best);
#ifdef CODOL_KWS_INTERACTIVE
        if (used == CODOL_KWS_MAX_TAKES) {
            bool original_hit = review_hit(best, cutoff);
            review.last_base = best;
            float scores[KEEP] = {0}, other = 0;
            for (int i = 0; i < KEEP; ++i) {
                if (review.extra[1][i].frames) {
                    scores[i] = similarity(&work.query,&review.extra[1][i]);
                    consider(scores[i], &best);
                }
                if (review.extra[0][i].frames)
                    other = fmaxf(other,similarity(&work.query,&review.extra[0][i]));
            }
            if (sensitivity == CODOL_AUTO)
                cutoff = local_threshold(cutoff, scores, review.last_base);
            review.last = work.query;
            review.last_cutoff = cutoff;
            review.excluded = other >= fminf(0.68f,cutoff - 0.04f) &&
                              other >= best - (best >= 0.995f ? 0.0f : 0.015f);
            review.applied = original_hit != (!review.excluded && review_hit(best, cutoff));
            if (review.excluded) reason = CODOL_KWS_EXCLUDED;
        }
#endif
        last_score = best;
        last_cutoff = cutoff;
    }
    memset(&work, 0, sizeof work);
    if (score) *score = best;
    /* Borderline matches need evidence from a second training take. */
    const float slack = sensitivity == CODOL_AUTO ? 0.04f : 0.08f;
    if (reason != CODOL_KWS_OK) return false;
    if (best < cutoff) reason = CODOL_KWS_MISMATCH;
    else if (best < CODOL_KWS_THRESHOLD && second < cutoff - slack)
        reason = CODOL_KWS_WEAK_SUPPORT;
    return reason == CODOL_KWS_OK;
}

int codol_kws_count(void)
{
    return (int)used;
}

void codol_kws_clear(void)
{
#ifdef CODOL_KWS_INTERACTIVE
    memset(&dual, 0, sizeof dual);
    memset(&review, 0, sizeof review);
#endif
    used = 0;
    consistency = -1.f;
    calibrated = CODOL_KWS_THRESHOLD;
    reset_result();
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

#ifdef CODOL_KWS_INTERACTIVE
/* Only the simulator compares two wake phrases side by side. The inactive
 * profile is in RAM, including its provisional second template. No raw PCM
 * or file export is needed for a switch. */
static struct {
    phrase_t bank[CODOL_KWS_MAX_TAKES];
    unsigned used;
    enum codol_sensitivity mode;
    struct review_state review;
} inactive;
static unsigned selected;

static void swap_bytes(void *a, void *b, size_t count)
{
    unsigned char *x = a, *y = b;
    for (size_t i = 0; i < count; ++i) {
        unsigned char old = x[i];
        x[i] = y[i];
        y[i] = old;
    }
}

bool codol_kws_select_profile(unsigned index)
{
    if (index > 1) return false;
    if (selected == index) return true;
    codol_kws_discard_review();
    swap_bytes(bank, inactive.bank, sizeof bank);
    swap_bytes(&used, &inactive.used, sizeof used);
    swap_bytes(&sensitivity, &inactive.mode, sizeof sensitivity);
    swap_bytes(&review, &inactive.review, sizeof review);
    selected = index;
    reset_result();
    calibrate();
    memset(&work, 0, sizeof work);
    return true;
}

void codol_kws_clear_all(void)
{
    memset(&inactive, 0, sizeof inactive);
    codol_kws_clear();
    sensitivity = CODOL_AUTO;
    selected = 0;
}

bool codol_kws_both_ready(void)
{
    return used == CODOL_KWS_MAX_TAKES && inactive.used == CODOL_KWS_MAX_TAKES;
}

bool codol_kws_match_both(const int16_t *pcm, size_t n, float *score, unsigned *which)
{
    codol_kws_discard_review();
    if (score) *score = 0;
    if (which) *which = 0;
    if (!codol_kws_both_ready()) {
        reset_result();
        reason = CODOL_KWS_EMPTY;
        return false;
    }

    codol_kws_select_profile(0);
    float score0, score1;
    bool hit0 = codol_kws_match(pcm,n,&score0);
    /* Extraction does not depend on the profile. Invalid inputs have no
     * second comparison or correction, and both profiles would tie. */
    if (!codol_kws_can_review()) return false;
    float base0 = review.last_base, cutoff0 = last_cutoff, second0 = second;
    bool excluded0 = review.excluded, applied0 = review.applied;
    enum codol_kws_reason reason0 = reason;

    codol_kws_select_profile(1);
    bool hit1 = codol_kws_match(pcm,n,&score1);
    float base1 = review.last_base;
    bool first = hit0 != hit1 ? hit0 : score0 >= score1;
    if (first) {
        phrase_t query = review.last;
        codol_kws_select_profile(0);
        review.last = query;
        review.last_base = base0;
        review.last_cutoff = last_cutoff = cutoff0;
        review.excluded = excluded0;
        review.applied = applied0;
        last_score = score0;
        second = second0;
        reason = reason0;
    }
    dual.pending = true;
    dual.other_hit = first ? hit1 : hit0;
    dual.other_base = first ? base1 : base0;
    if (score) *score = last_score;
    if (which) *which = selected;
    return first ? hit0 : hit1;
}

bool codol_kws_correct_both(int intended)
{
    if (!dual.pending || !codol_kws_can_review() || intended < -1 || intended > 1) {
        codol_kws_discard_review();
        return false;
    }
    /* Rejecting both marks both banks. A directed confirmation only teaches
     * the other bank a negative if that profile actually fired. */
    int winner = (int)selected;
    int other = 1 - winner;
    bool update_other = intended < 0 || intended == other || dual.other_hit;
    phrase_t query = review.last;
    float other_base = dual.other_base;
    bool ok = true;
    if (intended < 0 || intended == winner || reason == CODOL_KWS_OK)
        ok = codol_kws_correct(intended == winner);
    if (update_other) {
        codol_kws_select_profile((unsigned)other);
        review.last = query;
        review.last_base = other_base;
        ok = codol_kws_correct(intended == other) && ok;
    }
    codol_kws_select_profile(intended < 0 ? (unsigned)winner : (unsigned)intended);
    codol_kws_discard_review();
    return ok;
}
#endif
