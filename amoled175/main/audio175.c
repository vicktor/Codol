/* Waveshare ESP32-S3-Touch-AMOLED-1.75C.
 * Pines de examples/arduino/libraries/board_config/pin_config.h.
 * ES7210 MIC1/MIC2 como en examples/esp-idf/05_Spec_Analyzer.
 * Una única tarea hace captura, reproducción y reposo (semidúplex).
 * La tarea de pantalla solo consulta el nivel de salida y la boca.
 */
#include "audio175.h"
#include "output_meter.h"
#include "echo02.h"
#include "esp_heap_caps.h"
#include "power175.h"
#include <stdbool.h>
#include <stdatomic.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

enum {
    RATE = 16000, FRAMES = 160, DESCRIPTORS = 8, WAIT_MS = 250,
    FADE = RATE / 200, TONE_FRAMES = RATE * 90 / 1000,
};
#define PA_CTRL GPIO_NUM_46
static const char *const TAG = "audio175";
static i2s_chan_handle_t tx, rx;
static int16_t block[FRAMES * 2];
static atomic_uint overruns;
static uint32_t seen_overruns;
static bool ready;
static unsigned mic_a,mic_b;
static echo02_t *echo;
static bool voice_break,stream_open;
static int16_t ref[FRAMES*2];
void audio175_levels(unsigned *a,unsigned *b) { *a=mic_a; *b=mic_b; }
void audio175_echo(unsigned noise,bool enable) {
    if(enable && !echo) echo=heap_caps_calloc(1,sizeof *echo,MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
    if(echo) {
        memset(echo,0,sizeof *echo);
        if(enable) echo->noise=noise;
        else { heap_caps_free(echo); echo=NULL; }
    }
    voice_break=false;
}
bool audio175_interrupted(void) { return voice_break; }
static bool clear_tx, clear_rx;
static bool (*interrupt_requested)(void);
void audio175_interrupt_when(bool (*fn)(void)) { interrupt_requested=fn; }
static unsigned volume=50;
void audio175_set_volume(unsigned percent) {
    if(!ready && percent<=100) volume=percent;
}
static DRAM_ATTR output_meter_t meter;
unsigned audio175_volume(void) { return output_meter_level(&meter); }
unsigned codol_audio_output_level(void) { return audio175_volume(); }
unsigned codol_audio_mouth(void) { return output_meter_mouth(&meter); }

static bool IRAM_ATTR transmitted(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)ctx;
    if (event && event->dma_buf && event->size == sizeof block)
        output_meter_push(&meter, event->dma_buf, FRAMES, 4, 8);
    return false;
}

/* La interrupción de RX es el único escritor de este contador. */
static bool IRAM_ATTR overflow(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)event;
    (void)ctx;
    atomic_fetch_add_explicit(&overruns, 1, memory_order_relaxed);
    return false;
}

static esp_err_t start_i2s(bool capture)
{
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = DESCRIPTORS;
    chan.dma_frame_num = FRAMES;
    chan.auto_clear_after_cb = true;
    const i2s_std_config_t fmt = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE), /* MCLK = 256 × Fs */
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = GPIO_NUM_16, .bclk = GPIO_NUM_9, .ws = GPIO_NUM_45,
            .dout = GPIO_NUM_8, .din = capture ? GPIO_NUM_10 : GPIO_NUM_NC,
        },
    };
    const i2s_event_callbacks_t callbacks = { .on_recv_q_ovf = overflow };
    esp_err_t e = i2s_new_channel(&chan, &tx, capture ? &rx : NULL);
    if (e == ESP_OK) e = i2s_channel_init_std_mode(tx, &fmt);
    if (e == ESP_OK && capture) e = i2s_channel_init_std_mode(rx, &fmt);
    if (e == ESP_OK && capture) e = i2s_channel_register_event_callback(rx, &callbacks, NULL);
    const i2s_event_callbacks_t tx_callbacks = { .on_sent = transmitted };
    if (e == ESP_OK) e = i2s_channel_register_event_callback(tx, &tx_callbacks, NULL);
    if (e == ESP_OK) e = i2s_channel_enable(tx);
    if (e == ESP_OK && capture) e = i2s_channel_enable(rx);
    return e;
}

/* esp_codec_dev configura el hardware y conserva los códecs necesarios abiertos.
 * Las transferencias usan los mismos canales IDF para acotar la espera.
 */
static struct {
    const audio_codec_data_if_t *data;
    const audio_codec_gpio_if_t *gpio;
    const audio_codec_ctrl_if_t *dac_ctrl, *adc_ctrl;
    const audio_codec_if_t *dac, *adc;
    esp_codec_dev_handle_t speaker, mic;
} codecs;

/* Dos ACK no identifican el silicio. Verificar los dos bytes de fabricante
 * y modelo antes de escribir en los códecs. No restringir la revisión.
 * ES8311 DS, registros FD/FE. ES7210 DS, registros 3D/3E.
 */
static bool is_codec(const audio_codec_ctrl_if_t *ctrl, int reg, uint16_t expected)
{
    uint8_t hi = 0, lo = 0;
    return ctrl->read_reg &&
           ctrl->read_reg(ctrl, reg, 1, &hi, 1) == ESP_CODEC_DEV_OK &&
           ctrl->read_reg(ctrl, reg + 1, 1, &lo, 1) == ESP_CODEC_DEV_OK &&
           ((uint16_t)hi << 8 | lo) == expected;
}

/* AD1 y AD0 del ES7210 permiten cuatro direcciones. En la 1.75C
 * hay que contemplar también 0x42. IDF sondea en 7 bits y el adaptador
 * de esp_codec_dev recibe la dirección desplazada un bit.
 */
static esp_err_t find_adc(i2c_master_bus_handle_t bus)
{
    audio_codec_i2c_cfg_t cfg = { .port = I2C_NUM_0, .bus_handle = bus };
    for (unsigned addr = 0x40; addr <= 0x43; ++addr) {
        esp_err_t e = i2c_master_probe(bus, addr, 100);
        if (e == ESP_ERR_NOT_FOUND) continue;
        if (e != ESP_OK) return e;
        cfg.addr = addr << 1;
        const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&cfg);
        if (!ctrl) return ESP_ERR_NO_MEM;
        if (is_codec(ctrl, 0x3d, 0x7210)) {
            codecs.adc_ctrl = ctrl;
            ESP_LOGI(TAG, "ES7210 en 0x%02x", addr);
            return ESP_OK;
        }
        audio_codec_delete_ctrl_if(ctrl);
    }
    ESP_LOGE(TAG, "No se identifica ES7210 en 0x40–0x43. PA apagado.");
    return ESP_ERR_NOT_FOUND;
}

static esp_err_t start_codecs(i2c_master_bus_handle_t bus)
{
    audio_codec_i2s_cfg_t i2s = { .port = I2S_NUM_0, .tx_handle = tx, .rx_handle = rx };
    audio_codec_i2c_cfg_t i2c = {
        .port = I2C_NUM_0, .bus_handle = bus, .addr = ES8311_CODEC_DEFAULT_ADDR,
    };
    codecs.data = audio_codec_new_i2s_data(&i2s);
    codecs.gpio = audio_codec_new_gpio();
    codecs.dac_ctrl = audio_codec_new_i2c_ctrl(&i2c);
    if (!codecs.data || !codecs.gpio || !codecs.dac_ctrl) return ESP_ERR_NO_MEM;
    if (!is_codec(codecs.dac_ctrl, 0xfd, 0x8311)) {
        ESP_LOGE(TAG, "Identificación de ES8311 fallida. PA apagado.");
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (rx) {
        esp_err_t e = find_adc(bus);
        if (e != ESP_OK) return e;
    }

    es8311_codec_cfg_t dac = {
        .ctrl_if = codecs.dac_ctrl, .gpio_if = codecs.gpio,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = GPIO_NUM_NC, /* Nunca ceder PA_CTRL al controlador. */
        .use_mclk = true,
    };
    es7210_codec_cfg_t adc = {
        .ctrl_if = codecs.adc_ctrl,
        .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2,
    };
    codecs.dac = es8311_codec_new(&dac);
    if (rx) codecs.adc = es7210_codec_new(&adc);
    if (!codecs.dac || (rx && !codecs.adc)) return ESP_FAIL;

    esp_codec_dev_cfg_t speaker = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = codecs.dac, .data_if = codecs.data,
    };
    esp_codec_dev_cfg_t mic = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = codecs.adc, .data_if = codecs.data,
    };
    codecs.speaker = esp_codec_dev_new(&speaker);
    if (rx) codecs.mic = esp_codec_dev_new(&mic);
    if (!codecs.speaker || (rx && !codecs.mic)) return ESP_ERR_NO_MEM;
    esp_codec_dev_sample_info_t fmt = { .sample_rate = RATE, .channel = 2, .bits_per_sample = 16 };
    if (esp_codec_dev_open(codecs.speaker, &fmt) != ESP_CODEC_DEV_OK ||
        (rx && esp_codec_dev_open(codecs.mic, &fmt) != ESP_CODEC_DEV_OK) ||
        esp_codec_dev_set_out_vol(codecs.speaker, (int)volume) != ESP_CODEC_DEV_OK ||
        (rx && esp_codec_dev_set_in_gain(codecs.mic, 24.0f) != ESP_CODEC_DEV_OK))
        return ESP_FAIL;
    return ESP_OK;
}

/* esp_codec_dev desactiva los canales al cerrar. Si el arranque quedó
 * a medias, alguno puede seguir activo y hay que detenerlo aquí.
 */
static esp_err_t release_channel(i2s_chan_handle_t ch)
{
    if (!ch) return ESP_OK;
    esp_err_t e = i2s_del_channel(ch);
    if (e == ESP_ERR_INVALID_STATE) {
        e = i2s_channel_disable(ch);
        if (e == ESP_OK) e = i2s_del_channel(ch);
    }
    return e;
}

esp_err_t audio175_sleep(void)
{
    ready = false;
    stream_open=false;
    memset(ref,0,sizeof ref);
    audio175_echo(0,false);
    clear_rx = clear_tx = false;
    esp_err_t off = gpio_set_level(PA_CTRL, 0);
    if (codecs.mic) esp_codec_dev_delete(codecs.mic);
    if (codecs.speaker) esp_codec_dev_delete(codecs.speaker);
    if (codecs.adc) audio_codec_delete_codec_if(codecs.adc);
    if (codecs.dac) audio_codec_delete_codec_if(codecs.dac);
    if (codecs.adc_ctrl) audio_codec_delete_ctrl_if(codecs.adc_ctrl);
    if (codecs.dac_ctrl) audio_codec_delete_ctrl_if(codecs.dac_ctrl);
    if (codecs.gpio) audio_codec_delete_gpio_if(codecs.gpio);
    if (codecs.data) audio_codec_delete_data_if(codecs.data);
    memset(&codecs, 0, sizeof codecs);
    esp_err_t rx_err = release_channel(rx);
    esp_err_t tx_err = release_channel(tx);
    if (rx_err == ESP_OK) rx = NULL;
    if (tx_err == ESP_OK) tx = NULL;
    output_meter_stop(&meter);
    memset(block, 0, sizeof block);
    if (off != ESP_OK) return off;
    return rx_err != ESP_OK ? rx_err : tx_err;
}

static esp_err_t receive(size_t frames)
{
    const size_t bytes = frames * 2 * sizeof(block[0]);
    size_t got = 0;
    const esp_err_t e = i2s_channel_read(rx, block, bytes, &got, WAIT_MS);
    if (e != ESP_OK) return e;
    return got == bytes ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

static esp_err_t drain_rx(void)
{
    /* Una vuelta de DMA y el bloque parcial anterior a la transición. */
    for (unsigned i = 0; i < DESCRIPTORS + 1; ++i) {
        const esp_err_t e = receive(FRAMES);
        if (e != ESP_OK) return e;
    }
    seen_overruns = atomic_load_explicit(&overruns, memory_order_relaxed);
    clear_rx = false;
    return ESP_OK;
}

static esp_err_t start_audio(bool capture)
{
    if (ready || rx || tx) return ESP_ERR_INVALID_STATE;
    const gpio_config_t pa = { .pin_bit_mask = 1ULL << PA_CTRL, .mode = GPIO_MODE_OUTPUT };
    esp_err_t e = gpio_set_level(PA_CTRL, 0);
    if (e == ESP_OK) e = gpio_config(&pa);
    if (e != ESP_OK) return e;
    i2c_master_bus_handle_t bus = power175_bus();
    if (!bus) return ESP_ERR_INVALID_STATE;
    e = i2c_master_probe(bus, ES8311_CODEC_DEFAULT_ADDR >> 1, 100);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "Falta ES8311. Verificar ALDO1, SDA15 y SCL14. PA apagado.");
        return e;
    }
    e = start_i2s(capture);
    if (e == ESP_OK) e = start_codecs(bus);
    if (e == ESP_OK && capture) e = drain_rx();
    if (e != ESP_OK) {
        audio175_sleep();
        return e;
    }
    ready = true;
    ESP_LOGI(TAG, "I2S0 a 16 kHz, %s, PA apagado", capture ? "ES8311 y ES7210" : "solo ES8311");
    return ESP_OK;
}

esp_err_t codol_audio_init(void) { return start_audio(true); }
esp_err_t audio175_speaker_only(void) { return start_audio(false); }

esp_err_t codol_audio_read(int16_t *pcm, size_t frames)
{
    if (!pcm || !frames || frames > SIZE_MAX / sizeof(*pcm)) return ESP_ERR_INVALID_ARG;
    if (!ready || !rx) return ESP_ERR_INVALID_STATE;
    if (clear_rx) {
        const esp_err_t e = drain_rx();
        if (e != ESP_OK) return e;
    }
    while (frames) {
        const size_t n = frames > FRAMES ? FRAMES : frames;
        const esp_err_t e = receive(n);
        if (e != ESP_OK) return e;
        if (atomic_load_explicit(&overruns, memory_order_relaxed) != seen_overruns) {
            const esp_err_t drain = drain_rx();
            return drain == ESP_OK ? ESP_ERR_INVALID_RESPONSE : drain;
        }
        /* Primera ranura de MIC1/MIC2. No sumar canales ni la referencia de eco. */
        unsigned a=0,b=0;
        for (size_t i=0;i<n;++i) {
            pcm[i]=block[2*i];
            a+=echo02_abs(block[2*i]); b+=echo02_abs(block[2*i+1]);
        }
        mic_a=a/n; mic_b=b/n;
        pcm += n;
        frames -= n;
    }
    return ESP_OK;
}

static esp_err_t send_block(void)
{
    /* En la tarea de audio, nunca en el callback DMA. Se comprueba también
     * en el bloque inicial y al vaciar los últimos descriptores. */
    if (interrupt_requested && interrupt_requested()) return ESP_ERR_INVALID_STATE;
    size_t sent = 0;
    const esp_err_t e = i2s_channel_write(tx, block, sizeof block, &sent, WAIT_MS);
    if (e != ESP_OK) return e;
    return sent == sizeof block ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

static esp_err_t play(const int16_t *pcm, size_t frames)
{
    static const int16_t sine[16] = {
        0,784,1448,1892,2048,1892,1448,784,0,-784,-1448,-1892,-2048,-1892,-1448,-784,
    };
    if (!ready) return ESP_ERR_INVALID_STATE;
    memset(block, 0, sizeof block);
    /* Si se interrumpió la frase anterior, descartar su cola con el PA
     * apagado antes de permitir que se oiga otra vez el altavoz. */
    esp_err_t e = ESP_OK;
    unsigned prefill = clear_tx ? DESCRIPTORS + 1 : 1;
    for (unsigned i = 0; i < prefill && e == ESP_OK; ++i) e = send_block();
    if (e == ESP_OK) e = gpio_set_level(PA_CTRL, volume!=0);
    if (e == ESP_OK) output_meter_start(&meter);
    for (size_t pos = 0; pos < frames && e == ESP_OK; ) {
        const size_t n = frames - pos > FRAMES ? FRAMES : frames - pos;
        memset(block, 0, sizeof block);
        for (size_t i = 0; i < n; ++i) {
            const size_t p = pos + i;
            const size_t tail = frames - 1 - p;
            int gain = p < FADE ? (int)p : FADE;
            if (tail < (size_t)gain) gain = (int)tail;
            const int sample = pcm ? pcm[p] / 4 : sine[p % 16];
            block[2*i] = block[2*i + 1] = (int16_t)(sample * gain / FADE);
        }
        e = send_block();
        if (e == ESP_OK && rx) e = receive(FRAMES); /* Descartar el eco sin llenar RX. */
        pos += n;
    }
    /* El bloque final de voz debe salir físicamente antes de apagar el PA. */
    memset(block, 0, sizeof block);
    for (unsigned i = 0; i < DESCRIPTORS + 1 && e == ESP_OK; ++i) e = send_block();
    const esp_err_t off = gpio_set_level(PA_CTRL, 0);
    output_meter_stop(&meter);
    /* No esperar otra vuelta de DMA al cancelar. El propietario puede
     * procesar inmediatamente el botón y cerrar el audio por privacidad. */
    clear_tx = e != ESP_OK;
    clear_rx = rx != NULL;
    if (off != ESP_OK) return off;
    if (e != ESP_OK || !rx) return e;
    return drain_rx();
}

esp_err_t codol_audio_play(const int16_t *pcm, size_t frames)
{
    if (!pcm || !frames || frames > SIZE_MAX / sizeof(*pcm)) return ESP_ERR_INVALID_ARG;
    return play(pcm, frames);
}

esp_err_t codol_audio_beep(void)
{
    return play(NULL, TONE_FRAMES);
}

/* USB stream owns PA continuously through the response. The network side
 * supplies multiples of 160 except for the final fragment. Drain on exit. */
esp_err_t audio175_chunk(const int16_t *pcm,size_t n,bool first,bool last) {
    if(!ready || !pcm || !n || (!last && n%FRAMES) || first==stream_open)
        return ESP_ERR_INVALID_STATE;
    esp_err_t err=ESP_OK;
    if(first) {
        stream_open=true;
        memset(block,0,sizeof block);
        for(unsigned i=0;i<(clear_tx?DESCRIPTORS+1u:1u) && err==ESP_OK;i++) err=send_block();
        if(err==ESP_OK) err=gpio_set_level(PA_CTRL,volume!=0);
        if(err==ESP_OK) output_meter_start(&meter);
    }
    for(size_t p=0;p<n && err==ESP_OK;p+=FRAMES) {
        memset(block,0,sizeof block);
        for(unsigned i=0;i<FRAMES && p+i<n;i++) {
            size_t k=p+i;
            int gain=first && k<FADE?(int)k:FADE;
            if(last && n-1-k<(size_t)gain) gain=(int)(n-1-k);
            block[2*i]=block[2*i+1]=(int16_t)(pcm[k]*gain/(4*FADE));
        }
        if(echo) memcpy(ref,block,sizeof ref);
        err=send_block();
        if(err==ESP_OK && rx) {
            err=receive(FRAMES);
            if(err==ESP_OK && echo && echo02_frame(echo,ref,block)) {
                voice_break=true;
                err=ESP_ERR_INVALID_STATE;
            }
        }
    }
    if(!last && err==ESP_OK) return ESP_OK;
    memset(block,0,sizeof block);
    for(unsigned i=0;i<DESCRIPTORS+1 && err==ESP_OK;i++) err=send_block();
    esp_err_t off=gpio_set_level(PA_CTRL,0);
    output_meter_stop(&meter);
    stream_open=false;
    clear_tx=err!=ESP_OK;
    clear_rx=rx!=NULL;
    return off==ESP_OK?err:off;
}
esp_err_t audio175_test_tones(void) {
    /* Triangle waves at 250, 500, 1000 and 2000 Hz, with PA ramp. */
    int16_t wave[FRAMES];
    for(int k=0;k<4;k++) {
        int period=64>>k;
        for(int b=0;b<22;b++) {
            for(int i=0;i<FRAMES;i++) {
                int t=(b*FRAMES+i)%period;
                wave[i]=b>=18?0:(int16_t)((t<period/2?t:period-t)*16384/period-4096);
            }
            esp_err_t e=audio175_chunk(wave,FRAMES,k==0 && !b,k==3 && b==21);
            if(e!=ESP_OK) return e;
        }
    }
    return ESP_OK;
}
