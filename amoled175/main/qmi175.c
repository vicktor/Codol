/* QST QMI8658C rev 0.6 §§5.8, 9.3–9.6, and QMI8658A rev D §§5.10, 12.
 * Board orientation follows Waveshare's 04_Immersive_block example.
 * https://files.waveshare.com/wiki/common/QMI8658C.pdf
 */
#include <stdint.h>
#include <stddef.h>
#include "qmi175.h"
#ifndef QMI175_HOST_TEST
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

enum {
    QMI_ADDR=0x6b, WHO_AM_I=0x00, QMI_ID=0x05,
    CTRL1=0x02, CTRL2=0x03, CTRL5=0x06, CTRL7=0x08, CTRL9=0x0a,
    CAL1_L=0x0b, CAL1_H=0x0c, STATUS_INT=0x2d, STATUS1=0x2f, AX_L=0x35,
    AUTO_INCREMENT_LE=0x40, ACCEL_ONLY=0x01,
    RANGE_8G=0x20, ACTIVE_ODR=RANGE_8G|0x0c, WOM_ODR=RANGE_8G|0x0e,
    WRITE_WOM=0x08, CMD_DONE=0x80, LEGACY_DONE=0x01, WOM_EVENT=0x04,
    WOM_THRESHOLD_MG=150, WOM_BLANK_SAMPLES=3, INT1_IDLE_HIGH=0x80, INT1_EN=0x08,
    TIMEOUT_MS=20, CMD_TRIES=40
};
#define CHECK(expr) do { esp_err_t err_=(expr); if(err_!=ESP_OK) return err_; } while(0)

static i2c_master_dev_handle_t imu;
static bool streaming;

static esp_err_t read_reg(uint8_t reg,uint8_t *v) {
    return i2c_master_transmit_receive(imu,&reg,1,v,1,TIMEOUT_MS);
}

static esp_err_t write_reg(uint8_t reg,uint8_t v) {
    const uint8_t packet[]={reg,v};
    return i2c_master_transmit(imu,packet,sizeof packet,TIMEOUT_MS);
}

esp_err_t qmi175_init(i2c_master_bus_handle_t bus) {
    if(!bus) return ESP_ERR_INVALID_ARG;
    if(imu) return ESP_ERR_INVALID_STATE;
    const i2c_device_config_t cfg={
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=QMI_ADDR,.scl_speed_hz=400000
    };
    CHECK(i2c_master_bus_add_device(bus,&cfg,&imu));
    uint8_t id=0;
    esp_err_t err=read_reg(WHO_AM_I,&id);
    if(err==ESP_OK && id==QMI_ID) return ESP_OK;
    i2c_master_bus_rm_device(imu);
    imu=NULL;
    return err==ESP_OK ? ESP_ERR_NOT_SUPPORTED : err;
}

/* Newer silicon needs an explicit ACK; the original C clears CmdDone on
 * reading STATUS1. The handshake uses I2C only. */
static esp_err_t acknowledge(void) {
    CHECK(write_reg(CTRL9,0));
    for(int i=0;i<CMD_TRIES;++i) {
        uint8_t s;
        CHECK(read_reg(STATUS_INT,&s));
        if(!(s & CMD_DONE)) return ESP_OK;
        vTaskDelay(1);
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t set_wom(uint8_t threshold) {
    /* Called only while sampling is disabled. Clear any interrupted command
     * from a previous boot before waiting for this one's completion. */
    uint8_t s;
    CHECK(read_reg(STATUS_INT,&s));
    if(s & CMD_DONE) CHECK(acknowledge());
    CHECK(read_reg(STATUS1,&s));
    CHECK(write_reg(CAL1_L,threshold));
    CHECK(write_reg(CAL1_H,INT1_IDLE_HIGH|WOM_BLANK_SAMPLES));
    CHECK(write_reg(CTRL9,WRITE_WOM));
    for(int i=0;i<CMD_TRIES;++i) {
        CHECK(read_reg(STATUS_INT,&s));
        if(s & CMD_DONE) {
            CHECK(acknowledge());
            /* A needs its output driver enabled. On C the bit is reserved
             * and the WoM command drives INT1 directly. */
            return threshold ? write_reg(CTRL1,AUTO_INCREMENT_LE|INT1_EN) : ESP_OK;
        }
        CHECK(read_reg(STATUS1,&s));
        if(s & LEGACY_DONE) return ESP_OK;
        vTaskDelay(1);
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t stop_sampling(void) {
    if(!imu) return ESP_ERR_INVALID_STATE;
    streaming=false;
    uint8_t enabled,profile;
    CHECK(read_reg(CTRL7,&enabled));
    CHECK(write_reg(CTRL7,0));
    CHECK(read_reg(CTRL2,&profile));
    /* QST §7: allow up to two periods (t6) before changing settings.
     * Only the two streaming profiles need this delay, never a timer
     * probe or startup with both sensors already off. */
    if(enabled & ACCEL_ONLY) {
        int stop_ms=profile==WOM_ODR ? 182 : 16;
        vTaskDelay(pdMS_TO_TICKS(stop_ms)+1);
    }
    CHECK(write_reg(CTRL1,AUTO_INCREMENT_LE));
    /* Only the WoM profile uses this rate. Check the chip, not a RAM flag
     * lost during deep sleep. Normal startup need not issue any commands. */
    return profile==WOM_ODR ? set_wom(0) : ESP_OK;
}

esp_err_t qmi175_active(void) {
    CHECK(stop_sampling());
    CHECK(write_reg(CTRL2,ACTIVE_ODR));
    CHECK(write_reg(CTRL5,0));
    CHECK(write_reg(CTRL7,ACCEL_ONLY));
    /* Turn-on time includes three sampling periods. */
    vTaskDelay(pdMS_TO_TICKS(30)+1);
    streaming=true;
    return ESP_OK;
}

static int mg(const uint8_t *p) {
    int raw=(int)p[0]+((int)p[1]<<8);
    if(raw>=32768) raw-=65536;
    return (raw*1000+(raw>=0 ? 2048 : -2048))/4096;
}

esp_err_t qmi175_read(int *x,int *y,int *z) {
    if(!x || !y || !z) return ESP_ERR_INVALID_ARG;
    if(!imu || !streaming) return ESP_ERR_INVALID_STATE;
    const uint8_t start=AX_L;
    uint8_t data[6];
    CHECK(i2c_master_transmit_receive(imu,&start,1,data,sizeof data,TIMEOUT_MS));
    *x=mg(data+2);
    *y=mg(data);
    *z=mg(data+4);
    return ESP_OK;
}

esp_err_t qmi175_arm(void) {
    CHECK(stop_sampling());
    CHECK(write_reg(CTRL2,WOM_ODR)); /* 11 Hz low power */
    CHECK(set_wom(WOM_THRESHOLD_MG));
    return write_reg(CTRL7,ACCEL_ONLY);
}

esp_err_t qmi175_pending(bool *moved) {
    if(!moved) return ESP_ERR_INVALID_ARG;
    *moved=false;
    if(!imu) return ESP_ERR_INVALID_STATE;
    uint8_t profile,enabled,status;
    CHECK(read_reg(CTRL2,&profile));
    CHECK(read_reg(CTRL7,&enabled));
    if(profile!=WOM_ODR || enabled!=ACCEL_ONLY) return ESP_ERR_INVALID_STATE;
    /* INT toggles on subsequent events. STATUS1.WoM stays set until read. */
    CHECK(read_reg(STATUS1,&status));
    *moved=(status & WOM_EVENT)!=0;
    return ESP_OK;
}

esp_err_t qmi175_off(void) {
    CHECK(stop_sampling());
    /* Low-power standby (CTRL7=0, CTRL2.aODR=11xx). */
    return write_reg(CTRL2,RANGE_8G|0x0f);
}

#ifndef QMI175_HOST_TEST
/* Only requested in the USB diagnostics. Restore the normal accelerometer
 * setup on every exit. QMI8658C CTRL3 ±512 dps, 125 Hz, 64 LSB/dps. */
esp_err_t qmi175_gyro_test(int16_t *x,int16_t *y,int16_t *z) {
    if(!imu || !streaming) return ESP_ERR_INVALID_STATE;
    uint8_t cmd=0x3b, buf[6],old=0;
    CHECK(read_reg(4,&old));
    CHECK(write_reg(CTRL7,0));
    esp_err_t e=write_reg(CTRL2,RANGE_8G|6);
    if(e==ESP_OK) e=write_reg(4,0x56);
    if(e==ESP_OK) e=write_reg(CTRL7,3);
    if(e==ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(160));
        e=i2c_master_transmit_receive(imu,&cmd,1,buf,6,TIMEOUT_MS);
    }
    esp_err_t restore=write_reg(CTRL7,0);
    if(write_reg(4,old)!=ESP_OK || write_reg(CTRL2,ACTIVE_ODR)!=ESP_OK) restore=ESP_FAIL;
    if(write_reg(CTRL7,ACCEL_ONLY)!=ESP_OK || restore!=ESP_OK) {
        (void)qmi175_off();
        return ESP_FAIL;
    }
    vTaskDelay(pdMS_TO_TICKS(30));
    if(e==ESP_OK) {
        *x=(int16_t)(buf[0]+256*buf[1])/64;
        *y=(int16_t)(buf[2]+256*buf[3])/64;
        *z=(int16_t)(buf[4]+256*buf[5])/64;
    }
    return e;
}
#endif
