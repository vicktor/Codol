#pragma once
#include "face.h"
#include "letters.h"

enum { GALLERY175=PELUSA_GESTURES+PELUSA_MOUTHS };
/* One-based. Zero leaves the conversation's normal scene visible. */
static inline void gallery175_draw(uint16_t *pixels,unsigned index,uint32_t ms) {
    static const char *names[]={
        "SALUDAR","PREGUNTAR","CONTESTAR","DORMIR","PREOCUPARSE","ENFADARSE","HABLAR",
        "ESCUCHAR","PENSAR","ACTIVAR","DUDA","EXITO","ABRAZO","CUMPLE","FELICITAR","REGALO",
        "CALENDARIO","CORREO","BUSCAR","PARPADEAR","RESPIRAR",
        "BOCA UNO","BOCA DOS","BOCA TRES","BOCA CUATRO","BOCA CINCO","BOCA SEIS",
        "BOCA SIETE","BOCA OCHO","BOCA NUEVE"
    };
    _Static_assert(sizeof names/sizeof names[0]==GALLERY175,"Update gallery labels");
    if(!index || index>GALLERY175) return;
    index--;
    if(index<PELUSA_GESTURES) face_draw_gesture(pixels,(enum pelusa_gesture)index,ms);
    else {
        face_draw(pixels,SPEAKING,ms,0,0);
        face_draw_mouth(pixels,index-PELUSA_GESTURES);
    }
    letters(pixels,names[index],370,3,18,0xcefc);
}
