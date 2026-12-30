package xyz.bauber.codol

import android.Manifest
import android.app.*
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder

/** Owned by the process only while a user-authorized USB session exists.
 * The service never scans, pairs, opens a socket or reconnects on its own. */
object Desk {
    private var link: BoardLink? = null
    var ready = false
        private set
    var enabled = false
        private set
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
            if (!verified) disable(app)
            onReady?.invoke(verified)
        }).also { link = it }
    }

    fun canNotify(ctx: Context): Boolean {
        val notifications = ctx.getSystemService(NotificationManager::class.java)
        return (Build.VERSION.SDK_INT < 33 ||
            ctx.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) &&
            notifications.areNotificationsEnabled() &&
            notifications.getNotificationChannel(AlertService.CHANNEL)?.importance != NotificationManager.IMPORTANCE_NONE
    }

    fun start(ctx: Context): Boolean {
        if (!ready || !canNotify(ctx) || !NotificationRelay.isGranted(ctx) ||
            NotificationRelay.allowed(ctx).isEmpty()) return false
        enabled = runCatching { ctx.startForegroundService(Intent(ctx, AlertService::class.java)) != null }
            .getOrDefault(false)
        return enabled
    }

    fun disable(ctx: Context) {
        if (!enabled) return
        enabled = false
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
                .setContentText("Avisos activos en la pantalla de Còdol")
                .setSmallIcon(R.drawable.ic_codol)
                .setOngoing(true).setOnlyAlertOnce(true).setContentIntent(show)
                .addAction(Notification.Action.Builder(null, "Desconectar", end).build())
                .build()
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(175,banner,ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
            else startForeground(175,banner)
            NotificationRelay.signal = { app ->
                if (Desk.enabled && Desk.ready) {
                    if (!Desk.canNotify(this) || !NotificationRelay.isGranted(this)) Desk.close()
                    else if (app == null) Desk.board(this).send(Wire.clear())
                    else {
                        val locked = getSystemService(KeyguardManager::class.java)?.isDeviceLocked != false
                        // No sender, content, identifiers, times or reply tokens.
                        Desk.board(this).send(Wire.alert(app, locked))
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
