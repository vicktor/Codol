#include <string.h>
#include "box.h"
#include "panel.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG="box";
#define TRY(x) ESP_RETURN_ON_ERROR((x),TAG,#x)
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t touch;
static esp_lcd_panel_io_handle_t lcd;
static uint16_t *dma;
static SemaphoreHandle_t sent;
enum { BYTES=SIDE*LINES*2, TOUCH_RST=1, LCD_RST=2 };
i2c_master_bus_handle_t box_bus(void) { return bus; }

static esp_err_t attach(uint8_t addr,i2c_master_dev_handle_t *dev) {
    i2c_device_config_t cfg={.device_address=addr,.scl_speed_hz=400000};
    return i2c_master_bus_add_device(bus,&cfg,dev);
}
static esp_err_t reg_write(i2c_master_dev_handle_t d,uint8_t reg,uint8_t value) {
    uint8_t packet[]={reg,value};
    return i2c_master_transmit(d,packet,sizeof packet,60);
}
static esp_err_t reg_read(i2c_master_dev_handle_t d,uint8_t reg,uint8_t *value) {
    return i2c_master_transmit_receive(d,&reg,1,value,1,60);
}
esp_err_t box_touch(bool *active) {
    uint8_t n=0;
    TRY(reg_read(touch,0x02,&n));
    *active=(n&0x0f)==1;
    return ESP_OK;
}
static bool tx_done(esp_lcd_panel_io_handle_t io,esp_lcd_panel_io_event_data_t *evt,void *arg) {
    (void)io; (void)evt;
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)arg,&wake);
    return wake==pdTRUE;
}
static esp_err_t cmd(uint8_t reg,const uint8_t *data,size_t length) {
    return esp_lcd_panel_io_tx_param(lcd,0x02000000|((int)reg<<8),data,length);
}
static esp_err_t start_panel(void) {
    spi_bus_config_t spi={
        .sclk_io_num=40,.data0_io_num=46,.data1_io_num=45,.data2_io_num=42,.data3_io_num=41,
        .data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,
        .max_transfer_sz=BYTES
    };
    TRY(spi_bus_initialize(SPI2_HOST,&spi,SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t cfg={
        .cs_gpio_num=21,.dc_gpio_num=-1,.pclk_hz=3000000,.spi_mode=0,
        .trans_queue_depth=2,.lcd_cmd_bits=32,.lcd_param_bits=8,.flags.quad_mode=true
    };
    esp_lcd_spi_bus_handle_t host=(esp_lcd_spi_bus_handle_t)SPI2_HOST;
    TRY(esp_lcd_new_panel_io_spi(host,&cfg,&lcd));
    uint8_t id[4]={0};
    TRY(esp_lcd_panel_io_rx_param(lcd,0x0b000400,id,sizeof id));
    ESP_LOGI(TAG,"ST77916 %02x %02x %02x %02x",id[0],id[1],id[2],id[3]);
    TRY(esp_lcd_panel_io_del(lcd));
    lcd=NULL;
    size_t left;
    const uint8_t *record=panel_lookup(id,&left);
    if(!record) {
        ESP_LOGE(TAG,"Panel desconocido. Comprobar referencia antes de inicializar");
        return ESP_ERR_NOT_SUPPORTED;
    }
    sent=xSemaphoreCreateBinary();
    dma=heap_caps_malloc(BYTES,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    if(!sent||!dma) return ESP_ERR_NO_MEM;
    cfg.pclk_hz=40000000;
    cfg.on_color_trans_done=tx_done;
    cfg.user_ctx=sent;
    TRY(esp_lcd_new_panel_io_spi(host,&cfg,&lcd));
    TRY(cmd(0x01,NULL,0));
    vTaskDelay(pdMS_TO_TICKS(160));
    TRY(cmd(0x36,(uint8_t[]){0},1));
    TRY(cmd(0x3a,(uint8_t[]){0x55},1));
    while(left) {
        if(left<3||left<3u+record[1]) return ESP_ERR_INVALID_SIZE;
        size_t bytes=record[1];
        TRY(cmd(record[0],bytes?record+3:NULL,bytes));
        if(record[2]) vTaskDelay(pdMS_TO_TICKS(record[2]));
        left-=bytes+3;
        record+=bytes+3;
    }
    return ESP_OK;
}
esp_err_t box_init(void) {
    /* Keep amplifier and backlight silent/dark until explicitly enabled. */
    gpio_config_t outputs={.pin_bit_mask=(1ULL<<15)|(1ULL<<5),.mode=GPIO_MODE_OUTPUT};
    TRY(gpio_set_level(15,0));
    TRY(gpio_set_level(5,0));
    TRY(gpio_config(&outputs));
    i2c_master_bus_config_t cfg={
        .i2c_port=I2C_NUM_0,.sda_io_num=11,.scl_io_num=10,.clk_source=I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt=7,.flags.enable_internal_pullup=true
    };
    TRY(i2c_new_master_bus(&cfg,&bus));
    i2c_master_dev_handle_t io;
    TRY(attach(0x20,&io));
    uint8_t pins,dir,reset=TOUCH_RST|LCD_RST;
    TRY(reg_read(io,1,&pins));
    TRY(reg_read(io,3,&dir));
    TRY(reg_write(io,1,pins&~reset));
    TRY(reg_write(io,3,dir&~reset));
    vTaskDelay(pdMS_TO_TICKS(20));
    TRY(reg_write(io,1,pins|reset));
    vTaskDelay(pdMS_TO_TICKS(120));
    TRY(attach(0x15,&touch));
    TRY(reg_write(touch,0xfe,1)); /* CST816, disable automatic sleep. */
    uint8_t chip;
    TRY(reg_read(touch,0xa7,&chip));
    ESP_LOGI(TAG,"Táctil 0x15, ID %02x",chip);
    ledc_timer_config_t timer={.speed_mode=LEDC_LOW_SPEED_MODE,.timer_num=LEDC_TIMER_0,
        .duty_resolution=LEDC_TIMER_10_BIT,.freq_hz=5000,.clk_cfg=LEDC_AUTO_CLK};
    ledc_channel_config_t light={.gpio_num=5,.speed_mode=LEDC_LOW_SPEED_MODE,
        .channel=LEDC_CHANNEL_0,.timer_sel=LEDC_TIMER_0,.duty=0};
    TRY(ledc_timer_config(&timer));
    TRY(ledc_channel_config(&light));
    return start_panel();
}
esp_err_t box_draw(const uint16_t *src,bool resting,bool halo_only) {
    static int light=-1;
    halo_only=halo_only && !resting && light>=0;
    unsigned count=halo_only?HALO_WINDOWS:FULL_WINDOWS;
    for(unsigned i=0;i<count;++i) {
        panel_window_t r=panel_window(i,halo_only);
        panel_pack(dma,src,r);
        unsigned right=r.x+r.w-1,bottom=r.y+r.h-1;
        uint8_t cols[]={r.x>>8,r.x&255,right>>8,right&255};
        uint8_t rows[]={r.y>>8,r.y&255,bottom>>8,bottom&255};
        TRY(cmd(0x2a,cols,sizeof cols));
        TRY(cmd(0x2b,rows,sizeof rows));
        TRY(esp_lcd_panel_io_tx_color(lcd,0x32002c00,dma,r.w*r.h*sizeof *dma));
        if(!xSemaphoreTake(sent,pdMS_TO_TICKS(250))) return ESP_ERR_TIMEOUT;
    }
    int duty=resting?115:720;
    if(light!=duty) {
        TRY(ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,duty));
        TRY(ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0));
        light=duty;
    }
    return ESP_OK;
}
