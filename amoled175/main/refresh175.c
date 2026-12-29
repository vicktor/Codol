/* CO5300 refresh sync adapted from figOS components/figos/core/board.c.
 * Copyright 2026 The figOS Authors. Apache-2.0, see ../third_party/figos.
 * Modified for Còdol: no raw GPIO handler, no task pointer kept after
 * shutdown, a bounded semaphore wait, and no refresh IRQ while idle. */
#include "panel175.h"
#include "pace175.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define TE_GPIO GPIO_NUM_13
static SemaphoreHandle_t edge;
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static refresh175_t timing;
static pace175_t pace;
static bool ready, enabled, reported;

static void te_isr(void *arg) {
    (void)arg;
    uint32_t t=(uint32_t)esp_timer_get_time();
    portENTER_CRITICAL_ISR(&guard);
    refresh175_edge(&timing,t);
    portEXIT_CRITICAL_ISR(&guard);
    BaseType_t hp=pdFALSE;
    xSemaphoreGiveFromISR(edge,&hp);
    if(hp) portYIELD_FROM_ISR();
}

static refresh175_t snapshot(void) {
    portENTER_CRITICAL(&guard);
    refresh175_t r=timing;
    portEXIT_CRITICAL(&guard);
    return r;
}

void panel175_refresh_init(void) {
    gpio_config_t c={.pin_bit_mask=1ULL<<TE_GPIO,.mode=GPIO_MODE_INPUT,
                     .intr_type=GPIO_INTR_DISABLE};
    if(gpio_config(&c)!=ESP_OK) return;
    esp_err_t err=gpio_install_isr_service(0);
    if(err!=ESP_OK && err!=ESP_ERR_INVALID_STATE) return;
    edge=xSemaphoreCreateBinary();
    if(!edge) return;
    if(gpio_isr_handler_add(TE_GPIO,te_isr,NULL)!=ESP_OK) return;
    gpio_intr_disable(TE_GPIO);
    ready=gpio_set_intr_type(TE_GPIO,GPIO_INTR_POSEDGE)==ESP_OK;
}

static void pause_sync(void) {
    if(enabled) gpio_intr_disable(TE_GPIO);
    enabled=false;
    pace=(pace175_t){0};
}

bool panel175_wait_voice(bool active,uint32_t work_us) {
    if(!ready) return false;
    if(!active) { pause_sync(); return false; }
    if(!enabled) {
        portENTER_CRITICAL(&guard);
        timing=(refresh175_t){0};
        portEXIT_CRITICAL(&guard);
        enabled=gpio_intr_enable(TE_GPIO)==ESP_OK;
        return false;
    }
    refresh175_t r=snapshot();
    if(!refresh175_fresh(r,(uint32_t)esp_timer_get_time())) {
        pace=(pace175_t){0};
        return false;
    }
    if(!reported) {
        ESP_LOGI("panel175","TE activo, periodo_us=%lu",(unsigned long)r.period);
        reported=true;
    }
    uint32_t target=pace175_next(&pace,r,work_us);
    /* One binary event may cover multiple edges. The counter, not the
     * semaphore count, decides when to release the next frame. */
    int64_t until=esp_timer_get_time()+60000;
    while((int32_t)(snapshot().edges-target)<0) {
        int64_t left=until-esp_timer_get_time();
        if(left<=0) {
            pause_sync();
            ESP_LOGW("panel175","TE sin señal, uso temporizador");
            return false;
        }
        xSemaphoreTake(edge,pdMS_TO_TICKS(left/1000+1));
    }
    return true;
}
