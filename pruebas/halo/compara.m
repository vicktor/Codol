/* Simulación reproducible con el motor de Còdol. Las dos vistas reciben
 * la misma señal continua, muestreada a dos cadencias distintas. */
#import <AppKit/AppKit.h>
#include "frame_stats.h"
enum { W=1200, H=700 };
static uint8_t surface[H][W][4];
static uint16_t mac[480*480], esp[480*480];
static frame_stats_t stats;
static NSColor *color(unsigned c) {
    return [NSColor colorWithSRGBRed:((c>>16)&255)/255. green:((c>>8)&255)/255. blue:(c&255)/255. alpha:1];
}
static void label(NSString *text,int x,int top,int size,NSFontWeight weight,unsigned c) {
    NSDictionary *attrs=@{NSFontAttributeName:[NSFont systemFontOfSize:size weight:weight],NSForegroundColorAttributeName:color(c)};
    NSSize s=[text sizeWithAttributes:attrs];
    [text drawAtPoint:NSMakePoint(round(x-s.width/2),round(H-top-s.height/2)) withAttributes:attrs];
}
static void layout(void) {
    CGColorSpaceRef cs=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx=CGBitmapContextCreate(surface,W,H,8,4*W,cs,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO]];
    [color(0x090f1c) setFill]; NSRectFill(NSMakeRect(0,0,W,H));
    [color(0x223146) setFill]; NSRectFill(NSMakeRect(600,92,1,H-140));
    for(int k=0;k<2;k++){
        int x=300+600*k;
        label(k?@"ESP32-S3":@"Mac",x,45,29,NSFontWeightSemibold,0xf2f6ff);
        label(k?@"16,7 fps":@"30 fps",x,84,24,NSFontWeightMedium,k?0xa9afff:0x63e1dd);
        CGContextSetShadowWithColor(ctx,CGSizeZero,36,color(0x142946).CGColor);
        [color(0x000000) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-241,H-360-241,482,482)] fill];
        CGContextSetShadowWithColor(ctx,CGSizeZero,0,NULL);
    }
    label(@"Còdol    /    Simulación del halo de voz",600,642,22,NSFontWeightSemibold,0xe9effd);
    label(@"Mismo volumen simulado en ambas pantallas. La fluidez real del ESP32-S3 está pendiente de medir.",600,672,17,NSFontWeightRegular,0xadbed6);
    CGContextFlush(ctx);
    [NSGraphicsContext setCurrentContext:nil]; CGContextRelease(ctx); CGColorSpaceRelease(cs);
}
static void blit(const uint16_t *src,int left) {
    for(int y=0;y<480;y++) for(int x=0;x<480;x++) {
        if((x-240)*(x-240)+(y-240)*(y-240)>240*240)continue;
        uint16_t c=src[y*480+x];uint8_t *d=surface[y+120][x+left];
        d[0]=(c>>11)*255/31;d[1]=((c>>5)&63)*255/63;d[2]=(c&31)*255/31;
    }
}
static float signal_level(int ms){
    float t=.001f*ms;
    return 48+28*sinf(7*t)+18*sinf(13*t);
}
int main(void) {
    @autoreleasepool {
        layout();
        int due=0;
        float level=0;
        for(int i=0;i<540;i++){
            int t=i*1000/60;
            if(i%2==0){
                float target=signal_level(t);
                level+=(target-level)*(target>level?.65f:.25f);
                face_draw(mac,t<4500?LISTENING:SPEAKING,t,(unsigned)level,0);
                blit(mac,60);
            }
            if(t>=due){
                frame_render(&stats,esp,due<4500?LISTENING:SPEAKING,1000LL*due,(unsigned)signal_level(due),0);
                /* Avanzar el reloj virtual, sin medir velocidad del host. */
                frame_sample(&stats,1000LL*due,1000LL*due,1000LL*due+1);
                due+=60;
                blit(esp,660);
            }
            if(fwrite(surface,sizeof surface,1,stdout)!=1) return 1;
        }
    }
}
