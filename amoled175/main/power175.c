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
    BOOT_KEY=0, PWR_SENSE=3,
    LCD_RST=1, TP_RST=2, TP_IRQ=11, IMU_IRQ=21, I2C_SCL=14, I2C_SDA=15, PA_ENABLE=46,
    PMIC=0x34, STATUS1=0x00, STATUS2=0x01, IC_TYPE=0x03, AXP2101_ID=0x4a,
    COMMON_CFG=0x10, GAUGE_CTRL=0x18, PWRON_STATUS=0x20, PWROFF_EN=0x22, PON_LEVEL=0x27,
    BAT_DETECT=0x68, BAT_PERCENT=0xa4,
    LDO_ENABLE=0x90, ALDO1_VOL=0x92, ALDO1_3300MV=(3300-500)/100,
    TIMEOUT_MS=60, USB_PROBE_US=4000000
};
#define PIN(n) (UINT64_C(1) << (n))
#define CHECK(expr) do { esp_err_t err_=(expr); if(err_!=ESP_OK) return err_; } while(0)

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t axp;
static bool touch_wake, motion_wake, boot_wake, pwr_wake, arm_motion;
/* Only consumed after an explicit software restart, never on power-on. */
static RTC_NOINIT_ATTR volatile uint32_t pending;
#define PENDING_TOUCH UINT32_C(0x43544f55)

i2c_master_bus_handle_t power175_bus(void) { return bus; }
bool power175_woke_touch(void) { return touch_wake; }

bool power175_woke_motion(void) { return motion_wake; }
bool power175_woke_boot(void) { return boot_wake; }
bool power175_woke_pwr(void) { return pwr_wake; }
/* Key2 grounds the gate of T1 via R12. R9 then pulls SYS_OUT high.
 * The AXP_IRQ pin is NOT the CPU input on this board (schematic p.1). */
bool power175_pwr_down(void) { return gpio_get_level(PWR_SENSE)!=0; }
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

esp_err_t power175_shutdown(void) {
    if(!axp) return ESP_ERR_INVALID_STATE;
    uint8_t cfg;
    CHECK(read_byte(COMMON_CFG,&cfg));
    /* REG10[1:0] are self-clearing commands. Do not copy a restart request
     * or try to read this register back as power is being removed. */
    uint8_t command[]={COMMON_CFG,(cfg & 0xfc) | 0x01};
    return i2c_master_transmit(axp,command,sizeof command,TIMEOUT_MS);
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

/* Adapted from lcoutodemos/figOS components/figos/core/board.c
 * (board_battery and pmu_init, Apache-2.0). Keep VBUS independent, check
 * I2C failures and reject the forced-present state when detection is off. */
int power175_battery(bool *charging) {
    if(charging) *charging=false;
    uint8_t s1,s2,detect,gauge,pct;
    if(!axp || read_byte(STATUS1,&s1)!=ESP_OK || !(s1 & 0x08) ||
       read_byte(BAT_DETECT,&detect)!=ESP_OK || !(detect & 0x01) ||
       read_byte(GAUGE_CTRL,&gauge)!=ESP_OK || !(gauge & 0x08) ||
       read_byte(STATUS2,&s2)!=ESP_OK ||
       read_byte(BAT_PERCENT,&pct)!=ESP_OK || pct>100) return -1;
    if(charging) *charging=(s2 & 0x60)==0x20;
    return pct;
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
    uint64_t ext1=wake==ESP_SLEEP_WAKEUP_EXT1?esp_sleep_get_ext1_wakeup_status():0;
    touch_wake=(ext1 & PIN(TP_IRQ))!=0 ||
               (esp_reset_reason()==ESP_RST_SW && pending==PENDING_TOUCH);
    motion_wake=(ext1 & PIN(IMU_IRQ))!=0;
    boot_wake=(ext1 & PIN(BOOT_KEY))!=0;
    pwr_wake=wake==ESP_SLEEP_WAKEUP_EXT0;
    arm_motion=false;
    pending=0;
    CHECK(set_safe_outputs());
    CHECK(release_outputs());
    const gpio_config_t irq={
        .pin_bit_mask=PIN(TP_IRQ)|PIN(IMU_IRQ),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE
    };
    CHECK(gpio_config(&irq));
    /* GPIO0 and GPIO3 have external 10k bias resistors R7 and R9.
     * gpio_config also hands the RTC pads back to the digital GPIOs. */
    const gpio_config_t keys={
        .pin_bit_mask=PIN(BOOT_KEY)|PIN(PWR_SENSE),.mode=GPIO_MODE_INPUT
    };
    CHECK(gpio_config(&keys));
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
    if(esp_reset_reason()==ESP_RST_POWERON) {
        uint8_t source;
        CHECK(read_byte(PWRON_STATUS,&source));
        pwr_wake=(source & 1)!=0;
    }
    /* ALDO1 powers the ES7210 and must remain enabled for shared I2C.
     * Leave DCDC1 (ESP32 + panel), charger, temperature limits and all
     * unrelated regulators untouched. Skip writes on periodic USB checks. */
    CHECK(configure_bits(ALDO1_VOL,0x1f,ALDO1_3300MV));
    CHECK(configure_bits(LDO_ENABLE,0x01,0x01));
    if(esp_reset_reason()!=ESP_RST_DEEPSLEEP) {
        /* AXP2101 REG22[1:0] long press enabled, power off rather than
         * restart. REG27[3:2] OFFLEVEL = 4 seconds. Preserve ONLEVEL,
         * IRQ timing, thermal protection and all charge settings. These
         * registers survive ESP deep sleep, including the USB timer. */
        CHECK(configure_bits(PWROFF_EN,0x03,0x02));
        CHECK(configure_bits(PON_LEVEL,0x0c,0x00));
        /* Restore only the fuel gauge if earlier firmware disabled it.
         * Preserve the watchdog and charger. A failed gauge is optional. */
        (void)configure_bits(GAUGE_CTRL,0x08,0x08);
    }
    return ESP_OK;
}

esp_err_t power175_sleep(void) {
    if(!axp) return ESP_ERR_INVALID_STATE;
    /* TP_INT is an active-low pulse. */
    CHECK(rtc_gpio_pulldown_dis(TP_IRQ));
    CHECK(rtc_gpio_pullup_en(TP_IRQ));
    uint64_t mask=PIN(TP_IRQ);
    /* S3 TRM table 7.1-1 and section 8.1: deep-sleep wake is a core
     * reset, not a chip reset. GPIO0/GPIO3 straps are not re-sampled.
     * EXT1 is shared active-low, so SYS_OUT uses the active-high EXT0.
     * Never arm a held key into a repeated wake loop. */
    if(gpio_get_level(BOOT_KEY)) mask|=PIN(BOOT_KEY);
    if(!power175_pwr_down()) CHECK(esp_sleep_enable_ext0_wakeup(PWR_SENSE,1));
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
