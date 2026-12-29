#include "keypad175.h"
#include "power175.h"
#include <stdatomic.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef struct { uint32_t at; enum button175_event event; } queued_t;
static esp_timer_handle_t timer;
static QueueHandle_t queue;
static contacts175_t contacts;
static atomic_bool busy;
static uint32_t millis(void) { return (uint32_t)(esp_timer_get_time()/1000); }

static void sample(void *arg) {
    (void)arg;
    uint32_t ms=millis();
    enum button175_event e=contacts175_sample(&contacts,ms,power175_pwr_down(),
                                              !gpio_get_level(GPIO_NUM_0));
    if(e!=BTN175_NONE) {
        queued_t q={ms,e};
        if(xQueueSend(queue,&q,0)!=pdTRUE && (e==BTN175_MUTE || e==BTN175_OFF)) {
            xQueueReset(queue);
            (void)xQueueSend(queue,&q,0);
        }
    }
    atomic_store(&busy,contacts.raw || buttons175_busy(&contacts.decoder));
}

void keypad175_start(bool woke_pwr,bool woke_boot) {
    if(timer) return;
    uint8_t levels=(power175_pwr_down()?1:0) | (gpio_get_level(GPIO_NUM_0)?0:2);
    contacts175_init(&contacts,millis(),levels,(woke_pwr?1:0)|(woke_boot?2:0));
    atomic_store(&busy,levels || woke_boot || woke_pwr);
    queue=xQueueCreate(6,sizeof(queued_t));
    ESP_ERROR_CHECK(queue?ESP_OK:ESP_ERR_NO_MEM);
    esp_timer_create_args_t task={.callback=sample,.name="keys",.skip_unhandled_events=true};
    ESP_ERROR_CHECK(esp_timer_create(&task,&timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer,10000));
}
void keypad175_stop(void) {
    if(timer) (void)esp_timer_stop(timer); /* Called only on the way to reset or deep sleep. */
}
bool keypad175_busy(void) {
    return atomic_load(&busy) || (queue && uxQueueMessagesWaiting(queue)) ||
           power175_pwr_down() || !gpio_get_level(GPIO_NUM_0);
}
enum button175_event keypad175_next(void) {
    queued_t q;
    while(xQueueReceive(queue,&q,0)==pdTRUE) {
        /* Do not replay a stale talk/summary command after a blocked network
         * request. Privacy and shutdown gestures still take precedence. */
        if(millis()-q.at<2000 || q.event==BTN175_MUTE || q.event==BTN175_OFF)
            return q.event;
    }
    return BTN175_NONE;
}
