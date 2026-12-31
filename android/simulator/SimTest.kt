package xyz.bauber.codol

import xyz.bauber.codol.SimNative as S
import kotlin.math.*

fun main() {
    var t=20000
    val epoch=1798704000
    val prefs=byteArrayOf(83,56,50,1,1,0,0,0,0,0,0,1,0,22,8,0,0,0,0,0)
    check(!S.init(prefs.copyOf(15),0,t,epoch,0,0,0))
    check(S.init(prefs,4,t,epoch,0,0,0))
    fun input(cmd:Int,a:Int=0,b:Int=0,c:Int=0)=S.input(cmd,a,b,c,t)
    fun status()=IntArray(21).also { S.status(it) }
    val screen=ShortArray(466*466)
    fun frame(mode:Int=S.READY, sound:ShortArray?=null):Int {
        check(S.render(screen,t,mode,155,sound,0,false))
        return screen.contentHashCode()
    }
    val home=frame()
    check(frame(S.REST)!=home && screen.all { it==0.toShort() })
    check(!S.render(ShortArray(0),0,1,0,null,0,false))
    input(S.TOUCH,1,240,360); t+=110; input(S.TOUCH,1,240,80); t+=10; input(S.TOUCH,0,240,80)
    check(status()[0]!=0 && frame()!=home)
    input(S.HOME)
    fun press(a:Int,b:Int,hold:Int=90):Int {
        input(S.BUTTON,a,b); t+=hold
        return input(S.BUTTON)
    }
    check(press(0,1)==0)
    t+=400
    check(input(S.TICK,epoch,1)==1)
    check(press(0,1,1300)==43)
    val hashes=(1..30).map { input(S.POSE,it); t+=155; frame() }.toSet()
    check(hashes.size>=25) { "Gallery " + hashes.size }
    input(S.HOME)
    check(!S.delivery(ByteArray(20),t))
    val sky=byteArrayOf(87,63,1,112,110,89,13,0,11,0,7,30)+"MADRID  ".toByteArray()
    check(S.delivery(sky,t) && frame()!=home)
    val notice=ByteArray(120) { i -> when(i%20) { 0 -> 78; 1 -> (i/20).toByte(); else -> 65 } }
    check(S.delivery(notice,t) && frame()!=home)
    notice[41]=3
    check(!S.delivery(notice,t))
    check(input(S.WEATHER)==3 && frame()!=home)
    input(S.HOME)
    for((demo,event) in mapOf(0 to 45,3 to 58,4 to 44,6 to 1)) {
        input(S.RESET_MOTION)
        input(S.START_TRACE,demo)
        val events=(0..1800 step 10).map { t+=10; input(S.TRACE,demo,it) }.filter { it!=0 }
        check(event in events) { "Demo $demo $events" }
    }
    input(S.RESET_MOTION)
    input(S.HOME)
    // Synthetic moving formants exercise VAD and KWS, not real-world accuracy.
    fun signal(mode:Int,shift:Int=0):Int {
        repeat(110) { block ->
            val samples=ShortArray(320) { i ->
                if(block !in 10..54) 0 else {
                    val time=(block*320+i)/16000.0
                    val f=intArrayOf(310,600,275,480,330,700,390,440,260)[(block-10)/5]+shift
                    ((0.60+0.38*sin(time*40))*(
                        8000*sin(time*f*2*PI)+3300*sin(time*f*4*PI)+1800*sin(time*(f+1700)*2*PI)
                    )).toInt().toShort()
                }
            }
            t+=20
            val result=S.sample(samples,mode,t)
            if(result!=0) return result
        }
        return 0
    }
    check(signal(S.LISTENING)==52)
    val pcm=checkNotNull(S.take())
    check(pcm.size in 4000..128000 && S.take()==null)
    check(frame(S.SPEAKING,pcm)!=home)
    input(S.POWER,0,30)
    check(!S.delivery(sky,t))
    check(signal(S.READY)==0)
    input(S.POWER,1,85)
    check(signal(S.READY) in 50..51)
    check(S.profile(null))
    input(S.PITCH,1)
    for(i in 0..2) {
        val result=signal(S.LEARNING,i*2)
        check(result==if(i==2) 54 else 53) { "Training $i $result / " + status()[17] }
    }
    val bank=checkNotNull(S.exportProfile())
    check(!S.profile(bank.copyOf(4)) && S.profile(bank))
    check(status()[19]==2)
    check(signal(S.READY,1)==50)
    check(input(S.FEEDBACK,0)==1 && input(S.FEEDBACK,0)==0)
    input(S.MUTE)
    check(signal(S.LISTENING)==0)
    input(S.DISPOSE)
    check(S.exportProfile()==null)
    println("JNI 466x466 • 30 poses • gestures/buttons/motion • PCM/VAD/KWS • privacy • OK")
}
