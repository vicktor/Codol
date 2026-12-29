/* Waveshare ESP32-S3-Touch-LCD-1.85C-BOX Rev 2.0. No compatible con V1.
 * Esquema ESP32-S3-Touch-LCD-1.85C_V2.pdf, ES8311 + ES7210 y NS4150B.
 * Una sola tarea es propietaria de la API de audio y de los bloques PCM.
 */
#include "audio.h"
#include "output_meter.h"
#include "box.h"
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
    RATE = 16000, FRAMES = 160, DESCRIPTORS = 16, WAIT_MS = 250,
    FADE = RATE / 200, TONE_FRAMES = RATE * 90 / 1000,
};
#define PA_CTRL GPIO_NUM_15
static const char *const TAG = "audio_box";
static i2s_chan_handle_t tx, rx;
static int16_t block[FRAMES * 2];
static volatile uint32_t overruns;
static uint32_t seen_overruns;
static bool ready;
static DRAM_ATTR output_meter_t meter;
unsigned box_volume(void) { return output_meter_level(&meter); }
unsigned codol_audio_mouth(void) { return output_meter_mouth(&meter); }

static bool IRAM_ATTR transmitted(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)ctx;
    if(event && event->dma_buf && event->size==sizeof block)
        output_meter_push(&meter,event->dma_buf,FRAMES,4,8);
    return false;
}

/* La interrupción de RX es el único escritor de este contador. */
static bool IRAM_ATTR overflow(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)event;
    (void)ctx;
    ++overruns;
    return false;
}

static esp_err_t start_i2s(void)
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
            .mclk = GPIO_NUM_2, .bclk = GPIO_NUM_48, .ws = GPIO_NUM_38,
            .dout = GPIO_NUM_47, .din = GPIO_NUM_39,
        },
    };
    const i2s_event_callbacks_t callbacks = { .on_recv_q_ovf = overflow };
    esp_err_t e = i2s_new_channel(&chan, &tx, &rx);
    if (e == ESP_OK) e = i2s_channel_init_std_mode(tx, &fmt);
    if (e == ESP_OK) e = i2s_channel_init_std_mode(rx, &fmt);
    if (e == ESP_OK) e = i2s_channel_register_event_callback(rx, &callbacks, NULL);
    const i2s_event_callbacks_t tx_callbacks = { .on_sent = transmitted };
    if (e == ESP_OK) e = i2s_channel_register_event_callback(tx, &tx_callbacks, NULL);
    if (e == ESP_OK) e = i2s_channel_enable(tx);
    if (e == ESP_OK) e = i2s_channel_enable(rx);
    return e;
}

/* esp_codec_dev configura el hardware y conserva los dos códecs abiertos.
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

static esp_err_t start_codecs(i2c_master_bus_handle_t bus)
{
    audio_codec_i2s_cfg_t i2s = { .port = I2S_NUM_0, .tx_handle = tx, .rx_handle = rx };
    audio_codec_i2c_cfg_t i2c = {
        .port = I2C_NUM_0, .bus_handle = bus, .addr = ES8311_CODEC_DEFAULT_ADDR,
    };
    codecs.data = audio_codec_new_i2s_data(&i2s);
    codecs.gpio = audio_codec_new_gpio();
    codecs.dac_ctrl = audio_codec_new_i2c_ctrl(&i2c);
    i2c.addr = ES7210_CODEC_DEFAULT_ADDR;
    codecs.adc_ctrl = audio_codec_new_i2c_ctrl(&i2c);
    if (!codecs.data || !codecs.gpio || !codecs.adc_ctrl || !codecs.dac_ctrl)
        return ESP_ERR_NO_MEM;
    if (!is_codec(codecs.dac_ctrl, 0xfd, 0x8311) ||
        !is_codec(codecs.adc_ctrl, 0x3d, 0x7210)) {
        ESP_LOGE(TAG, "Identificación de ES8311/ES7210 fallida. PA apagado.");
        return ESP_ERR_INVALID_RESPONSE;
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
    codecs.adc = es7210_codec_new(&adc);
    if (!codecs.dac || !codecs.adc) return ESP_FAIL;

    esp_codec_dev_cfg_t speaker = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = codecs.dac, .data_if = codecs.data,
    };
    esp_codec_dev_cfg_t mic = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = codecs.adc, .data_if = codecs.data,
    };
    codecs.speaker = esp_codec_dev_new(&speaker);
    codecs.mic = esp_codec_dev_new(&mic);
    if (!codecs.speaker || !codecs.mic) return ESP_ERR_NO_MEM;
    esp_codec_dev_sample_info_t fmt = { .sample_rate = RATE, .channel = 2, .bits_per_sample = 16 };
    if (esp_codec_dev_open(codecs.speaker, &fmt) != ESP_CODEC_DEV_OK ||
        esp_codec_dev_open(codecs.mic, &fmt) != ESP_CODEC_DEV_OK ||
        esp_codec_dev_set_out_vol(codecs.speaker, 50) != ESP_CODEC_DEV_OK ||
        esp_codec_dev_set_in_gain(codecs.mic, 24.0f) != ESP_CODEC_DEV_OK)
        return ESP_FAIL;
    return ESP_OK;
}

static void release_audio(void)
{
    if (codecs.mic) {
        esp_codec_dev_close(codecs.mic);
        esp_codec_dev_delete(codecs.mic);
    }
    if (codecs.speaker) {
        esp_codec_dev_close(codecs.speaker);
        esp_codec_dev_delete(codecs.speaker);
    }
    if (codecs.adc) audio_codec_delete_codec_if(codecs.adc);
    if (codecs.dac) audio_codec_delete_codec_if(codecs.dac);
    if (codecs.adc_ctrl) audio_codec_delete_ctrl_if(codecs.adc_ctrl);
    if (codecs.dac_ctrl) audio_codec_delete_ctrl_if(codecs.dac_ctrl);
    if (codecs.gpio) audio_codec_delete_gpio_if(codecs.gpio);
    if (codecs.data) audio_codec_delete_data_if(codecs.data);
    memset(&codecs, 0, sizeof codecs);
    if (rx) {
        i2s_channel_disable(rx);
        i2s_del_channel(rx);
    }
    if (tx) {
        i2s_channel_disable(tx);
        i2s_del_channel(tx);
    }
    rx = tx = NULL;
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
    seen_overruns = overruns;
    return ESP_OK;
}

esp_err_t codol_audio_init(void)
{
    if (ready) return ESP_ERR_INVALID_STATE;
    const gpio_config_t pa = { .pin_bit_mask = 1ULL << PA_CTRL, .mode = GPIO_MODE_OUTPUT };
    esp_err_t e = gpio_set_level(PA_CTRL, 0);
    if (e == ESP_OK) e = gpio_config(&pa);
    if (e != ESP_OK) return e;
    i2c_master_bus_handle_t bus = box_bus();
    if (!bus) return ESP_ERR_INVALID_STATE;
    /* Las macros de esp_codec_dev son direcciones de 8 bits. El sondeo
     * de ESP-IDF usa 7 bits. La V1 no incorpora este par de dispositivos.
     */
    e = i2c_master_probe(bus, ES8311_CODEC_DEFAULT_ADDR >> 1, 100);
    if (e == ESP_OK) e = i2c_master_probe(bus, ES7210_CODEC_DEFAULT_ADDR >> 1, 100);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "Falta ES8311 o ES7210. Verificar Rev 2.0, SDA11 y SCL10. PA apagado.");
        return e;
    }
    e = start_i2s();
    if (e == ESP_OK) e = start_codecs(bus);
    if (e == ESP_OK) e = drain_rx();
    if (e != ESP_OK) {
        release_audio();
        return e;
    }
    ready = true;
    ESP_LOGI(TAG, "ES8311 y ES7210, I2S0 a 16 kHz, captura MIC1, PA apagado");
    return ESP_OK;
}

esp_err_t codol_audio_read(int16_t *pcm, size_t frames)
{
    if (!pcm || !frames || frames > SIZE_MAX / sizeof(*pcm)) return ESP_ERR_INVALID_ARG;
    if (!ready) return ESP_ERR_INVALID_STATE;
    while (frames) {
        const size_t n = frames > FRAMES ? FRAMES : frames;
        const esp_err_t e = receive(n);
        if (e != ESP_OK) return e;
        if (overruns != seen_overruns) {
            const esp_err_t drain = drain_rx();
            return drain == ESP_OK ? ESP_ERR_INVALID_RESPONSE : drain;
        }
        /* SDOUT1, primera ranura del par MIC1/MIC2. No mezclar con MIC3 (AEC). */
        for (size_t i = 0; i < n; ++i) pcm[i] = block[2 * i];
        pcm += n;
        frames -= n;
    }
    return ESP_OK;
}

static esp_err_t send_block(void)
{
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
    esp_err_t e = send_block();
    if (e == ESP_OK) e = gpio_set_level(PA_CTRL, 1);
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
        if (e == ESP_OK) e = receive(FRAMES); /* Descartar el eco sin llenar RX. */
        pos += n;
    }
    /* El bloque final de voz debe salir físicamente antes de apagar el PA. */
    memset(block, 0, sizeof block);
    for (unsigned i = 0; i < DESCRIPTORS + 1 && e == ESP_OK; ++i) e = send_block();
    output_meter_stop(&meter);
    const esp_err_t off = gpio_set_level(PA_CTRL, 0);
    if (off != ESP_OK) return off;
    const esp_err_t drain = drain_rx();
    return e == ESP_OK ? drain : e;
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
