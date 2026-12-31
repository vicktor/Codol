package xyz.bauber.codol

/** Main-thread access to the single virtual board in cpp/simulator.c.
 * No Android imports, so the exact JNI boundary is also tested on the JVM.
 */
internal object SimNative {
    init { System.loadLibrary("codol_sim") }
    const val REST=0
    const val READY=1
    const val LISTENING=2
    const val THINKING=3
    const val SPEAKING=4
    const val LEARNING=5
    const val TICK=0
    const val TOUCH=1
    const val BUTTON=2
    const val MOTION=3
    const val TRACE=4
    const val HOME=5
    const val POWER=6
    const val POSE=7
    const val WEATHER=8
    const val MUTE=9
    const val RESET_MOTION=10
    const val RESET_AUDIO=11
    const val ONLINE=12
    const val DIAG=13
    const val FEEDBACK=14
    const val DISPOSE=15
    const val START_TRACE=16
    const val CLEAR_PCM=17
    const val PITCH=18
    const val LIFE_STATE=19

    external fun init(prefs:ByteArray, zone:Int, now:Int, epoch:Int, kind:Int, fur:Int, accent:Int):Boolean
    external fun input(cmd:Int, a:Int, b:Int, c:Int, now:Int):Int
    external fun status(state:IntArray)
    external fun delivery(data:ByteArray, now:Int):Boolean
    external fun note(text:ByteArray, now:Int)
    external fun profile(data:ByteArray?):Boolean
    external fun exportProfile():ByteArray?
    external fun sample(pcm:ShortArray, mode:Int, now:Int):Int
    external fun take():ShortArray?
    external fun render(dest:ShortArray, now:Int, mode:Int, elapsed:Int,
                        sound:ShortArray?, offset:Int, listening:Boolean):Boolean
}
