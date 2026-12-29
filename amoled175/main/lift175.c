#include "lift175.h"
#ifndef LIFT175_HOST_TEST
#include "power175.h"
#include "qmi175.h"
#include "panel175.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#ifndef CODOL_LIFT
#define CODOL_LIFT 1
#endif

/* Never infer a lift just from a GPIO pulse. Only the QMI is sampling
 * during deep sleep. The existing VBUS timer checks for missed pulses. */
typedef struct {
    bool armed, table, muted;
    unsigned skipped, rejects;
} retention_t;
static RTC_DATA_ATTR retention_t saved;
static RTC_DATA_ATTR bool disabled;
void lift175_enable(bool enabled) { disabled=!enabled; }
static bool sensor, sampling;
static unsigned errors;
static volatile bool touched;

static void finger(void *arg) { (void)arg; touched=true; }
static uint32_t clock_ms(void) { return (uint32_t)(esp_timer_get_time()/1000); }

uint32_t lift175_sample(motion175_t *m) {
    if(!sampling) return 0;
    int x,y,z;
    if(qmi175_read(&x,&y,&z)==ESP_OK) {
        errors=0;
        return motion175_feed(m,clock_ms(),x,y,z);
    }
    if(++errors<3) return 0;
    /* A lost bus must not release a privacy latch or keep replaying taps. */
    bool mute=m->muted || m->down;
    motion175_reset(m,false);
    m->muted=mute;
    sampling=false;
    return mute?MOTION_MUTE:0;
}

static void start(motion175_t *m,bool from_table) {
    motion175_reset(m,from_table);
    m->muted=saved.muted;
    saved.armed=false;
    sampling=sensor && qmi175_active()==ESP_OK;
    errors=0;
    lift175_sample(m);
    if(m->down) m->muted=true; /* do not open audio face down at boot */
}

static enum boot175 qualify(motion175_t *m) {
    uint32_t begin=clock_ms();
    while(sampling && clock_ms()-begin<1150) {
        if(touched || !gpio_get_level(PANEL175_INT)) return ASK_NOW;
        vTaskDelay(pdMS_TO_TICKS(8));
        uint32_t event=lift175_sample(m);
        if(touched) return ASK_NOW;
        if(event&MOTION_LIFT) return PREVIEW;
        if(event&(MOTION_MUTE|MOTION_SHAKE)) break;
        if(m->on_table && m->stable && clock_ms()-m->settled>=480) break;
    }
    return PROBE_SLEEP;
}

static enum boot175 check_source(motion175_t *m,bool usb,bool timer,bool touch,bool irq) {
    sensor=((CODOL_LIFT && !disabled) || usb || touch || touched || (!timer && !irq)) &&
           qmi175_init(power175_bus())==ESP_OK;
    sampling=false;
    motion175_reset(m,false);
    m->muted=saved.muted;
    touch=touch || touched;
    if(usb || touch || (!timer && !irq)) {
        saved.rejects=saved.skipped=0;
        start(m,false);
        return boot175_mode(usb,timer,touch);
    }
    if(!CODOL_LIFT || disabled || !sensor || !saved.armed) {
        saved.armed=false;
        return PROBE_SLEEP;
    }
    bool moved=false;
    if(qmi175_pending(&moved)!=ESP_OK) {
        saved.armed=false;
        saved.table=false;
        return PROBE_SLEEP;
    }
    if(saved.skipped) {
        --saved.skipped;
        /* Movement during backoff invalidates the remembered posture.
         * Re-sample once at the end to re-establish a desk position. */
        if(moved) saved.table=false;
        if(saved.skipped || saved.table) return PROBE_SLEEP;
    } else if(!moved) {
        if(!irq) saved.rejects=0;
        else saved.skipped=2; /* noisy wire, no QMI confirmation */
        return PROBE_SLEEP;
    }
    start(m,saved.table);
    enum boot175 result=qualify(m);
    if(result==PROBE_SLEEP) {
        /* Isolated bumps allow an immediate retry. Repeated movement
         * suppresses IRQ wake for up to 15 existing 4 s timer periods. */
        if(saved.rejects<5) ++saved.rejects;
        saved.skipped=(1u<<(saved.rejects-1))-1u;
    } else saved.rejects=saved.skipped=0;
    return result;
}

enum boot175 lift175_boot(motion175_t *m,bool usb,bool timer,bool touch,bool irq) {
    /* Capture short CST9217 pulses even while reading STATUS1, switching
     * accelerometer rates or checking VBUS during motion backoff. */
    bool watch=!usb && !touch && (timer || irq);
    touched=watch && !gpio_get_level(PANEL175_INT);
    bool installed=watch && gpio_install_isr_service(0)==ESP_OK;
    if(installed) {
        gpio_set_intr_type(PANEL175_INT,GPIO_INTR_NEGEDGE);
        gpio_isr_handler_add(PANEL175_INT,finger,NULL);
    }
    enum boot175 result=check_source(m,usb,timer,touch,irq);
    if(installed) {
        gpio_isr_handler_remove(PANEL175_INT);
        gpio_uninstall_isr_service();
    }
    if(touched) {
        if(!sampling && sensor) start(m,false);
        saved.rejects=saved.skipped=0;
        result=ASK_NOW;
    }
    return result;
}


void lift175_sleep(motion175_t *m) {
    if(sampling) {
        /* On a cold start or quick USB disconnect there may not yet be a
         * full 480 ms of stable measurements. Never assume a flat desk. */
        uint32_t begin=clock_ms();
        lift175_sample(m);
        while(sampling && !m->on_table && !m->muted && m->stable &&
              m->gz>870 && clock_ms()-begin<520 && gpio_get_level(PANEL175_INT)) {
            vTaskDelay(pdMS_TO_TICKS(8));
            lift175_sample(m);
        }
        saved.table=m->on_table && m->stable && m->gz>870 && !m->muted;
    }
    saved.muted=m->muted || m->down;
    if(!sensor) saved.armed=false;
    else if(!saved.armed) {
        if(!sampling) saved.table=false;
        saved.armed=CODOL_LIFT && !disabled && qmi175_arm()==ESP_OK;
        if(!saved.armed) (void)qmi175_off();
    }
    sampling=false;
    power175_arm_motion(saved.armed && !saved.skipped);
}
