package xyz.bauber.codol

import android.annotation.SuppressLint
import android.content.Context
import android.media.*
import android.os.Handler
import android.os.Process
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicInteger

/** Audio devices are half duplex. The read loop is serialized and each queued
 * 20 ms frame belongs to exactly one session. Never keep a microphone running
 * in another activity or feed an old question into a new one. */
internal class SimAudio(context:Context, private val main:Handler) {
    private val worker=Executors.newSingleThreadExecutor()
    private val manager=context.getSystemService(AudioManager::class.java)
    private var focus:AudioFocusRequest?=null
    private var player:AudioTrack?=null
    private var tone:ToneGenerator?=null
    private val active=AtomicInteger()
    var recording=false
        private set
    val position get()=player?.playbackHeadPosition ?: 0

    fun stop() {
        active.incrementAndGet()
        recording=false
        player?.let { runCatching { it.stop() }; it.release() }
        player=null
        tone?.release()
        tone=null
        focus?.let { manager.abandonAudioFocusRequest(it) }
        focus=null
    }
    fun close() { stop(); worker.shutdownNow() }

    @SuppressLint("MissingPermission") // The activity requests RECORD_AUDIO before opening this session.
    fun listen(deliver:(ShortArray)->Unit, failed:()->Unit) {
        stop()
        recording=true
        val ticket=active.get()
        worker.execute {
            Process.setThreadPriority(Process.THREAD_PRIORITY_AUDIO)
            var capture:AudioRecord?=null
            val pending=AtomicInteger()
            try {
                if(ticket!=active.get()) return@execute
                val mono=AudioFormat.CHANNEL_IN_MONO
                val pcm=AudioFormat.ENCODING_PCM_16BIT
                val minimum=AudioRecord.getMinBufferSize(16000,mono,pcm)
                check(minimum>0)
                val recorder=AudioRecord(MediaRecorder.AudioSource.VOICE_RECOGNITION,
                    16000,mono,pcm,maxOf(minimum,6400))
                capture=recorder
                if(ticket!=active.get()) return@execute
                recorder.startRecording()
                check(recorder.recordingState==AudioRecord.RECORDSTATE_RECORDING)
                while(ticket==active.get()) {
                    val frame=ShortArray(320)
                    var offset=0
                    while(offset<frame.size && ticket==active.get()) {
                        val n=recorder.read(frame,offset,frame.size-offset,AudioRecord.READ_BLOCKING)
                        check(n>0)
                        offset+=n
                    }
                    if(ticket!=active.get()) break
                    check(pending.incrementAndGet()<=15) // stop safely instead of growing a delayed audio queue
                    main.post {
                        pending.decrementAndGet()
                        try { if(ticket==active.get()) deliver(frame) } finally { frame.fill(0) }
                    }
                }
            } catch(_:Exception) {
                main.post { if(ticket==active.get()) { stop(); failed() } }
            } finally {
                capture?.let { runCatching { it.stop() }; it.release() }
            }
        }
    }

    fun beep(volume:Int) {
        if(volume==0) return
        tone?.release()
        tone=runCatching { ToneGenerator(AudioManager.STREAM_MUSIC,volume/2) }.getOrNull()
        tone?.startTone(ToneGenerator.TONE_PROP_BEEP,90)
    }

    fun play(samples:ShortArray, volume:Int, lost:()->Unit):Boolean {
        stop()
        val ticket=active.get()
        return runCatching {
            val attributes=AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build()
            val request=AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT)
                .setAudioAttributes(attributes)
                .setOnAudioFocusChangeListener({ change ->
                    if(change<0 && ticket==active.get()) lost()
                },main).build()
            check(manager.requestAudioFocus(request)==AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
            focus=request
            val format=AudioFormat.Builder().setSampleRate(16000)
                .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()
            val track=AudioTrack.Builder().setAudioAttributes(attributes).setAudioFormat(format)
                .setBufferSizeInBytes(samples.size*2).setTransferMode(AudioTrack.MODE_STATIC).build()
            player=track
            check(track.write(samples,0,samples.size)==samples.size)
            track.setVolume(volume.coerceIn(0,100)/100f)
            track.play()
            true
        }.getOrElse { stop(); false }
    }
}
