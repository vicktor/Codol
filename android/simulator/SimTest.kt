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
    fun status()=IntArray(25).also { S.status(it) }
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
    // Fresh install with no linked account or device. A spontaneous greeting
    // must not suppress the demo notification or consume a touch on Home.
    val noon=1798804800 // 2027-01-01 12:00 UTC
    fun restart(options:ByteArray=prefs) {
        check(S.init(options,0,t,noon,0,0,0))
    }
    fun tick(dt:Int=0,stamp:Int=noon,ready:Int=1):IntArray {
        t+=dt
        input(S.TICK,stamp,ready)
        return status()
    }
    restart()
    check(tick()[23]==1 && frame()!=home)
    val fields="DEMO".padEnd(14)+"LAVADORA".padEnd(22)+"EL CICLO HA ACABADO".padEnd(72)
    val washer=fields.chunked(18).mapIndexed { i,text ->
        byteArrayOf(78,i.toByte())+text.toByteArray()
    }.reduce { a,b -> a+b }
    check(S.delivery(washer,t) && tick()[13]==7 && frame()!=home)
    input(S.HOME)
    repeat(10) {
        input(S.TOUCH,1,240,240)
        for(x in listOf(160,320,160,320,240)) { t+=60; input(S.TOUCH,1,x,240) }
        check(input(S.TOUCH,0,240,240)==2)
    }
    check(status()[21]==8)
    input(S.POWER,0,20)
    val sleeping=tick(50000)
    check(sleeping[21]==8 && sleeping[23]==0)
    input(S.POWER,1,80)
    check(tick(100,ready=2)[23]==0 && status()[21]==8)
    val hug=tick(100)
    check(hug[23]==13 && hug[21]==7)
    input(S.DISPOSE)
    restart()
    input(S.LIFE_STATE,hug[21],hug[22])
    check(status()[21]==7)
    check(tick()[23]==1)
    check(tick(1400)[23]==0)
    // Weather from the existing 20-byte phone packet, then the board's TTL.
    for((feels,effect) in listOf(10 to 1,32 to 2,3 to 3)) {
        val data=sky.copyOf()
        if(effect!=1) { data[1]=0; data[6]=0 }
        data[4]=(100+feels).toByte()
        check(S.delivery(data,t))
        check(tick(45000)[24]==effect && frame()!=home)
    }
    check(tick(1800000)[23]==13 && status()[21]==6)
    // Night is quiet by default. With a custom silent interval, the shared
    // nighttime and morning routines can also run outside it.
    check(tick(45000,noon+11*3600)[23]==0)
    restart(prefs.copyOf().apply { this[13]=2; this[14]=3 })
    tick()
    check(tick(45000,noon+11*3600)[24]==4)
    check(tick(45000,noon+20*3600)[24]==8)
    val birthday=prefs.copyOf().apply { this[15]=1; this[16]=1 }
    restart(birthday)
    tick()
    val party=tick(45000)
    check(party[23]==14 && party[22]==noon/86400)
    restart(birthday)
    input(S.LIFE_STATE,party[21],party[22])
    tick()
    check(tick(45000)[23]!=14)
    restart(prefs.copyOf().apply { this[4]=0 })
    check(tick()[23]==0)
    input(S.DISPOSE)
    println("JNI 466x466 • 30 poses • gestures/buttons/motion • PCM/VAD/KWS • privacy • OK")
    println("USB idle • warmth • weather/expiry • morning/night • birthday • washer demo • OK")
}
