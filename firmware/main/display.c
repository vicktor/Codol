/* Còdol A2. Hardware map in A2/KiCad/Conexiones.csv.
 * Lab profile only. Confirm the panel's voltage and OTP table before enabling.
 */
#include "sdkconfig.h"
#include "display.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "driver/ledc.h"
#endif

enum { CS=1, CK=2, DIN=4, RESET_LCD=8, RESET_TP=16, AMP=32, POWER=64, IRQ_TP=128 };
static const char *TAG="panel";
static void *scanout;
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t expander;
static uint8_t out;
static const int pins[]={10,11,12,13,14,21,47,48,45,38,39,40,41,42,44,43,9,3,8,18};
#define TRY(action) ESP_RETURN_ON_ERROR((action),TAG,"fallo de bus o panel")
static esp_err_t low(void) {
    uint64_t mask=0;
    for(size_t i=0;i<sizeof(pins)/sizeof(pins[0]);i++) {
        TRY(gpio_reset_pin(pins[i]));
        TRY(gpio_set_level(pins[i],0));
        mask|=1ULL<<pins[i];
    }
    const gpio_config_t c={.pin_bit_mask=mask,.mode=GPIO_MODE_OUTPUT};
    return gpio_config(&c);
}
static esp_err_t write_reg(uint8_t reg,uint8_t value) {
    const uint8_t bytes[]={reg,value};
    return i2c_master_transmit(expander,bytes,sizeof bytes,50);
}
static esp_err_t latch(uint8_t value) {
    TRY(write_reg(1,value));
    out=value;
    return ESP_OK;
}
static esp_err_t dev(unsigned addr,i2c_master_dev_handle_t *handle) {
    const i2c_device_config_t cfg={
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=addr,.scl_speed_hz=400000
    };
    return i2c_master_bus_add_device(bus,&cfg,handle);
}
esp_err_t codol_amp_enable(bool enabled) {
    if(!expander) return ESP_ERR_INVALID_STATE;
    return latch(enabled?out|AMP:out&~AMP);
}
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
static i2c_master_dev_handle_t touch_dev;
static esp_lcd_panel_handle_t lcd;
static bool lit;
static esp_err_t brightness(unsigned duty) {
    TRY(ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,duty));
    TRY(ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0));
    lit=duty!=0;
    return ESP_OK;
}
static esp_err_t backlight_init(void) {
    const ledc_timer_config_t timer={.speed_mode=LEDC_LOW_SPEED_MODE,.timer_num=LEDC_TIMER_0,
        .duty_resolution=LEDC_TIMER_10_BIT,.freq_hz=20000,.clk_cfg=LEDC_AUTO_CLK};
    const ledc_channel_config_t ch={.gpio_num=17,.speed_mode=LEDC_LOW_SPEED_MODE,
        .channel=LEDC_CHANNEL_0,.timer_sel=LEDC_TIMER_0,.duty=0};
    TRY(ledc_timer_config(&timer));
    return ledc_channel_config(&ch);
}
/* SPI mode 0, ninth bit first, SDI latched on the rising edge. */
static esp_err_t word9(unsigned bits) {
    uint8_t base=out&~(CS|CK|DIN);
    TRY(latch(base));
    for(unsigned m=256;m;m>>=1) {
        uint8_t v=base|((bits&m)?DIN:0);
        TRY(latch(v));
        TRY(latch(v|CK));
    }
    TRY(latch(base));
    return latch(base|CS);
}
static esp_err_t command(uint8_t cmd,const uint8_t *args,unsigned n) {
    TRY(word9(cmd));
    for(unsigned i=0;i<n;++i) TRY(word9(256|args[i]));
    return ESP_OK;
}
static esp_err_t init_st7701(void) {
    /* No panel-specific voltages or gamma writes. Assumes populated factory OTP. */
    const uint8_t bank0[]={0x77,1,0,0,0x10}, lines[]={0x3b,0};
    const uint8_t normal[]={0x77,1,0,0,0}, format=0x66;
    TRY(command(0xff,bank0,sizeof bank0));
    TRY(command(0xc0,lines,sizeof lines));
    TRY(command(0xff,normal,sizeof normal));
    TRY(command(0x3a,&format,1));
    TRY(command(0x11,NULL,0));
    vTaskDelay(pdMS_TO_TICKS(130));
    TRY(command(0x29,NULL,0));
    vTaskDelay(pdMS_TO_TICKS(25));
    return ESP_OK;
}
static esp_err_t start_panel(void) {
    TRY(latch((out&AMP)|POWER));
    vTaskDelay(pdMS_TO_TICKS(20));
    TRY(latch(out|CS|RESET_LCD|RESET_TP));
    vTaskDelay(pdMS_TO_TICKS(130));
    esp_lcd_rgb_panel_config_t cfg={
        .clk_src=LCD_CLK_SRC_DEFAULT,.data_width=16,.bits_per_pixel=16,
        .hsync_gpio_num=9,.vsync_gpio_num=3,.de_gpio_num=8,.pclk_gpio_num=18,
        .disp_gpio_num=-1,.flags.fb_in_psram=1,
        .timings={.pclk_hz=16000000,.h_res=480,.v_res=480,
            .hsync_pulse_width=10,.hsync_back_porch=20,.hsync_front_porch=10,
            .vsync_pulse_width=2,.vsync_back_porch=12,.vsync_front_porch=2,
            .flags.pclk_active_neg=1}
    };
    for(int i=0;i<16;++i) cfg.data_gpio_nums[i]=pins[i];
    TRY(esp_lcd_new_rgb_panel(&cfg,&lcd));
    /* IDF 5.4.2 reconoce su propio búfer en draw_bitmap y sincroniza
     * la caché sin copiar el cuadro. El último argumento termina la lista. */
    TRY(esp_lcd_rgb_panel_get_frame_buffer(lcd,1,&scanout,(void **)NULL));
    TRY(esp_lcd_panel_reset(lcd));
    TRY(esp_lcd_panel_init(lcd));
    return init_st7701();
}
static esp_err_t stop_panel(bool orderly) {
    scanout=NULL;
    TRY(brightness(0));
    if(orderly&&lcd) {
        TRY(command(0x28,NULL,0));
        vTaskDelay(pdMS_TO_TICKS(30));
        TRY(command(0x10,NULL,0));
        vTaskDelay(pdMS_TO_TICKS(130));
    }
    if(lcd) { TRY(esp_lcd_panel_del(lcd)); lcd=NULL; }
    TRY(low());
    TRY(latch(out&(AMP|POWER)));
    vTaskDelay(pdMS_TO_TICKS(10));
    return latch(out&AMP);
}
#endif
esp_err_t codol_display_init(void) {
    TRY(gpio_set_level(GPIO_NUM_17,0));
    TRY(gpio_set_direction(GPIO_NUM_17,GPIO_MODE_OUTPUT));
    TRY(low());
    const i2c_master_bus_config_t cfg={.i2c_port=I2C_NUM_0,.sda_io_num=GPIO_NUM_2,
        .scl_io_num=GPIO_NUM_1,.clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7};
    TRY(i2c_new_master_bus(&cfg,&bus));
    TRY(dev(0x20,&expander));
    /* R11 enables VLCD at boot. Assert both resets before switching it off. */
    TRY(latch(POWER));
    TRY(write_reg(3,IRQ_TP));
    vTaskDelay(pdMS_TO_TICKS(10));
    TRY(latch(0));
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    TRY(dev(0x38,&touch_dev));
    TRY(backlight_init());
#endif
    return ESP_OK;
}
esp_err_t codol_display_power(bool enabled) {
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    if(!enabled) return stop_panel(true);
    if(lcd) return ESP_OK;
    esp_err_t err=start_panel();
    if(err!=ESP_OK) (void)stop_panel(false);
    return err;
#else
    return enabled?ESP_ERR_NOT_SUPPORTED:ESP_OK;
#endif
}
uint16_t *codol_display_buffer(void) { return scanout; }
esp_err_t codol_display_draw(const uint16_t *pixels) {
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    if(!lcd||!pixels) return ESP_ERR_INVALID_STATE;
    TRY(esp_lcd_panel_draw_bitmap(lcd,0,0,480,480,pixels));
    if(!lit) { vTaskDelay(pdMS_TO_TICKS(25)); TRY(brightness(160)); }
    return ESP_OK;
#else
    (void)pixels;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
bool codol_touch(uint16_t *x,uint16_t *y) {
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    if(!lcd||!x||!y) return false;
    uint8_t reg=2,buf[5];
    if(i2c_master_transmit_receive(touch_dev,&reg,1,buf,sizeof buf,25)!=ESP_OK) return false;
    if(!(buf[0]&15)||(buf[1]>>6)==1) return false;
    *x=((buf[1]&15)<<8)|buf[2]; *y=((buf[3]&15)<<8)|buf[4];
    return *x<480 && *y<480;
#else
    (void)x; (void)y;
    return false;
#endif
}
