package xyz.bauber.codol

import android.Manifest
import android.app.*
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.media.AudioManager
import android.media.Ringtone
import android.media.RingtoneManager
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.KeyEvent

/** Owned by the process only while a user-authorized USB session exists.
 * The service never scans, pairs, opens a socket or reconnects on its own. */
internal object Desk {
    private var link: BoardLink? = null
    var ready = false
        private set
    var notices = false
        private set
    var controls = false
        private set
    val enabled get() = notices || controls
    var events = false
    var metrics: Metrics? = null
        private set
    var onMetrics: ((Metrics) -> Unit)? = null
    var onDraft: ((Candidate) -> Unit)? = null
    var onProfile: ((Profile) -> Unit)? = null
    private var tone: Ringtone? = null
    private val handler = Handler(Looper.getMainLooper())
    private var nextRing = 0L

    private fun silence() {
        handler.removeCallbacksAndMessages(null)
        runCatching { tone?.stop() }
        tone = null
    }

    private fun control(app: Context, event: Int) {
        if (!controls || !ready || event == 0) return
        if (!canNotify(app)) { close(); return }
        runCatching {
            if (event == 4) {
                val now = SystemClock.elapsedRealtime()
                if (now < nextRing) return
                nextRing = now + 15_000
                val uri = RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE)
                tone = RingtoneManager.getRingtone(app,uri)
                handler.postDelayed({ silence() },8_000)
                tone?.play()
                return
            }
            val key = when (event) {
                1 -> KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE
                2 -> KeyEvent.KEYCODE_MEDIA_PREVIOUS
                3 -> KeyEvent.KEYCODE_MEDIA_NEXT
                else -> return
            }
            val manager = app.getSystemService(AudioManager::class.java)
            manager.dispatchMediaKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, key))
            manager.dispatchMediaKeyEvent(KeyEvent(KeyEvent.ACTION_UP, key))
        }
    }
    var status = "Sin conexión"
        private set
    var onStatus: ((String) -> Unit)? = null
    var onCheck: ((String) -> Unit)? = null
    var onReady: ((Boolean) -> Unit)? = null

    fun board(context: Context): BoardLink {
        val app = context.applicationContext
        return link ?: BoardLink(app, {
            status = it
            onStatus?.invoke(it)
        }, { code ->
            onCheck?.invoke(code) ?: link?.disconnect()
        }, { verified ->
            ready = verified
            if (!verified) {
                metrics = null
                events = false
                disable(app)
            }
            onReady?.invoke(verified)
        }, { sample ->
            metrics = sample
            control(app,sample.event)
            onMetrics?.invoke(sample)
        }, { draft -> onDraft?.invoke(draft) }, { profile -> onProfile?.invoke(profile) }).also { link = it }
    }

    fun canNotify(ctx: Context): Boolean {
        val notifications = ctx.getSystemService(NotificationManager::class.java)
        return (Build.VERSION.SDK_INT < 33 ||
            ctx.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) &&
            notifications.areNotificationsEnabled() &&
            notifications.getNotificationChannel(AlertService.CHANNEL)?.importance != NotificationManager.IMPORTANCE_NONE
    }

    fun configure(ctx: Context, alerts: Boolean = notices, media: Boolean = controls): Boolean {
        if (!alerts && !media) { disable(ctx); return true }
        if (!ready || !canNotify(ctx) || (alerts && (!NotificationRelay.isGranted(ctx) ||
            NotificationRelay.allowed(ctx).isEmpty()))) return false
        if (!enabled && runCatching {
                ctx.startForegroundService(Intent(ctx, AlertService::class.java))
            }.getOrNull() == null) return false
        if (notices && !alerts) link?.send(Wire.clear())
        if (!media) silence()
        controls = media
        notices = alerts
        return true
    }

    fun disable(ctx: Context) {
        if (!enabled) return
        notices = false
        controls = false
        silence()
        if (ready) link?.send(Wire.clear())
        ctx.stopService(Intent(ctx, AlertService::class.java))
    }

    fun close() { link?.disconnect() }
}

class AlertService : Service() {
    companion object {
        const val CHANNEL = "codol_usb"
        private const val STOP = "xyz.bauber.codol.DISCONNECT"
    }
    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == STOP || !Desk.enabled || !Desk.ready) {
            if (intent?.action == STOP) Desk.close()
            stopSelf()
            return START_NOT_STICKY
        }
        try {
            val manager = getSystemService(NotificationManager::class.java)
            manager.createNotificationChannel(NotificationChannel(CHANNEL, "Còdol por USB", NotificationManager.IMPORTANCE_LOW))
            val immutable = PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
            val show = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), immutable)
            val end = PendingIntent.getService(this, 1, Intent(this, AlertService::class.java).setAction(STOP), immutable)
            val banner = Notification.Builder(this, CHANNEL)
                .setContentTitle("Còdol conectado")
                .setContentText("Enlace USB activo con Còdol")
                .setSmallIcon(R.drawable.ic_codol)
                .setOngoing(true).setOnlyAlertOnce(true).setContentIntent(show)
                .addAction(Notification.Action.Builder(null, "Desconectar", end).build())
                .build()
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(175,banner,ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
            else startForeground(175,banner)
            NotificationRelay.signal = { app, email ->
                if (Desk.notices && Desk.ready) {
                    if (!Desk.canNotify(this) || !NotificationRelay.isGranted(this)) Desk.close()
                    else if (app == null) Desk.board(this).send(Wire.clear())
                    else {
                        val locked = getSystemService(KeyguardManager::class.java)?.isDeviceLocked != false
                        // No sender, content, identifiers, times or reply tokens.
                        val event = if (!locked && email && Desk.events && Desk.board(this).version in 2..3)
                            listOf(OsWire.event(3)) else emptyList()
                        Desk.board(this).send(Wire.alert(app, locked)+event)
                    }
                }
            }
        } catch (_: RuntimeException) {
            Desk.close()
            stopSelf()
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        NotificationRelay.signal = null
        if (Desk.enabled) Desk.close()
        super.onDestroy()
    }
}
