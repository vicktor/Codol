/* Waveshare ESP32-S3-Touch-AMOLED-1.75C (33691/33692).
 * Register definitions and VBUS logic checked against Waveshare's
 * examples/esp-idf/01_AXP2101/main/{axp2101_registers.h,port_axp2101.cpp}
 * at 82f19733b9480e1c5f4fd843e996497605f286be.
 */
#include <stdbool.h>
#include <stdint.h>
#ifndef POWER175_HOST_TEST
#include "power175.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_attr.h"
#include "esp_sleep.h"
#include "esp_system.h"
#endif

enum {
    LCD_RST=1, TP_RST=2, TP_IRQ=11, IMU_IRQ=21, I2C_SCL=14, I2C_SDA=15, PA_ENABLE=46,
    PMIC=0x34, STATUS1=0x00, STATUS2=0x01, IC_TYPE=0x03, AXP2101_ID=0x4a,
    LDO_ENABLE=0x90, ALDO1_VOL=0x92, ALDO1_3300MV=(3300-500)/100,
    TIMEOUT_MS=60, USB_PROBE_US=4000000
};
#define PIN(n) (UINT64_C(1) << (n))
#define CHECK(expr) do { esp_err_t err_=(expr); if(err_!=ESP_OK) return err_; } while(0)

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t axp;
static bool touch_wake, motion_wake, arm_motion;
/* Only consumed after an explicit software restart, never on power-on. */
static RTC_NOINIT_ATTR volatile uint32_t pending;
#define PENDING_TOUCH UINT32_C(0x43544f55)

i2c_master_bus_handle_t power175_bus(void) { return bus; }
bool power175_woke_touch(void) { return touch_wake; }

bool power175_woke_motion(void) { return motion_wake; }
void power175_arm_motion(bool enabled) { arm_motion=enabled; }

static esp_err_t read_byte(uint8_t reg,uint8_t *value) {
    return i2c_master_transmit_receive(axp,&reg,1,value,1,TIMEOUT_MS);
}

static esp_err_t configure_bits(uint8_t reg,uint8_t mask,uint8_t bits) {
    uint8_t before=0,after=0;
    CHECK(read_byte(reg,&before));
    uint8_t packet[]={reg,(before & ~mask) | bits};
    if(packet[1]==before) return ESP_OK;
    CHECK(i2c_master_transmit(axp,packet,sizeof packet,TIMEOUT_MS));
    CHECK(read_byte(reg,&after));
    return (after & mask)==bits ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t power175_usb(bool *connected) {
    if(!connected) return ESP_ERR_INVALID_ARG;
    if(!axp) return ESP_ERR_INVALID_STATE;
    uint8_t s1=0,s2=0;
    CHECK(read_byte(STATUS1,&s1));
    CHECK(read_byte(STATUS2,&s2));
    /* VBUS good AND used by the power path. Charge state is independent. */
    *connected=(s1 & 0x20)!=0 && (s2 & 0x08)==0;
    return ESP_OK;
}

static esp_err_t set_safe_outputs(void) {
    /* Preload the latches before enabling outputs or releasing sleep holds.
     * Keep the display asleep and the touch controller scanning on timer boots. */
    CHECK(gpio_set_level(LCD_RST,1));
    CHECK(gpio_set_level(TP_RST,1));
    CHECK(gpio_set_level(PA_ENABLE,0));
    const gpio_config_t outputs={
        .pin_bit_mask=PIN(LCD_RST)|PIN(TP_RST)|PIN(PA_ENABLE),
        .mode=GPIO_MODE_OUTPUT
    };
    return gpio_config(&outputs);
}

static esp_err_t release_outputs(void) {
    gpio_deep_sleep_hold_dis();
    esp_err_t panel=gpio_hold_dis(LCD_RST);
    esp_err_t touch=gpio_hold_dis(TP_RST);
    esp_err_t amp=gpio_hold_dis(PA_ENABLE);
    return panel!=ESP_OK ? panel : touch!=ESP_OK ? touch : amp;
}

esp_err_t power175_init(void) {
    if(bus) return ESP_ERR_INVALID_STATE;
    esp_sleep_wakeup_cause_t wake=esp_sleep_get_wakeup_cause();
    touch_wake=(wake==ESP_SLEEP_WAKEUP_EXT1 &&
               (esp_sleep_get_ext1_wakeup_status() & PIN(TP_IRQ))!=0) ||
               (esp_reset_reason()==ESP_RST_SW && pending==PENDING_TOUCH);
    motion_wake=wake==ESP_SLEEP_WAKEUP_EXT1 &&
                (esp_sleep_get_ext1_wakeup_status() & PIN(IMU_IRQ))!=0;
    arm_motion=false;
    pending=0;
    CHECK(set_safe_outputs());
    CHECK(release_outputs());
    const gpio_config_t irq={
        .pin_bit_mask=PIN(TP_IRQ)|PIN(IMU_IRQ),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE
    };
    CHECK(gpio_config(&irq));
    if(wake==ESP_SLEEP_WAKEUP_TIMER && !gpio_get_level(TP_IRQ)) touch_wake=true;

    const i2c_master_bus_config_t cfg={
        .i2c_port=I2C_NUM_0,.sda_io_num=I2C_SDA,.scl_io_num=I2C_SCL,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,
        .flags.enable_internal_pullup=true
    };
    CHECK(i2c_new_master_bus(&cfg,&bus));
    const i2c_device_config_t dev={
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=PMIC,.scl_speed_hz=400000
    };
    CHECK(i2c_master_bus_add_device(bus,&dev,&axp));
    uint8_t id=0;
    CHECK(read_byte(IC_TYPE,&id));
    if(id!=AXP2101_ID) return ESP_ERR_NOT_SUPPORTED;
    /* ALDO1 powers the ES7210 and must remain enabled for shared I2C.
     * Leave DCDC1 (ESP32 + panel), charger, temperature limits and all
     * unrelated regulators untouched. Skip writes on periodic USB checks. */
    CHECK(configure_bits(ALDO1_VOL,0x1f,ALDO1_3300MV));
    return configure_bits(LDO_ENABLE,0x01,0x01);
}

esp_err_t power175_sleep(void) {
    if(!axp) return ESP_ERR_INVALID_STATE;
    /* TP_INT is an active-low pulse. The boot strapping pin GPIO0 is not a
     * wake key. No AXP IRQ is routed to an ESP GPIO on this board. */
    CHECK(rtc_gpio_pulldown_dis(TP_IRQ));
    CHECK(rtc_gpio_pullup_en(TP_IRQ));
    uint64_t mask=PIN(TP_IRQ);
    /* QMI_INT1 is GPIO21 on the 1.75C schematic. Never arm an already
     * asserted interrupt. The USB timer also checks latched motion. */
    if(arm_motion && gpio_get_level(IMU_IRQ)) {
        CHECK(rtc_gpio_pulldown_dis(IMU_IRQ));
        CHECK(rtc_gpio_pullup_en(IMU_IRQ));
        mask|=PIN(IMU_IRQ);
    }
    CHECK(esp_sleep_enable_ext1_wakeup_io(mask,ESP_EXT1_WAKEUP_ANY_LOW));
    CHECK(esp_sleep_enable_timer_wakeup(USB_PROBE_US));
    CHECK(set_safe_outputs());
    bool touch=!gpio_get_level(TP_IRQ);
    bool usb=false;
    CHECK(power175_usb(&usb));
    esp_err_t rc=gpio_hold_en(LCD_RST);
    if(rc==ESP_OK) rc=gpio_hold_en(TP_RST);
    if(rc==ESP_OK) rc=gpio_hold_en(PA_ENABLE);
    if(rc==ESP_OK) {
        gpio_deep_sleep_hold_en();
        if(touch || !gpio_get_level(TP_IRQ)) pending=PENDING_TOUCH;
        if(!usb && !pending) esp_deep_sleep_start();
    }
    /* The caller can restart the peripheral stack after an interrupted entry. */
    esp_err_t released=release_outputs();
    return rc!=ESP_OK ? rc : released;
}
