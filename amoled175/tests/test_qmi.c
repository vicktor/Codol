/* Host I2C model for the production driver. No ESP-IDF or board required. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define QMI175_HOST_TEST 1
#define pdMS_TO_TICKS(ms) (ms)
typedef int esp_err_t;
typedef void *i2c_master_bus_handle_t, *i2c_master_dev_handle_t;
typedef struct { int dev_addr_length,device_address,scl_speed_hz; } i2c_device_config_t;
enum { ESP_OK, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_ARG, ESP_ERR_NOT_SUPPORTED,
       ESP_ERR_TIMEOUT, I2C_ADDR_BIT_LEN_7 };
static uint8_t regs[256];
static bool attached,legacy,stuck_command,stuck_ack,armed,int1;
static int ticks,writes,acks,fail_read=-1,fail_write=-1;

static void vTaskDelay(int n) { ticks+=n; }
static int i2c_master_bus_add_device(void *bus,const i2c_device_config_t *cfg,void **out) {
    assert(!attached && bus==&ticks && cfg->device_address==0x6b);
    assert(cfg->dev_addr_length==I2C_ADDR_BIT_LEN_7 && cfg->scl_speed_hz==400000);
    *out=regs;
    attached=true;
    return ESP_OK;
}
static int i2c_master_bus_rm_device(void *d) {
    assert(attached && d==regs);
    attached=false;
    return ESP_OK;
}
static int i2c_master_transmit_receive(void *d,const uint8_t *r,int n,uint8_t *v,int m,int ms) {
    assert(attached && d==regs && n==1 && ms>0);
    if(*r==fail_read) return ESP_ERR_TIMEOUT;
    if(*r==0x35) {
        assert(m==6 && regs[2]==0x40 && regs[3]==0x2c && regs[8]==1);
    } else assert(m==1);
    memcpy(v,regs+*r,m);
    if(*r==0x2f) {
        regs[*r]=0; /* read clears WoM and legacy command done */
        int1=true;
    }
    return ESP_OK;
}
static int i2c_master_transmit(void *d,const uint8_t *p,int n,int ms) {
    assert(attached && d==regs && n==2 && ms>0);
    const int r=p[0],value=p[1];
    if(r==fail_write) return ESP_ERR_TIMEOUT;
    assert(r==2 || r==3 || r==6 || r==8 || r==10 || r==11 || r==12);
    if(r==8) assert(value==0 || value==1); /* never start gyro */
    else assert(regs[8]==0);
    if(r==2 && legacy) assert(value==0x40);
    if(r==10 && value==8) {
        assert(regs[3]==0x2e && regs[12]==0x83);
        assert(regs[11]==0 || regs[11]==150);
        if(!stuck_command) {
            armed=regs[11]!=0;
            int1=true;
            if(legacy) regs[0x2f]=1;
            else regs[0x2d]=0x80;
        }
    } else if(r==10) {
        assert(!legacy && value==0 && (regs[0x2d] & 0x80));
        ++acks;
        if(!stuck_ack) regs[0x2d]=0;
    }
    ++writes;
    regs[r]=value;
    return ESP_OK;
}

#include "../main/qmi175.c"

/* ESP deep sleep discards driver RAM but leaves sensor rails on. */
static void reboot(void) {
    attached=false;
    imu=NULL;
    streaming=false;
}
static void movement(void) {
    assert(armed && regs[8]==1 && regs[2]==(legacy ? 0x40 : 0x48));
    int1=!int1;
    regs[0x2f]|=4;
}
static void exercise(bool old_chip) {
    reboot();
    memset(regs,0,sizeof regs);
    legacy=old_chip;
    regs[0]=5;
    writes=acks=ticks=0;
    bool moved=true;
    int x,y,z;
    assert(qmi175_init(&ticks)==ESP_OK && !writes);
    assert(qmi175_init(&ticks)==ESP_ERR_INVALID_STATE);
    assert(qmi175_pending(&moved)==ESP_ERR_INVALID_STATE && !moved);
    assert(qmi175_active()==ESP_OK && ticks>=30);
    assert(qmi175_read(NULL,&y,&z)==ESP_ERR_INVALID_ARG);
    /* Native X=-0.5g, Y=+0.25g, Z=+1g. Screen X and Y are swapped. */
    memcpy(regs+0x35,(uint8_t[]){0,0xf8,0,4,0,16},6);
    assert(qmi175_read(&x,&y,&z)==ESP_OK && x==250 && y==-500 && z==1000);
    memcpy(regs+0x35,(uint8_t[]){0xff,0x7f,0,0x80,0,0xf0},6);
    assert(qmi175_read(&x,&y,&z)==ESP_OK && x==-8000 && y==8000 && z==-1000);
    fail_read=0x35;
    assert(qmi175_read(&x,&y,&z)==ESP_ERR_TIMEOUT && z==-1000);
    fail_read=-1;

    ticks=0;
    assert(qmi175_arm()==ESP_OK && armed && int1 && acks==!legacy && ticks>=16);
    assert(qmi175_read(&x,&y,&z)==ESP_ERR_INVALID_STATE);
    int before=writes;
    ticks=0;
    movement();
    assert(!int1);
    reboot();
    assert(qmi175_init(&ticks)==ESP_OK && !int1);
    assert(qmi175_pending(&moved)==ESP_OK && moved && int1);
    assert(qmi175_pending(&moved)==ESP_OK && !moved && armed);
    movement();
    movement(); /* even event count: pin high but the bit catches it */
    assert(int1);
    fail_read=0x2f;
    assert(qmi175_pending(&moved)==ESP_ERR_TIMEOUT && !moved);
    fail_read=-1;
    assert(qmi175_pending(&moved)==ESP_OK && moved && writes==before && !ticks);
    assert(qmi175_active()==ESP_OK && !armed && regs[2]==0x40 && ticks>=182+30);
    assert(qmi175_arm()==ESP_OK && qmi175_off()==ESP_OK);
    assert(!armed && regs[8]==0 && regs[3]==0x2f);
    assert(qmi175_arm()==ESP_OK);
    regs[8]=0; /* sensor lost power */
    assert(qmi175_pending(&moved)==ESP_ERR_INVALID_STATE && !moved);
    assert(qmi175_off()==ESP_OK);
}

int main(void) {
    bool moved=true;
    assert(qmi175_pending(NULL)==ESP_ERR_INVALID_ARG);
    assert(qmi175_pending(&moved)==ESP_ERR_INVALID_STATE && !moved);
    assert(qmi175_init(NULL)==ESP_ERR_INVALID_ARG);
    assert(qmi175_arm()==ESP_ERR_INVALID_STATE);
    assert(qmi175_active()==ESP_ERR_INVALID_STATE);
    assert(qmi175_off()==ESP_ERR_INVALID_STATE);
    assert(qmi175_init(&ticks)==ESP_ERR_NOT_SUPPORTED && !attached && !writes);
    fail_read=0;
    assert(qmi175_init(&ticks)==ESP_ERR_TIMEOUT && !attached && !writes);
    fail_read=-1;
    exercise(true);
    exercise(false);

    fail_write=3;
    assert(qmi175_arm()==ESP_ERR_TIMEOUT && regs[8]==0);
    fail_write=-1;
    stuck_command=true;
    ticks=0;
    assert(qmi175_arm()==ESP_ERR_TIMEOUT && regs[8]==0 && ticks==40);
    stuck_command=false;
    stuck_ack=true;
    assert(qmi175_arm()==ESP_ERR_TIMEOUT && regs[8]==0 && ticks==80);
    stuck_ack=false;
    assert(qmi175_active()==ESP_OK && !armed);
    puts("QMI175 OK");
    return 0;
}
