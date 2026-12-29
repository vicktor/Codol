#pragma once
#include <stdint.h>
enum panel_stage {
    WEB_CONNECTING, WEB_NO_NETWORK, WEB_FAILURE, WEB_PAIR, WEB_OPEN, WEB_LOCK,
    WEB_UPLOAD, WEB_PENDING, WEB_INSTALLING, WEB_INVALID
};
/* A full 480x480 frame in the same format as Pelusa. pin and ip are local,
 * never included in the exported settings or serial logs. */
void portal_screen(uint16_t *pixels,enum panel_stage stage,const char *pin,
                   const char *ip,const char *version,unsigned progress);
