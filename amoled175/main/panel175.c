/*
 * Waveshare ESP32-S3-Touch-AMOLED-1.75C, native ESP-IDF 5.4 driver.
 * Hardware reference: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C
 * at 82f19733b9480e1c5f4fd843e996497605f286be, examples/arduino/
 *   examples/05_LVGL_Widgets/13_LVGL_Widgets.ino (geometry, bus)
 *   libraries/board_config/pin_config.h (wiring)
 *   libraries/GFX_Library_for_Arduino/src/display/Arduino_CO5300.h (registers)
 *   libraries/SensorLib/src/touch/TouchDrvCST92xx.cpp (report format)
 */
#include "panel175.h"
#include "scale175.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define CHECK175(x) ESP_RETURN_ON_ERROR((x),"panel175",#x)
enum { TP_RESET=2, LCD_RESET=1, TP_ADDR=0x5a, BRIGHTNESS=144 };
static i2c_master_dev_handle_t touch;
static int64_t pressed_until;
static esp_lcd_panel_io_handle_t lcd;
static SemaphoreHandle_t sent;
static uint16_t *dma[2], map[SIDE175];
static bool pending, visible, ready;
static uint8_t brightness=BRIGHTNESS;

/* At least the required minimum time even when called just before a tick. */
static void delay_ms(unsigned ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms)+1);
}

esp_err_t panel175_touch_init(i2c_master_bus_handle_t bus)
{
    if (!bus) return ESP_ERR_INVALID_ARG;
    if (touch) return ESP_ERR_INVALID_STATE;
    /* power175_init already configured the two reset pins high and the
     * IRQ as input with pull-up. Never issue CST92xx's sleep command. */
    CHECK175(gpio_set_level(TP_RESET,0));
    delay_ms(10);
    CHECK175(gpio_set_level(TP_RESET,1));
    delay_ms(100);
    CHECK175(i2c_master_probe(bus,TP_ADDR,60));
    i2c_device_config_t cfg={.device_address=TP_ADDR,.scl_speed_hz=400000};
    return i2c_master_bus_add_device(bus,&cfg,&touch);
}

esp_err_t panel175_touch(bool *active) {
    return panel175_point(active,NULL,NULL);
}
esp_err_t panel175_point(bool *active,int *x,int *y)
{
    static int last_x,last_y;
    if (!active) return ESP_ERR_INVALID_ARG;
    *active=false;
    if (!touch) return ESP_ERR_INVALID_STATE;
    /* INT is a pulse, not the current finger state. Read the report
     * instead of gating reads on the pin. Acknowledge even a release. */
    const uint8_t ack[]={0xd0,0x00,0xab};
    uint8_t data[15];
    CHECK175(i2c_master_transmit_receive(touch,ack,2,data,sizeof data,60));
    CHECK175(i2c_master_transmit(touch,ack,sizeof ack,60));
    int64_t now=esp_timer_get_time();
    unsigned n=data[5]&0x7f;
    if (data[6]==0xab && n>=1 && n<=2 && (data[0]>>4)<2 && (data[0]&15)==6) {
        unsigned px=(data[1]<<4)|(data[3]>>4),py=(data[2]<<4)|(data[3]&15);
        if(px<466 && py<466) {
            last_x=(int)((2*px+1)*240/466);
            last_y=(int)((2*py+1)*240/466);
            pressed_until=now+60000;
        }
    }
    if(x) *x=last_x;
    if(y) *y=last_y;
    *active=now<pressed_until;
    return ESP_OK;
}

static bool color_sent(esp_lcd_panel_io_handle_t io,esp_lcd_panel_io_event_data_t *evt,void *arg)
{
    (void)io;
    (void)evt;
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)arg,&wake);
    return wake==pdTRUE;
}

static esp_err_t drain(void)
{
    if (!pending) return ESP_OK;
    /* Leave pending set on timeout. No caller may reuse either buffer
     * on a retry until the outstanding transfer has actually finished. */
    if (!xSemaphoreTake(sent,pdMS_TO_TICKS(250))) return ESP_ERR_TIMEOUT;
    pending=false;
    return ESP_OK;
}

static esp_err_t command(uint8_t reg,const uint8_t *data,size_t length)
{
    return esp_lcd_panel_io_tx_param(lcd,0x02000000|((int)reg<<8),data,length);
}

static esp_err_t value(uint8_t reg,uint8_t v)
{
    return command(reg,&v,1);
}

esp_err_t panel175_init(i2c_master_bus_handle_t bus)
{
    if (!bus) return ESP_ERR_INVALID_ARG;
    if (lcd || sent) return ESP_ERR_INVALID_STATE;
    /* Own SPI2 and two 11,184 B staging buffers until deep sleep/reset.
     * Touch can remain in use while the AMOLED is still off. */
    sent=xSemaphoreCreateBinary();
    if (!sent) return ESP_ERR_NO_MEM;
    for (unsigned i=0; i<2; ++i) {
        dma[i]=heap_caps_malloc(DMA175*sizeof(uint16_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
        if (!dma[i]) return ESP_ERR_NO_MEM;
    }
    scale175_map(map);
    spi_bus_config_t spi={
        .sclk_io_num=38, .data0_io_num=4, .data1_io_num=5, .data2_io_num=6, .data3_io_num=7,
        .data4_io_num=-1, .data5_io_num=-1, .data6_io_num=-1, .data7_io_num=-1,
        .max_transfer_sz=DMA175*sizeof(uint16_t)
    };
    CHECK175(spi_bus_initialize(SPI2_HOST,&spi,SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t cfg={
        .cs_gpio_num=12, .dc_gpio_num=-1, .pclk_hz=CODOL_SYNC?80000000:40000000, .spi_mode=0,
        .trans_queue_depth=2, .lcd_cmd_bits=32, .lcd_param_bits=8, .flags.quad_mode=true,
        .on_color_trans_done=color_sent, .user_ctx=sent
    };
    CHECK175(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,&cfg,&lcd));
    ESP_LOGI("panel175","QSPI %d MHz, sincronizacion %s",CODOL_SYNC?80:40,CODOL_SYNC?"TE":"temporizador");
    delay_ms(10);
    CHECK175(gpio_set_level(LCD_RESET,0));
    delay_ms(200);
    CHECK175(gpio_set_level(LCD_RESET,1));
    delay_ms(200);
    CHECK175(command(0x11,NULL,0));  /* SLPOUT */
    delay_ms(120);
    CHECK175(value(0xfe,0));         /* user command set */
    CHECK175(value(0xc4,0x80));      /* QSPI */
    CHECK175(value(0x3a,0x55));      /* RGB565 */
    /* CO5300 vertical refresh signal, as in figOS board.c. A missing
     * signal must not prevent startup or an OTA boot health check. */
    if(CODOL_SYNC && value(0x35,0)==ESP_OK) panel175_refresh_init();
    CHECK175(value(0x53,0x20));
    CHECK175(value(0x63,0xff));
    CHECK175(value(0x51,0));         /* no visible GRAM until first full frame */
    CHECK175(command(0x29,NULL,0));  /* DISPON */
    CHECK175(value(0x58,0));
    delay_ms(10);
    CHECK175(command(0x20,NULL,0));  /* INVOFF */
    CHECK175(value(0x36,0));         /* RGB, rotation 0 */
    ready=true;
    return ESP_OK;
}

static esp_err_t address(uint8_t reg,unsigned first,unsigned count)
{
    unsigned last=first+count-1;
    const uint8_t bytes[]={first>>8,first&255,last>>8,last&255};
    return command(reg,bytes,sizeof bytes);
}

esp_err_t panel175_draw(const uint16_t *src,enum face_damage damage)
{
    if (!src) return ESP_ERR_INVALID_ARG;
    if (!ready) return ESP_ERR_INVALID_STATE;
    CHECK175(drain());
    if (!visible) damage=FACE_FULL;
    unsigned windows=scale175_count(damage);
    for (unsigned i=0; i<windows; ++i) {
        rect175_t r=scale175_rect(damage,i);
        uint16_t *buf=dma[i&1];
        /* While the LCD owns the previous stripe, prepare the next one.
         * Never change CASET/PASET while there is color data in flight. */
        scale175_pack(buf,src,map,r);
        CHECK175(drain());
        CHECK175(address(0x2a,r.x+X_OFFSET175,r.w));
        CHECK175(address(0x2b,r.y,r.h));
        CHECK175(esp_lcd_panel_io_tx_color(lcd,0x32002c00,buf,r.w*r.h*sizeof *buf));
        pending=true;
    }
    CHECK175(drain());
    if (!visible) {
        CHECK175(value(0x51,brightness));
        visible=true;
    }
    return ESP_OK;
}

esp_err_t panel175_sleep(void)
{
    if (!ready) return ESP_OK;
    panel175_wait_voice(false,0);
    CHECK175(drain());
    CHECK175(value(0x51,0));
    CHECK175(command(0x28,NULL,0)); /* DISPOFF */
    delay_ms(120);
    CHECK175(command(0x10,NULL,0)); /* SLPIN */
    delay_ms(120);
    ready=false;
    visible=false;
    return ESP_OK;
}

esp_err_t panel175_brightness(unsigned percent)
{
    if(percent<5 || percent>100) return ESP_ERR_INVALID_ARG;
    brightness=(uint8_t)((percent*255+50)/100);
    return visible ? value(0x51,brightness) : ESP_OK;
}
