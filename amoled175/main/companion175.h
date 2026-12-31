#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { PHONE175_FRAME=20, NOTICE175_LEN=108, SKY175_TTL=30*60*1000 };
typedef struct {
    uint8_t code,humidity,hour,minute;
    bool day;
    int temp,feels;
    uint16_t rain10,wind;
    char city[9];
} weather175_t;

enum page175 { PHONE_NONE, PHONE_PAIR, PHONE_CHECK, PHONE_OK, PHONE_FAILED,
               PHONE_SKY, PHONE_DEMO, PHONE_NOTICE };
typedef struct {
    enum page175 page;
    uint32_t since,number;
    weather175_t sky;
    char notice[NOTICE175_LEN+1];
} phone175_t;
typedef struct { uint8_t part,kind; uint32_t start; char text[NOTICE175_LEN+1]; } fragments175_t;
typedef struct { char type; uint32_t received; weather175_t sky; char text[NOTICE175_LEN+1]; } delivery175_t;

/* A delivery is published only on the last fragment. Zero means incomplete,
 * negative means invalid. The whole protocol fits the minimum ATT MTU. */
int companion175_receive(fragments175_t *f, delivery175_t *out, const uint8_t *b, size_t n, uint32_t now);
void companion175_action(uint16_t *p,const char text[109],const char *title,bool confirm);
void companion175_draw(uint16_t *pixels,const phone175_t *v,uint32_t elapsed);
void companion175_demo(phone175_t *v,unsigned index,uint32_t now);
bool companion175_visible(const phone175_t *v,uint32_t now,bool usb);

