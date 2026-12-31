#pragma once
#include "companion175.h"

/* Còdol OS owns no hardware, heap, tasks or timers. All writes are made by
 * the main task. The renderer consumes a read-only copy in the view queue. */
enum os_page175 {
    OS_HOME, OS_MENU, OS_CONTROL, OS_CLOCK, OS_TIMER, OS_ALARM, OS_POMODORO,
    OS_CALC, OS_CALENDAR, OS_NOTES, OS_TASKS, OS_FORECAST, OS_INBOX,
    OS_MUSIC, OS_LOCATE, OS_POWER, OS_DIAG, OS_DESK, OS_RING, OS_PAGES
};
enum os_gesture175 {
    OS_NO_GESTURE, OS_TAP, OS_DOUBLE, OS_PET, OS_LEFT, OS_RIGHT,
    OS_UP, OS_DOWN, OS_HOLD, OS_CLEAR
};
enum os_action175 {
    OS_NONE, OS_TALK, OS_PETTED, OS_WEATHER, OS_PREFS, OS_MUTE, OS_LINK, OS_WIFI,
    OS_SAVE, OS_TONE, OS_SUMMARY, OS_PLAY, OS_NEXT, OS_PREV, OS_FIND, OS_TRAIN,
    OS_TASK, OS_DICTATE, OS_REPLY
};
enum { OS_LINE_DICTATED=13, OS_LETTERS=18, OS_LINE_COUNT=3, OS_TIMER_SLOTS=3 };

typedef struct {
    uint32_t down,release,idle;
    int x,y,first_x,first_y,last_x,last_y,travel;
    bool held,pending,blocked,immediate;
} os175_touch_t;

/* Persist only saved in NVS and timers in the RTC domain. UTC offsets are
 * quarter hours, supplied by Android. The daily alarm follows local_q. */
typedef struct {
    uint8_t desk,face,alarm_on;
    int8_t local_q,second_q;
    uint16_t alarm_minute;
} os175_saved_t;
typedef struct {
    uint32_t deadline[OS_TIMER_SLOTS],last_alarm_day;
    uint32_t paused[OS_TIMER_SLOTS],snooze;
    uint32_t watch_start,watch_elapsed;
    bool watch_running,resting;
} os175_timers_t;
typedef struct {
    uint32_t heap_kb,psram_kb,flash_kb,latency_ms,uptime_sec,frames,fps10,reset,wake;
    uint32_t noise,energy,score,hits,attempts;
    int16_t tilt_x,tilt_y,temp10,x,y;
    uint32_t mic_a,mic_b;
    int16_t gyro_x,gyro_y,gyro_z;
    bool touch,imu,temp_valid,gyro_valid;
} os175_diag_t;
typedef struct {
    enum os_page175 page;
    uint32_t since,epoch,notice_at,revision;
    bool usb,linked,muted,online,charging,sky_valid,can_reply,show_pet;
    int battery,brightness,volume;
    weather175_t sky;
    os175_saved_t saved;
    os175_timers_t timers;
    os175_diag_t diag;
    uint8_t menu,slide,slot,ring,task_done;
    uint16_t minutes[2];
    int32_t number,operand;
    char op;
    uint8_t decimals;
    bool new_entry,calc_error;
    char text[4][OS_LINE_COUNT][OS_LETTERS+1];
    char note[193],notice[NOTICE175_LEN+1];
} os175_t;

/* Private text never enters the render cache. Use os175_line/notice/forget
 * for changes to it. Set valid=false whenever a different renderer ran. */
typedef struct {
    bool valid;
    uint32_t revision,stamp;
    uint16_t flags;
    enum os_page175 page;
    int battery,brightness,volume,temp;
    uint8_t humidity,menu,slide,slot;
    os175_saved_t saved;
} os175_cache_t;

void os175_touch_reset(os175_touch_t *s,uint32_t now);
enum os_gesture175 os175_touch(os175_touch_t *s,bool active,int x,int y,uint32_t now);
void os175_load(os175_t *o,os175_saved_t saved,os175_timers_t timers);
void os175_home(os175_t *o);
void os175_forget(os175_t *o);
void os175_line(os175_t *o,uint8_t kind,const char *s,size_t n);
void os175_notice(os175_t *o,const char *notice108,uint32_t now);
void os175_set_time(os175_t *o,uint32_t old_epoch,uint32_t new_epoch);
bool os175_due(const os175_saved_t *saved,const os175_timers_t *timers,uint32_t epoch);
enum os_action175 os175_tick(os175_t *o,uint32_t now,uint32_t epoch);
enum os_action175 os175_action(os175_t *o,uint8_t action,uint32_t value,uint32_t now);
enum os_action175 os175_input(os175_t *o,enum os_gesture175 g,int x,int y,uint32_t now);
bool os175_visible(const os175_t *o);
bool os175_redraw(os175_cache_t *cache,const os175_t *o,uint32_t now);
void os175_draw(uint16_t *pixels,const os175_t *o,uint32_t now);
