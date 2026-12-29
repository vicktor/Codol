/* Host test of the production state transitions, without ESP-IDF or hardware. */
#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define POWER175_HOST_TEST 1
#define RTC_NOINIT_ATTR
typedef int esp_err_t, esp_sleep_wakeup_cause_t;
typedef void *i2c_master_bus_handle_t, *i2c_master_dev_handle_t;
typedef struct { uint64_t pin_bit_mask; int mode, pull_up_en; } gpio_config_t;
typedef struct {
    int i2c_port, sda_io_num, scl_io_num, clk_source, glitch_ignore_cnt;
    struct { bool enable_internal_pullup; } flags;
} i2c_master_bus_config_t;
typedef struct { int dev_addr_length, device_address, scl_speed_hz; } i2c_device_config_t;
enum { ESP_OK, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_ARG, ESP_ERR_NOT_SUPPORTED,
       ESP_ERR_INVALID_RESPONSE, ESP_ERR_TIMEOUT, GPIO_MODE_INPUT, GPIO_MODE_OUTPUT,
       GPIO_PULLUP_ENABLE, I2C_NUM_0, I2C_CLK_SRC_DEFAULT, I2C_ADDR_BIT_LEN_7,
       ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_EXT1, ESP_SLEEP_WAKEUP_TIMER,
       ESP_RST_SW, ESP_RST_POWERON, ESP_RST_DEEPSLEEP, ESP_EXT1_WAKEUP_ANY_LOW };
static uint8_t regs[256];
static int wake, reset_reason, writes, fail_read=-1, fail_hold=-1;
static bool block_writes, held[49], global_hold, pwr_armed, fail_ext0;
static int level[49]={[0]=1,[11]=1};
static uint64_t wake_mask, armed, timer;
static jmp_buf sleep_point;

static int rtc_gpio_pulldown_dis(int n) { assert(n==11 || n==21); return ESP_OK; }
static int rtc_gpio_pullup_en(int n) { assert(n==11 || n==21); return ESP_OK; }
static int gpio_set_level(int n,int v) { level[n]=v; return ESP_OK; }
static int gpio_get_level(int n) { assert(n==0 || n==3 || n==11 || n==21); return level[n]; }
static int gpio_config(const gpio_config_t *c) {
    if(c->mode==GPIO_MODE_INPUT) {
        if(c->pin_bit_mask==((1u<<0)|(1u<<3))) assert(!c->pull_up_en);
        else assert(c->pin_bit_mask==((1u<<11)|(1u<<21)) && c->pull_up_en==GPIO_PULLUP_ENABLE);
    } else {
        assert(c->pin_bit_mask==((UINT64_C(1)<<46)|6));
    }
    return ESP_OK;
}
static int gpio_hold_en(int n) {
    if(n==fail_hold) return ESP_ERR_TIMEOUT;
    held[n]=true;
    return ESP_OK;
}
static int gpio_hold_dis(int n) { held[n]=false; return ESP_OK; }
static void gpio_deep_sleep_hold_en(void) { global_hold=true; }
static void gpio_deep_sleep_hold_dis(void) { global_hold=false; }
static int esp_sleep_get_wakeup_cause(void) { return wake; }
static uint64_t esp_sleep_get_ext1_wakeup_status(void) { return wake_mask; }
static int esp_reset_reason(void) { return reset_reason; }
static int esp_sleep_enable_ext0_wakeup(int pin,int active) {
    assert(pin==3 && active==1);
    if(fail_ext0) return ESP_ERR_TIMEOUT;
    pwr_armed=true;
    return ESP_OK;
}
static int esp_sleep_enable_ext1_wakeup_io(uint64_t mask,int mode) {
    assert(mode==ESP_EXT1_WAKEUP_ANY_LOW);
    armed=mask;
    return ESP_OK;
}
static int esp_sleep_enable_timer_wakeup(uint64_t us) { timer=us; return ESP_OK; }
static void esp_deep_sleep_start(void) { longjmp(sleep_point,1); }
static int i2c_new_master_bus(const i2c_master_bus_config_t *cfg,void **out) {
    assert(cfg->sda_io_num==15 && cfg->scl_io_num==14);
    *out=&writes;
    return ESP_OK;
}
static int i2c_master_bus_add_device(void *b,const i2c_device_config_t *cfg,void **out) {
    assert(b==&writes && cfg->device_address==0x34 && cfg->scl_speed_hz==400000);
    *out=regs;
    return ESP_OK;
}
static int i2c_master_transmit_receive(void *d,const uint8_t *r,int n,uint8_t *v,int m,int ms) {
    assert(d==regs && n==1 && m==1 && ms>0);
    if(*r==fail_read) return ESP_ERR_TIMEOUT;
    *v=regs[*r];
    return ESP_OK;
}
static int i2c_master_transmit(void *d,const uint8_t *p,int n,int ms) {
    assert(d==regs && n==2 && ms>0 &&
           (p[0]==0x90 || p[0]==0x92 || p[0]==0x22 || p[0]==0x27 || p[0]==0x10 || p[0]==0x18));
    if(!block_writes) regs[p[0]]=p[1];
    ++writes;
    return ESP_OK;
}

#include "../main/power175.c"

static int boot(int reason,int cause) {
    bus=NULL;
    axp=NULL;
    reset_reason=reason;
    wake=cause;
    pwr_armed=false;
    armed=0;
    return power175_init();
}
static void check_released(void) {
    assert(!held[1] && !held[2] && !held[46] && !global_hold);
}
int main(void) {
    bool usb=true;
    bool charging=true;
    assert(power175_battery(&charging)==-1 && !charging);
    assert(power175_usb(NULL)==ESP_ERR_INVALID_ARG);
    assert(power175_usb(&usb)==ESP_ERR_INVALID_STATE);
    assert(power175_sleep()==ESP_ERR_INVALID_STATE);
    assert(power175_shutdown()==ESP_ERR_INVALID_STATE);
    assert(boot(0,0)==ESP_ERR_NOT_SUPPORTED && !writes);
    regs[3]=0x4a;
    regs[0x92]=0xa1;
    regs[0x90]=0x54;
    regs[0x22]=0xfd;
    regs[0x27]=0x2d;
    regs[0x18]=0x0f;
    block_writes=true;
    assert(boot(0,0)==ESP_ERR_INVALID_RESPONSE && writes==1);
    block_writes=false;
    regs[0x20]=1;
    assert(boot(ESP_RST_POWERON,0)==ESP_OK && !power175_woke_touch());
    assert(power175_woke_pwr() && !power175_woke_boot());
    assert(regs[0x92]==0xbc && regs[0x90]==0x55 && writes==5);
    assert(regs[0x22]==0xfe && regs[0x27]==0x21);
    assert(!power175_pwr_down());
    level[3]=1;
    assert(power175_pwr_down());
    level[3]=0;
    assert(boot(ESP_RST_SW,0)==ESP_OK && !power175_woke_pwr());
    regs[0x20]=0x04; /* VBUS, not the physical power key */
    assert(boot(ESP_RST_POWERON,0)==ESP_OK && !power175_woke_pwr());
    assert(power175_bus()==&writes && power175_init()==ESP_ERR_INVALID_STATE);
    for(int s1=0;s1<256;s1++) for(int s2=0;s2<256;s2++) {
        regs[0]=(uint8_t)s1;
        regs[1]=(uint8_t)s2;
        assert(power175_usb(&usb)==ESP_OK && usb==((s1&32) && !(s2&8)));
    }
    for(fail_read=0;fail_read<2;fail_read++) {
        usb=true;
        assert(power175_usb(&usb)==ESP_ERR_TIMEOUT && usb);
        assert(power175_sleep()==ESP_ERR_TIMEOUT);
        check_released();
    }
    fail_read=-1;
    regs[0]=0x20;
    regs[1]=0x04; /* VBUS still present, battery charged */
    assert(power175_sleep()==ESP_OK && !pending);
    check_released();
    regs[0]=0;
    fail_hold=46;
    assert(power175_sleep()==ESP_ERR_TIMEOUT);
    check_released();
    fail_hold=-1;
    level[11]=0;
    assert(power175_sleep()==ESP_OK);
    check_released();
    level[11]=1;
    assert(boot(ESP_RST_SW,0)==ESP_OK && power175_woke_touch());
    assert(boot(ESP_RST_SW,0)==ESP_OK && !power175_woke_touch());
    if(!setjmp(sleep_point)) {
        (void)power175_sleep();
        assert(0);
    }
    assert(armed==((1u<<11)|1) && pwr_armed && timer==4000000);
    assert(global_hold && held[1] && held[2] && held[46]);
    assert(level[1]==1 && level[2]==1 && level[46]==0);
    assert(boot(ESP_RST_DEEPSLEEP,ESP_SLEEP_WAKEUP_TIMER)==ESP_OK && !power175_woke_touch());
    assert(!power175_woke_pwr() && !power175_woke_boot());
    check_released();
    level[11]=0;
    assert(boot(0,ESP_SLEEP_WAKEUP_TIMER)==ESP_OK && power175_woke_touch());
    level[11]=1;
    wake_mask=1u<<11;
    assert(boot(0,ESP_SLEEP_WAKEUP_EXT1)==ESP_OK && power175_woke_touch());
    assert(!power175_woke_motion());
    power175_arm_motion(true);
    level[21]=1;
    if(!setjmp(sleep_point)) { (void)power175_sleep(); assert(0); }
    assert(armed==((1u<<11)|(1u<<21)|1) && pwr_armed && timer==4000000);
    wake_mask=1u<<21;
    assert(boot(0,ESP_SLEEP_WAKEUP_EXT1)==ESP_OK && power175_woke_motion() && !power175_woke_touch());
    power175_arm_motion(true);
    level[21]=0;
    if(!setjmp(sleep_point)) { (void)power175_sleep(); assert(0); }
    assert(armed==((1u<<11)|1) && pwr_armed && timer==4000000);
    wake_mask|=1u<<11;
    assert(boot(0,ESP_SLEEP_WAKEUP_EXT1)==ESP_OK && power175_woke_motion() && power175_woke_touch());
    /* A tap released during boot is still reported. The power-on source
     * must not be replayed from the PMIC on every timer or button wake. */
    regs[0x20]=1;
    wake_mask=1;
    assert(boot(ESP_RST_DEEPSLEEP,ESP_SLEEP_WAKEUP_EXT1)==ESP_OK && power175_woke_boot());
    assert(!power175_woke_pwr() && !power175_woke_motion() && !power175_woke_touch());
    assert(boot(ESP_RST_DEEPSLEEP,ESP_SLEEP_WAKEUP_EXT0)==ESP_OK && power175_woke_pwr());
    assert(!power175_woke_boot() && !power175_pwr_down());
    fail_ext0=true;
    assert(power175_sleep()==ESP_ERR_TIMEOUT);
    check_released();
    fail_ext0=false;
    level[0]=0;
    level[3]=1;
    if(!setjmp(sleep_point)) { (void)power175_sleep(); assert(0); }
    assert(armed==(1u<<11) && !pwr_armed && timer==4000000);
    level[0]=1;
    level[3]=0;
    fail_read=0x22; /* no periodic change to PMIC button timings */
    assert(boot(ESP_RST_DEEPSLEEP,ESP_SLEEP_WAKEUP_TIMER)==ESP_OK && !power175_woke_pwr());
    assert(boot(ESP_RST_POWERON,0)==ESP_ERR_TIMEOUT);
    fail_read=-1;
    assert(boot(ESP_RST_POWERON,0)==ESP_OK);
    assert(writes==5);
    regs[0x10]=0x3e;
    fail_read=0x10;
    assert(power175_shutdown()==ESP_ERR_TIMEOUT && writes==5);
    fail_read=-1;
    assert(power175_shutdown()==ESP_OK && regs[0x10]==0x3d && writes==6);
    regs[0x18]=0xf7;
    assert(boot(ESP_RST_DEEPSLEEP,ESP_SLEEP_WAKEUP_TIMER)==ESP_OK && writes==6);
    assert(boot(ESP_RST_POWERON,0)==ESP_OK && regs[0x18]==0xff && writes==7);
    regs[0]=0x20;
    regs[1]=0x20;
    regs[0x68]=1;
    regs[0xa4]=73;
    assert(power175_battery(&charging)==-1 && !charging); /* USB only */
    regs[0]=0x28;
    assert(power175_battery(&charging)==73 && charging);
    assert(power175_battery(NULL)==73);
    regs[1]=0x04;
    regs[0xa4]=100;
    assert(power175_battery(&charging)==100 && !charging);
    regs[0]=0x08;
    regs[1]=0x40;
    regs[0xa4]=0;
    assert(power175_battery(&charging)==0 && !charging);
    regs[0xa4]=101;
    assert(power175_battery(&charging)==-1 && !charging);
    regs[0xa4]=44;
    regs[0x68]=0;
    assert(power175_battery(NULL)==-1);
    regs[0x68]=1;
    regs[0x18]=0xf7;
    assert(power175_battery(NULL)==-1);
    regs[0x18]=0xff;
    const int reads[]={0,1,0x68,0x18,0xa4};
    for(unsigned i=0;i<sizeof reads/sizeof reads[0];++i) {
        fail_read=reads[i];
        charging=true;
        assert(power175_battery(&charging)==-1 && !charging);
    }
    assert(writes==7);
    puts("power175 OK");
}
