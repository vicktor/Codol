/* One physically opened, foreground companion session. No commands for
 * audio, OTA, settings, credentials or replies are exposed over GATT. */
#include "link175.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

void ble_store_config_init(void);
static const ble_uuid128_t service=BLE_UUID128_INIT(
    0x72,0x65,0x62,0x75,0x61,0x42,0x00,0x95,0x17,0x4c,0x6f,0x64,0x6f,0x43,0x5f,0x61);
static const ble_uuid128_t exchange=BLE_UUID128_INIT(
    0x72,0x65,0x62,0x75,0x61,0x42,0x01,0x95,0x17,0x4c,0x6f,0x64,0x6f,0x43,0x5f,0x61);
static atomic_int state;
static uint32_t pin,check;
static QueueHandle_t inbox;
static fragments175_t fragments;
static bool started;
static feedback02_t feedback;
static options02_t current;
static bool query;
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static uint32_t clock02(void) { return (uint32_t)(esp_timer_get_time()/1000); }
void link175_publish(const uint8_t metrics[20],options02_t active) {
    portENTER_CRITICAL(&guard);
    memcpy(feedback.metrics,metrics,20); current=active;
    portEXIT_CRITICAL(&guard);
}
void link175_event(uint8_t event) {
    uint32_t t=clock02();
    portENTER_CRITICAL(&guard);
    feedback.event=event; feedback.event_at=t;
    portEXIT_CRITICAL(&guard);
}
void link175_reply(uint32_t id,const char *text) {
    uint32_t t=clock02();
    portENTER_CRITICAL(&guard);
    wire02_draft(&feedback,id,text,t);
    portEXIT_CRITICAL(&guard);
}
static atomic_bool stopped;

enum link175 link175_state(void) { return atomic_load(&state); }
uint32_t link175_digits(void) { return link175_state()==LINK_PAIR?pin:check; }

static int transfer(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctx,void *arg) {
    (void)attr;
    (void)arg;
    struct ble_gap_conn_desc peer;
    if(ble_gap_conn_find(conn,&peer) || !peer.sec_state.authenticated || !peer.sec_state.encrypted ||
       peer.sec_state.key_size!=16) return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    int mode=atomic_load(&state);
    if(ctx->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        if(mode==LINK_READY) {
            uint8_t data[20];
            uint32_t t=clock02();
            portENTER_CRITICAL(&guard);
            if(query) { memcpy(data,&current,20); query=false; }
            else wire02_out(&feedback,data,t);
            portEXIT_CRITICAL(&guard);
            return os_mbuf_append(ctx->om,data,20)?BLE_ATT_ERR_INSUFFICIENT_RES:0;
        }
        if(mode!=LINK_PAIR && mode!=LINK_CHECK) return BLE_ATT_ERR_READ_NOT_PERMITTED;
        char hello[9];
        snprintf(hello,sizeof hello,"C\002%06u",(unsigned)check);
        if(os_mbuf_append(ctx->om,hello,8)) return BLE_ATT_ERR_INSUFFICIENT_RES;
        atomic_compare_exchange_strong(&state,&mode,LINK_CHECK);
        return 0;
    }
    if(ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    uint8_t bytes[PHONE175_FRAME];
    uint16_t n=OS_MBUF_PKTLEN(ctx->om);
    if(!n || n>sizeof bytes || os_mbuf_copydata(ctx->om,0,n,bytes))
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(mode==LINK_CHECK && n==1 && bytes[0]=='V' &&
       atomic_compare_exchange_strong(&state,&mode,LINK_READY)) return 0;
    if(mode!=LINK_READY) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    delivery175_t result;
    int rc=companion175_receive(&fragments,&result,bytes,n,(uint32_t)(esp_timer_get_time()/1000));
    if(rc<0) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(rc && result.type=='P') {
        portENTER_CRITICAL(&guard);
        query=true;
        portEXIT_CRITICAL(&guard);
        return 0;
    }
    if(rc && xQueueSend(inbox,&result,0)!=pdTRUE) return BLE_ATT_ERR_INSUFFICIENT_RES;
    return 0;
}
static const struct ble_gatt_svc_def services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&service.u,
     .characteristics=(struct ble_gatt_chr_def[]){
         {.uuid=&exchange.u,.access_cb=transfer,.min_key_size=16,
          .flags=BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE |
                 BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN |
                 BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN},
         {0}}},
    {0}
};
static int gap(struct ble_gap_event *ev,void *arg) {
    (void)arg;
    switch(ev->type) {
        case BLE_GAP_EVENT_CONNECT:
            if(ev->connect.status) atomic_store(&state,LINK_LOST);
            break;
        case BLE_GAP_EVENT_PASSKEY_ACTION: {
            if(link175_state()!=LINK_PAIR || ev->passkey.params.action!=BLE_SM_IOACT_DISP) {
                atomic_store(&state,LINK_LOST);
                return 0;
            }
            struct ble_sm_io io={.action=BLE_SM_IOACT_DISP,.passkey=pin};
            if(ble_sm_inject_io(ev->passkey.conn_handle,&io)) atomic_store(&state,LINK_LOST);
            break;
        }
        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            /* Android forgot this bond. A fresh PIN is still required. */
            struct ble_gap_conn_desc d;
            if(link175_state()!=LINK_PAIR || ble_gap_conn_find(ev->repeat_pairing.conn_handle,&d) ||
               ble_store_util_delete_peer(&d.peer_id_addr)) return BLE_GAP_REPEAT_PAIRING_IGNORE;
            return BLE_GAP_REPEAT_PAIRING_RETRY;
        }
        case BLE_GAP_EVENT_ENC_CHANGE:
            if(ev->enc_change.status) atomic_store(&state,LINK_LOST);
            break;
        case BLE_GAP_EVENT_DISCONNECT:
        case BLE_GAP_EVENT_ADV_COMPLETE:
            atomic_store(&state,LINK_LOST);
            break;
        default: break;
    }
    return 0;
}
static void synced(void) {
    uint8_t addr;
    struct ble_hs_adv_fields f={.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128=&service,.num_uuids128=1,.uuids128_is_complete=1,
        .name=(uint8_t *)"Codol",.name_len=5,.name_is_complete=1};
    struct ble_gap_adv_params p={.conn_mode=BLE_GAP_CONN_MODE_UND,.disc_mode=BLE_GAP_DISC_MODE_GEN};
    if(link175_state()!=LINK_PAIR || ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&addr) ||
       ble_gap_adv_set_fields(&f) || ble_gap_adv_start(addr,NULL,90000,&p,gap,NULL))
        atomic_store(&state,LINK_LOST);
}
static void host(void *arg) {
    (void)arg;
    nimble_port_run();
    atomic_store(&stopped,true);
    vTaskDelete(NULL);
}
bool link175_open(void) {
    if(started || !((inbox=xQueueCreate(16,sizeof(delivery175_t))))) return false;
    if(nimble_port_init()!=ESP_OK) goto no_host;
    ble_hs_cfg.sync_cb=synced;
    ble_hs_cfg.store_status_cb=ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_bonding=1;
    ble_hs_cfg.sm_mitm=1;
    ble_hs_cfg.sm_sc=1;
    ble_hs_cfg.sm_our_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if(ble_gatts_count_cfg(services) || ble_gatts_add_svcs(services) || ble_svc_gap_device_name_set("Codol")) {
        nimble_port_deinit();
        goto no_host;
    }
    ble_store_config_init();
    pin=100000+esp_random()%900000;
    check=100000+esp_random()%900000;
    started=true;
    atomic_store(&stopped,false);
    atomic_store(&state,LINK_PAIR);
    if(xTaskCreatePinnedToCore(host,"codol_ble",NIMBLE_HS_STACK_SIZE,NULL,
                               configMAX_PRIORITIES-4,NULL,NIMBLE_CORE)!=pdPASS) {
        atomic_store(&state,LINK_OFF);
        started=false;
        nimble_port_deinit();
        goto no_host;
    }
    return true;
no_host:
    vQueueDelete(inbox);
    inbox=NULL;
    return false;
}
void link175_close(void) {
    if(!started) return;
    atomic_store(&state,LINK_OFF);
    /* Stop from the main task, never from a GAP callback. Wait for the
     * host to leave its event loop before freeing its receive queue. */
    for(int i=0;i<100 && !ble_hs_synced();i++) vTaskDelay(pdMS_TO_TICKS(5));
    if(nimble_port_stop()!=0) esp_restart();
    for(int i=0;i<100 && !atomic_load(&stopped);i++) vTaskDelay(pdMS_TO_TICKS(5));
    if(!atomic_load(&stopped) || nimble_port_deinit()!=ESP_OK) esp_restart();
    delivery175_t discarded;
    while(xQueueReceive(inbox,&discarded,0)==pdTRUE) {}
    vQueueDelete(inbox);
    inbox=NULL;
    started=false;
    fragments=(fragments175_t){0};
    feedback=(feedback02_t){0};
    current=(options02_t){0}; query=false;
    pin=check=0;
    atomic_store(&state,LINK_OFF);
}
bool link175_take(delivery175_t *out) {
    return link175_state()==LINK_READY && xQueueReceive(inbox,out,0)==pdTRUE;
}
