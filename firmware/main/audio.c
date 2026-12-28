/* Còdol A2, ESP32-S3. MK1 T5848 y U7 MAX98357A comparten BCLK y WS. */
#include "audio.h"
#include "display.h"
#include "sdkconfig.h"
#include <stdbool.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_log.h"

#ifndef CODOL_AUDIO_AAD_D1
#define CODOL_AUDIO_AAD_D1 1
#endif

#define MIC_IRQ GPIO_NUM_4
#define MIC_DATA GPIO_NUM_5
#define BCLK GPIO_NUM_6
#define WS GPIO_NUM_7
#define TX_AUDIO GPIO_NUM_15
#define THSEL GPIO_NUM_16

enum {
    RATE = 16000, FRAMES = 240, FRAME_BYTES = 6, DESCRIPTORS = 13,
    BLOCK_BYTES = FRAMES * FRAME_BYTES, WAIT_MS = 250,
};
static const char *const TAG = "audio";
static i2s_chan_handle_t tx, rx;
static uint8_t block[BLOCK_BYTES];
static volatile uint32_t overruns;
static uint32_t seen_overruns;

#if CONFIG_CODOL_PANEL_EXPERIMENTAL
/* Medir al terminar un descriptor de TX, antes de auto_clear_after_cb.
 * La escritura de I2S puede adelantarse hasta una vuelta completa del DMA.
 * El búfer ya incluye los fundidos y la atenuación, con dos canales iguales.
 * La ISR no conserva el puntero al descriptor ni accede a PSRAM o a I2C.
 */
static atomic_uint meter_on, meter_level;
static bool IRAM_ATTR transmitted(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)ctx;
    if (!atomic_load_explicit(&meter_on, memory_order_relaxed)) return false;
    unsigned sum = 0;
    if (event && event->dma_buf && event->size == BLOCK_BYTES) {
        const uint8_t *p = event->dma_buf;
        for (unsigned i = 0; i < FRAMES; ++i, p += FRAME_BYTES) {
            const int sample = (int16_t)((uint16_t)p[1] | ((uint16_t)p[2] << 8));
            sum += sample < 0 ? -sample : sample;
        }
    }
    /* Envolvente digital. La media absoluta de 1600 equivale al nivel 100. */
    const unsigned level = sum / (FRAMES * 16u);
    atomic_store_explicit(&meter_level, level > 100 ? 100 : level, memory_order_relaxed);
    return false;
}
#endif

unsigned codol_audio_output_level(void)
{
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    if (atomic_load_explicit(&meter_on, memory_order_relaxed))
        return atomic_load_explicit(&meter_level, memory_order_relaxed);
#endif
    return 0;
}

/* Las interrupciones de RX son el único escritor de este contador. */
static bool IRAM_ATTR overflow(i2s_chan_handle_t ch, i2s_event_data_t *event, void *ctx)
{
    (void)ch;
    (void)event;
    (void)ctx;
    ++overruns;
    return false;
}

static esp_err_t low_pins(void)
{
    const gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << BCLK) | (1ULL << WS) |
                        (1ULL << THSEL) | (1ULL << TX_AUDIO),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t irq = {
        .pin_bit_mask = 1ULL << MIC_IRQ, .mode = GPIO_MODE_INPUT,
    };
    esp_err_t e = gpio_config(&outputs);
    if (e == ESP_OK) e = gpio_set_level(BCLK, 0);
    if (e == ESP_OK) e = gpio_set_level(WS, 0);
    if (e == ESP_OK) e = gpio_set_level(THSEL, 0);
    if (e == ESP_OK) e = gpio_set_level(TX_AUDIO, 0);
    if (e == ESP_OK) e = gpio_config(&irq);
    return e;
}

#if CODOL_AUDIO_AAD_D1
/* TDK DS-000479, §§5.3 y 5.6.11. SPI2 sólo serializa los niveles de THSEL.
 * Un bit SPI equivale a un ciclo SCK. Las pausas son ceros en el mismo DMA.
 */
enum { AAD_BYTES = 3072 };
static const uint8_t registers[][2] = {
    {0x5C,0},{0x3E,0},{0x6F,0},{0x3B,0},{0x4C,0},
    {0x29,0},{0x2A,0},{0x2B,0x16},{0x2C,0x32},{0x2D,0xC0},
    {0x2E,0},{0x2F,0},{0x30,0},{0x31,0x13},{0x32,0x41},{0x33,0x24},
    {0x29,1},
};
enum { WRITES = sizeof registers / sizeof registers[0] };
_Static_assert(256 + WRITES * (20 + 24 * 40 + 150 + 64) + 256 + 31 <= AAD_BYTES * 8,
               "El vector THSEL excede la reserva DMA");

static size_t high_bits(uint8_t *dst, size_t offset, size_t n)
{
    for (size_t i = offset; i < offset + n; ++i) {
        dst[i / 8] |= (uint8_t)(0x80u >> (i % 8));
    }
    return offset + n;
}

static size_t thsel_bits(uint8_t *dst, size_t *stop)
{
    memset(dst, 0, AAD_BYTES);
    size_t pos = 256;
    for (size_t i = 0; i < WRITES; ++i) {
        const uint32_t word = (0xA6u << 16) | ((uint32_t)registers[i][0] << 8)
                            | registers[i][1];
        pos = high_bits(dst, pos, 10) + 10;
        for (int bit = 23; bit >= 0; --bit) {
            pos = high_bits(dst, pos, (word & (1u << bit)) ? 30 : 10) + 10;
        }
        *stop = high_bits(dst, pos, 150);
        pos = *stop + 64;
    }
    return (pos + 256 + 31) & ~(size_t)31;
}

/* A 100 kHz el pulso de unos 12 us puede ocupar una o dos muestras.
 * Descartar líneas pegadas a nivel alto. El osciloscopio sigue siendo necesario.
 */
static bool short_ack(const uint8_t *in, size_t stop, size_t bits)
{
    unsigned width = 0;
    for (size_t i = stop - 25; i < bits; ++i) {
        if (in[i / 8] & (0x80u >> (i % 8))) {
            ++width;
        } else if (width) {
            if (width <= 2 && i - width > stop - 25) return true;
            width = 0;
        }
    }
    return false;
}

static esp_err_t start_d1(void)
{
    const spi_bus_config_t bus = {
        .mosi_io_num = THSEL, .miso_io_num = MIC_IRQ, .sclk_io_num = BCLK,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = AAD_BYTES,
        .data4_io_num = -1, .data5_io_num = -1, .data6_io_num = -1, .data7_io_num = -1,
    };
    const spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 100000, .mode = 0, .spics_io_num = -1, .queue_size = 1,
    };
    spi_device_handle_t dev = NULL;
    esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) return e;
    uint8_t *out = spi_bus_dma_memory_alloc(SPI2_HOST, AAD_BYTES, 0);
    uint8_t *in = spi_bus_dma_memory_alloc(SPI2_HOST, AAD_BYTES, 0);
    if (out && in) {
        e = spi_bus_add_device(SPI2_HOST, &dev_cfg, &dev);
    } else {
        e = ESP_ERR_NO_MEM;
    }
    if (e == ESP_OK) {
        size_t stop = 0;
        const size_t bits = thsel_bits(out, &stop);
        spi_transaction_t t = {
            .length = bits, .rxlength = bits, .tx_buffer = out, .rx_buffer = in,
        };
        e = spi_device_transmit(dev, &t);
        if (e == ESP_OK && !short_ack(in, stop, bits)) {
            ESP_LOGW(TAG, "Sin pulso WAKE identificado. AAD D1 sin confirmar. Se mantiene la captura PCM.");
        }
        const esp_err_t removed = spi_bus_remove_device(dev);
        if (e == ESP_OK) e = removed;
    }
    free(out);
    free(in);
    const esp_err_t released = spi_bus_free(SPI2_HOST);
    if (e == ESP_OK) e = released;
    const esp_err_t pins = low_pins();
    return e == ESP_OK ? pins : e;
}
#endif

static esp_err_t receive(void *buffer, size_t bytes)
{
    size_t got = 0;
    esp_err_t e = i2s_channel_read(rx, buffer, bytes, &got, WAIT_MS);
    if (e != ESP_OK) return e;
    return got == bytes ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t codol_audio_init(void)
{
    if (tx || rx) return ESP_ERR_INVALID_STATE;
    esp_err_t e = codol_amp_enable(false);
    if (e == ESP_OK) e = low_pins();
#if CODOL_AUDIO_AAD_D1
    if (e == ESP_OK) e = start_d1();
#endif
    if (e != ESP_OK) return e;

    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = DESCRIPTORS;
    chan.dma_frame_num = FRAMES;
    chan.auto_clear_after_cb = true;
    i2s_std_config_t fmt = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_24BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED, .bclk = BCLK, .ws = WS,
            .dout = TX_AUDIO, .din = MIC_DATA,
        },
    };
    fmt.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_384;
    const i2s_event_callbacks_t callbacks = { .on_recv_q_ovf = overflow };
    bool tx_on = false, rx_on = false;
    e = i2s_new_channel(&chan, &tx, &rx);
    if (e == ESP_OK) e = i2s_channel_init_std_mode(tx, &fmt);
    if (e == ESP_OK) e = i2s_channel_init_std_mode(rx, &fmt);
    if (e == ESP_OK) e = i2s_channel_register_event_callback(rx, &callbacks, NULL);
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    const i2s_event_callbacks_t tx_callbacks = { .on_sent = transmitted };
    if (e == ESP_OK) e = i2s_channel_register_event_callback(tx, &tx_callbacks, NULL);
#endif
    if (e == ESP_OK) {
        e = i2s_channel_enable(tx);
        tx_on = e == ESP_OK;
    }
    if (e == ESP_OK) {
        e = i2s_channel_enable(rx);
        rx_on = e == ESP_OK;
    }
    /* Dos bloques completos con reloj estable antes de entregar PCM. */
    for (unsigned i = 0; i < 2 && e == ESP_OK; ++i) e = receive(block, BLOCK_BYTES);
    if (e != ESP_OK) {
        if (rx_on) i2s_channel_disable(rx);
        if (tx_on) i2s_channel_disable(tx);
        if (rx) i2s_del_channel(rx);
        if (tx) i2s_del_channel(tx);
        rx = tx = NULL;
        low_pins();
        return e;
    }
    seen_overruns = overruns;
    ESP_LOGI(TAG, "I2S0 a 16 kHz, 48 BCLK por trama, amplificador apagado");
    return ESP_OK;
}

esp_err_t codol_audio_read(int16_t *pcm, size_t frames)
{
    if (!pcm || !frames) return ESP_ERR_INVALID_ARG;
    if (!rx) return ESP_ERR_INVALID_STATE;
    while (frames) {
        const size_t n = frames > FRAMES ? FRAMES : frames;
        const esp_err_t e = receive(block, n * FRAME_BYTES);
        if (e != ESP_OK) return e;
        for (size_t i = 0; i < n; ++i) {
            /* ESP32-S3 empaqueta cada ranura en 3 bytes little endian.
             * LR a masa. Los 16 bits altos de la primera ranura son válidos.
             */
            const uint8_t *p = &block[i * FRAME_BYTES];
            pcm[i] = (int16_t)((uint16_t)p[1] | ((uint16_t)p[2] << 8));
        }
        pcm += n;
        frames -= n;
    }
    const uint32_t count = overruns;
    if (count != seen_overruns) {
        seen_overruns = count;
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

enum { TONE_FRAMES = 1440, FADE = 80 };

static void make_output(const int16_t *pcm, size_t offset, size_t frames)
{
    /* Seno de 1 kHz, -24 dBFS de pico, fundidos de 5 ms. */
    static const int16_t sine[16] = {
        0,784,1448,1892,2048,1892,1448,784,0,-784,-1448,-1892,-2048,-1892,-1448,-784,
    };
    memset(block, 0, BLOCK_BYTES);
    const size_t count = frames - offset > FRAMES ? FRAMES : frames - offset;
    for (size_t i = 0; i < count; ++i) {
        const size_t pos = offset + i;
        int gain = pos < FADE ? (int)pos : FADE;
        if (frames - 1 - pos < (size_t)gain) gain = (int)(frames - 1 - pos);
        const int sample = pcm ? pcm[pos] / 4 : sine[pos % 16];
        const uint16_t s = (uint16_t)(sample * gain / FADE);
        uint8_t *p = &block[i * FRAME_BYTES];
        p[1] = p[4] = (uint8_t)s;
        p[2] = p[5] = (uint8_t)(s >> 8);
    }
}

static esp_err_t send_block(void)
{
    size_t sent = 0;
    const esp_err_t e = i2s_channel_write(tx, block, BLOCK_BYTES, &sent, WAIT_MS);
    if (e != ESP_OK) return e;
    return sent == BLOCK_BYTES ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

static esp_err_t play(const int16_t *pcm, size_t frames)
{
    if (!tx || !rx) return ESP_ERR_INVALID_STATE;
    /* Un bloque mudo para el arranque y una vuelta completa del DMA al final.
     * En este intervalo se interrumpe deliberadamente la entrega de RX.
     */
    esp_err_t e = codol_amp_enable(true);
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    atomic_store_explicit(&meter_level, 0, memory_order_relaxed);
    atomic_store_explicit(&meter_on, e == ESP_OK, memory_order_relaxed);
#endif
    memset(block, 0, BLOCK_BYTES);
    if (e == ESP_OK) e = send_block();
    for (size_t pos = 0; pos < frames && e == ESP_OK; ) {
        make_output(pcm, pos, frames);
        e = send_block();
        pos += frames - pos > FRAMES ? FRAMES : frames - pos;
    }
    memset(block, 0, BLOCK_BYTES);
    for (unsigned i = 0; i < DESCRIPTORS + 1 && e == ESP_OK; ++i) e = send_block();
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    atomic_store_explicit(&meter_on, 0, memory_order_relaxed);
#endif
    const esp_err_t off = codol_amp_enable(false);
    if (off != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al apagar U7. Revisar AMP_EN y SD_MODE.");
        return off;
    }
    /* Descarta la cola completa de RX más el descriptor que estaba en curso.
     * Mantener la primera causa si también falla la recuperación de RX.
     */
    for (unsigned i = 0; i < DESCRIPTORS + 1; ++i) {
        const esp_err_t drain = receive(block, BLOCK_BYTES);
        if (drain != ESP_OK) return e == ESP_OK ? drain : e;
    }
    seen_overruns = overruns;
    return e;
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
