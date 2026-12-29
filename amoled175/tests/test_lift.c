/* Exercise the complete lift path with the production motion classifier.
 * Simulate RTC retention, a QMI interrupt, and short CST9217 touch pulses. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define LIFT175_HOST_TEST 1
#define RTC_DATA_ATTR
#define pdMS_TO_TICKS(t) (t)
enum { ESP_OK=0, ESP_ERR_INVALID_STATE=1, GPIO_INTR_NEGEDGE=2, PANEL175_INT=11 };
typedef int esp_err_t;
static struct {
    uint32_t ms, tap_ms;
    int x,y,z;
    bool irq, armed, moved, pressed, installed;
    bool no_sensor, lost_wom, no_samples, bad_start, bad_arm;
    unsigned reads, starts, probes, arms, stops, pulses;
    void (*handler)(void *);
} hw;

static int64_t esp_timer_get_time(void) { return (int64_t)hw.ms*1000; }
static void vTaskDelay(uint32_t dt) {
    if(hw.tap_ms && hw.tap_ms-hw.ms<=dt && hw.handler) {
        hw.handler(NULL); /* released before returning to the polling loop */
        ++hw.pulses;
        hw.tap_ms=0;
    }
    hw.ms+=dt;
}
static int gpio_get_level(int pin) { assert(pin==PANEL175_INT); return !hw.pressed; }
static int gpio_install_isr_service(int flags) {
    assert(!flags && !hw.installed);
    hw.installed=true;
    return ESP_OK;
}
static int gpio_set_intr_type(int pin,int type) {
    assert(pin==PANEL175_INT && type==GPIO_INTR_NEGEDGE);
    return ESP_OK;
}
static int gpio_isr_handler_add(int pin,void (*fn)(void *),void *arg) {
    assert(pin==PANEL175_INT && fn && !arg && hw.installed);
    hw.handler=fn;
    return ESP_OK;
}
static int gpio_isr_handler_remove(int pin) {
    assert(pin==PANEL175_INT && hw.installed);
    hw.handler=NULL;
    return ESP_OK;
}
static void gpio_uninstall_isr_service(void) {
    assert(hw.installed && !hw.handler);
    hw.installed=false;
}
static void power175_arm_motion(bool enabled) {
    assert(!enabled || hw.armed);
    hw.irq=enabled;
}
static void *power175_bus(void) { return &hw; }
static int qmi175_init(void *bus) {
    assert(bus==&hw);
    return hw.no_sensor?ESP_ERR_INVALID_STATE:ESP_OK;
}
static int qmi175_pending(bool *moved) {
    ++hw.probes;
    if(hw.lost_wom || !hw.armed) return ESP_ERR_INVALID_STATE;
    *moved=hw.moved;
    hw.moved=false;
    return ESP_OK;
}
static int qmi175_active(void) {
    ++hw.starts;
    vTaskDelay(hw.armed?215:31); /* time spent changing sampling mode */
    hw.armed=hw.moved=false;
    return hw.bad_start?ESP_ERR_INVALID_STATE:ESP_OK;
}
static int qmi175_read(int *x,int *y,int *z) {
    ++hw.reads;
    if(hw.no_samples) return ESP_ERR_INVALID_STATE;
    *x=hw.x; *y=hw.y; *z=hw.z;
    return ESP_OK;
}
static int qmi175_arm(void) {
    ++hw.arms;
    hw.armed=!hw.bad_arm;
    return hw.armed?ESP_OK:ESP_ERR_INVALID_STATE;
}
static int qmi175_off(void) { ++hw.stops; hw.armed=false; return ESP_OK; }

#include "../main/lift175.c"
#include <string.h>

static motion175_t m;
static void incline(bool raised) {
    hw.y=raised?800:0;
    hw.z=raised?600:1000;
}
static void clear(void) {
    memset(&hw,0,sizeof hw);
    saved=(retention_t){0};
    incline(false);
}
static enum boot175 boot(bool usb,bool timer,bool touch,bool irq) {
    /* Only the RTC record and external hardware survive deep sleep. */
    sensor=sampling=touched=false;
    errors=0;
    hw.ms=0;
    enum boot175 result=lift175_boot(&m,usb,timer,touch,irq);
    assert(!hw.installed && !hw.handler);
    return result;
}
static void cold(void) {
    clear();
    assert(boot(false,false,false,false)==COLD_SLEEP);
    assert(!m.on_table);
    lift175_sleep(&m);
    assert(!sampling && saved.table && hw.ms>=480);
    assert(hw.irq==!!CODOL_LIFT && hw.armed==!!CODOL_LIFT);
}
static enum boot175 probe(bool irq,bool moved) {
    hw.moved=moved;
    return boot(false,!irq,false,irq);
}

static void test_boot(void) {
    cold();
    unsigned active=hw.starts, read_count=hw.reads, arms=hw.arms;
    for(int i=0;i<100;i++) {
        assert(probe(false,false)==PROBE_SLEEP);
        lift175_sleep(&m);
        assert(hw.starts==active && hw.reads==read_count && hw.arms==arms);
    }
    assert(hw.probes==(CODOL_LIFT?100u:0u));
    assert(boot(true,true,false,false)==DESK);
    lift175_sleep(&m);
    assert(boot(true,true,true,true)==ASK_NOW);
    lift175_sleep(&m);
    assert(boot(false,false,true,false)==ASK_NOW);
    lift175_sleep(&m);
    clear();
    hw.no_sensor=true;
    assert(boot(false,false,false,false)==COLD_SLEEP);
    lift175_sleep(&m);
    assert(!hw.irq && !hw.armed && !hw.starts);
    assert(boot(false,true,true,false)==ASK_NOW);
    assert(boot(true,true,false,false)==DESK);
}
static void test_lift(void) {
    for(int irq=0;irq<2;irq++) {
        cold();
        incline(true);
        assert(probe(irq,true)==PREVIEW);
        assert(!m.muted && !m.on_table && !saved.rejects);
        assert(hw.ms>=215+320 && hw.ms<900);
        /* Preview expires while held. Further movement at that angle
         * cannot reactivate it until the device lies flat again. */
        hw.ms+=8000;
        lift175_sleep(&m);
        assert(!saved.table);
        assert(probe(true,true)==PROBE_SLEEP);
        lift175_sleep(&m);
        assert(!saved.table);
        incline(false);
        assert(probe(true,true)==PROBE_SLEEP);
        lift175_sleep(&m);
        assert(saved.table);
        for(int i=0;i<16 && !hw.irq;i++) {
            assert(probe(false,false)==PROBE_SLEEP);
            lift175_sleep(&m);
        }
        assert(hw.irq);
        incline(true);
        assert(probe(true,true)==PREVIEW);
    }
    clear();
    incline(true);
    assert(boot(false,false,false,false)==COLD_SLEEP);
    lift175_sleep(&m);
    assert(!saved.table && probe(true,true)==PROBE_SLEEP);
}
static void test_backoff(void) {
    cold();
    unsigned starts=hw.starts;
    assert(probe(true,false)==PROBE_SLEEP);
    lift175_sleep(&m);
    assert(!hw.irq && saved.skipped==2 && hw.starts==starts);
    for(int i=0;i<2;++i) {
        assert(probe(false,false)==PROBE_SLEEP);
        lift175_sleep(&m);
    }
    assert(hw.irq && hw.starts==starts);
    /* Confirmed movement without a stable tilt. Backoff saturates at
     * fifteen timer periods and never opens a listening window. */
    const unsigned periods[]={0,1,3,7,15,15};
    for(unsigned i=0;i<sizeof periods/sizeof periods[0];i++) {
        assert(probe(true,true)==PROBE_SLEEP);
        lift175_sleep(&m);
        assert(saved.skipped==periods[i]);
        starts=hw.starts;
        for(unsigned j=periods[i];j>0;j--) {
            assert(!hw.irq && hw.armed);
            assert(probe(false,false)==PROBE_SLEEP);
            lift175_sleep(&m);
            assert(hw.starts==starts);
        }
        assert(hw.irq);
    }
    assert(probe(true,true)==PROBE_SLEEP);
    lift175_sleep(&m);
    assert(!hw.irq && saved.table);
    incline(true);
    assert(probe(false,true)==PROBE_SLEEP);
    lift175_sleep(&m);
    assert(!saved.table && !hw.irq);
    assert(boot(false,true,true,false)==ASK_NOW);
    assert(!saved.skipped && !saved.rejects);
    lift175_sleep(&m);
    assert(hw.irq);
    assert(probe(true,false)==PROBE_SLEEP);
    lift175_sleep(&m);
    assert(!hw.irq && boot(true,true,false,false)==DESK && saved.skipped==0);
}
static void test_touch(void) {
    const unsigned pulses[]={55,260,535};
    for(unsigned i=0;i<sizeof pulses/sizeof pulses[0];i++) {
        cold();
        incline(true);
        hw.tap_ms=pulses[i];
        assert(probe(true,true)==ASK_NOW);
        assert(hw.pulses==1 && !saved.skipped && !saved.rejects);
    }
    cold();
    hw.pressed=true;
    assert(probe(false,true)==ASK_NOW);
}
static void test_errors(void) {
    cold();
    hw.lost_wom=true;
    assert(probe(false,true)==PROBE_SLEEP);
    assert(!saved.armed && !saved.table);
    lift175_sleep(&m);
    assert(hw.armed && hw.arms==2);
    cold();
    hw.bad_start=true;
    assert(probe(true,true)==PROBE_SLEEP);
    hw.bad_arm=true;
    lift175_sleep(&m);
    assert(!saved.armed && !hw.irq && hw.stops==1);
    cold();
    hw.no_samples=true;
    assert(probe(true,true)==PROBE_SLEEP);
    assert(!sampling);
    lift175_sleep(&m);
    assert(!saved.table);
}
static void test_privacy(void) {
    clear();
    hw.z=-1000;
    /* ASK_NOW is an input request. The caller must also check m.muted. */
    assert(boot(false,false,true,false)==ASK_NOW && m.muted);
    lift175_sleep(&m);
    assert(saved.muted && !saved.table);
    hw.no_sensor=true;
    assert(boot(true,true,false,false)==DESK && m.muted && !sampling);
    lift175_sleep(&m);
    assert(saved.muted);
    hw.no_sensor=false;
    incline(false);
    assert(boot(true,true,false,false)==DESK && m.muted);
    for(int i=0;i<39;i++) {
        hw.ms+=8;
        assert(!lift175_sample(&m) && m.muted);
    }
    hw.ms+=8;
    assert(lift175_sample(&m)==MOTION_UNMUTE && !m.muted);
    /* Bus drops during the first face-down samples. Latch silence. */
    hw.z=-1000;
    hw.ms+=8;
    assert(!lift175_sample(&m) && m.down);
    hw.no_samples=true;
    for(int i=0;i<2;i++) { hw.ms+=8; assert(!lift175_sample(&m)); }
    hw.ms+=8;
    assert(lift175_sample(&m)==MOTION_MUTE && m.muted && !sampling);
    lift175_sleep(&m);
    assert(saved.muted && !saved.table);
}
int main(void) {
    test_boot();
    test_privacy();
    if(CODOL_LIFT) {
        test_lift();
        test_backoff();
        test_touch();
        test_errors();
    } else {
        cold();
        incline(true);
        assert(probe(true,true)==PROBE_SLEEP);
        lift175_sleep(&m);
        assert(!hw.irq && !hw.armed && hw.stops>=1 && !hw.probes);
    }
    cold();
    assert(boot(true,false,false,false)==DESK);
    lift175_enable(false);
    lift175_sleep(&m);
    assert(!saved.armed && !hw.irq);
    unsigned samples=hw.reads;
    assert(probe(false,true)==PROBE_SLEEP);
    lift175_sleep(&m);
    assert(!hw.irq && hw.reads==samples);
    assert(boot(false,false,true,false)==ASK_NOW);
    lift175_enable(true);
    lift175_sleep(&m);
    assert(hw.irq==!!CODOL_LIFT);
    puts("OK · Arranque, temporizador, IRQ, filtrado, toque y privacidad");
}
