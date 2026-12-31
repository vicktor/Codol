package xyz.bauber.codol

import android.app.KeyguardManager
import android.app.Notification
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.RemoteInput
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.Process
import android.os.SystemClock
import android.provider.Settings
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.security.SecureRandom
import java.text.Normalizer

/** Local only. The activity must review the notice and obtain consent before sharing it. */
class NotificationRelay : NotificationListenerService() {
    class Notice internal constructor(
        val id: Int,
        val pkg: String,
        val app: String,
        val title: String,
        val text: String,
        val canReply: Boolean,
        val expiresAt: Long // SystemClock.elapsedRealtime()
    )

    private class Reply(val target: PendingIntent, val input: RemoteInput)
    private class Entry(val key: String, val posted: Long, val notice: Notice, val reply: Reply?)
    private var connectedAt = 0L

    override fun onListenerConnected() {
        // Never import the notification history when the user grants access.
        connectedAt = System.currentTimeMillis()
        service = this
        clear()
    }

    override fun onListenerDisconnected() {
        if (service === this) {
            service = null
            clear()
        }
    }

    override fun onDestroy() {
        if (service === this) {
            service = null
            clear()
        }
        super.onDestroy()
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        if (service === this && current?.key == sbn.key) clear()
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (service !== this) return
        // A replacement may be secret or belong to another conversation under the same key.
        val replacing = current?.key == sbn.key
        val entry = runCatching { extract(sbn) }.getOrNull()
        if (entry == null) {
            if (replacing) clear()
            return
        }
        current = entry
        signal?.invoke(entry.notice.app,sbn.notification.category==Notification.CATEGORY_EMAIL)
        main.removeCallbacks(expire)
        main.postDelayed(expire, (entry.notice.expiresAt - SystemClock.elapsedRealtime()).coerceAtLeast(0))
        changed?.invoke()
    }

    private fun extract(sbn: StatusBarNotification): Entry? {
        val pkg = sbn.packageName
        if (pkg == packageName || sbn.user != Process.myUserHandle() || pkg !in allowed(this)) return null
        val remaining = NotificationPolicy.remaining(sbn.postTime, connectedAt, System.currentTimeMillis())
        if (remaining == 0L) return null
        val expiresAt = SystemClock.elapsedRealtime() + remaining
        val n = sbn.notification
        if (sbn.isOngoing || n.visibility == Notification.VISIBILITY_SECRET ||
            n.flags and (Notification.FLAG_GROUP_SUMMARY or Notification.FLAG_FOREGROUND_SERVICE) != 0 ||
            n.category !in categories) return null
        if (Build.VERSION.SDK_INT >= 31 && n.actions.orEmpty().any { it.isAuthenticationRequired }) return null

        val extras = n.extras ?: return null
        fun field(key: String) = extras.getCharSequence(key)?.toString().orEmpty()
        val title = field(Notification.EXTRA_TITLE)
        val text = field(Notification.EXTRA_TEXT)
        if (title.isBlank() && text.isBlank()) return null
        val app = runCatching {
            packageManager.getApplicationLabel(packageManager.getApplicationInfo(pkg, 0)).toString()
        }.getOrDefault(pkg)
        // Inspect before clipping. Never copy full conversations, attachments or links from actions.
        if (!NotificationPolicy.safe(pkg, app, title, text, field(Notification.EXTRA_BIG_TEXT),
                field(Notification.EXTRA_SUB_TEXT), field(Notification.EXTRA_SUMMARY_TEXT))) return null
        val reply = replyAction(sbn)
        val notice = Notice(
            random.nextInt(Int.MAX_VALUE) + 1, pkg, NotificationPolicy.preview(app, 48),
            NotificationPolicy.preview(title, 96), NotificationPolicy.preview(text, 300),
            reply != null, expiresAt
        )
        return Entry(sbn.key, sbn.postTime, notice, reply)
    }

    private fun replyAction(sbn: StatusBarNotification): Reply? {
        return sbn.notification.actions.orEmpty().mapNotNull { action ->
            val target = action.actionIntent ?: return@mapNotNull null
            if (target.creatorPackage != sbn.packageName ||
                (Build.VERSION.SDK_INT >= 29 && target.creatorUid != sbn.uid) ||
                (Build.VERSION.SDK_INT >= 31 &&
                    (action.isAuthenticationRequired || target.isImmutable || target.isActivity))) return@mapNotNull null
            val semantic = if (Build.VERSION.SDK_INT >= 28) action.semanticAction else 0
            if (semantic != Notification.Action.SEMANTIC_ACTION_REPLY &&
                (semantic != Notification.Action.SEMANTIC_ACTION_NONE ||
                    action.title.toString().trim().lowercase() !in replyNames)) return@mapNotNull null
            val input = action.remoteInputs?.singleOrNull() ?: return@mapNotNull null
            if (!input.allowFreeFormInput || input.isDataOnly || input.resultKey.isBlank()) return@mapNotNull null
            Reply(target, input)
        }.singleOrNull()
    }

    private fun stillActive(entry: Entry, reply: Reply): Boolean = runCatching {
        val active = getActiveNotifications(arrayOf(entry.key))?.singleOrNull() ?: return false
        if (active.postTime != entry.posted || active.packageName != entry.notice.pkg ||
            active.user != Process.myUserHandle() || active.notification.visibility == Notification.VISIBILITY_SECRET) {
            return false
        }
        val fresh = replyAction(active) ?: return false
        fresh.target == reply.target && fresh.input.resultKey == reply.input.resultKey
    }.getOrDefault(false)

    /** Listener callbacks, UI access and confirmation are serialized on the main thread. */
    companion object {
        private val categories = setOf(null, Notification.CATEGORY_MESSAGE, Notification.CATEGORY_EMAIL,
            Notification.CATEGORY_SOCIAL, Notification.CATEGORY_EVENT, Notification.CATEGORY_REMINDER)
        private val replyNames = setOf("reply", "responder", "contestar", "respondre")
        private val random = SecureRandom()
        private val main = Handler(Looper.getMainLooper())
        private val expire = Runnable { clear() }
        internal var signal: ((String?,Boolean) -> Unit)? = null
        private var changed: (() -> Unit)? = null
        private var current: Entry? = null
        private var service: NotificationRelay? = null

        fun observe(listener: (() -> Unit)?) {
            changed = listener
        }

        fun isGranted(context: Context): Boolean = runCatching {
            val name = ComponentName(context, NotificationRelay::class.java)
            if (Build.VERSION.SDK_INT >= 27) {
                context.getSystemService(NotificationManager::class.java)?.isNotificationListenerAccessGranted(name) == true
            } else {
                Settings.Secure.getString(context.contentResolver, "enabled_notification_listeners")
                    ?.split(':')?.any { ComponentName.unflattenFromString(it) == name } == true
            }
        }.getOrDefault(false)

        private fun preferences(context: Context) =
            context.getSharedPreferences("notification_permissions", Context.MODE_PRIVATE)

        fun allowed(context: Context): Set<String> =
            preferences(context).getStringSet("allowed", emptySet()).orEmpty().toSet()

        fun allow(context: Context, pkg: String, enabled: Boolean) {
            if (pkg.isBlank() || pkg == context.packageName) return
            val apps = allowed(context)
            preferences(context).edit().putStringSet("allowed", if (enabled) apps + pkg else apps - pkg).apply()
            if (!enabled && current?.notice?.pkg == pkg) clear()
        }

        fun clear() {
            if (current == null) return
            current = null
            signal?.invoke(null,false)
            main.removeCallbacks(expire)
            changed?.invoke()
        }

        fun latest(context: Context): Notice? {
            val notice = current?.notice ?: return null
            if (service == null || !isGranted(context) || notice.pkg !in allowed(context) ||
                SystemClock.elapsedRealtime() >= notice.expiresAt) {
                clear()
                return null
            }
            if (context.getSystemService(KeyguardManager::class.java)?.isDeviceLocked != false) return null
            return notice
        }

        /** Call ONLY on the final confirmation button, using exactly the reviewed ID and text. */
        fun confirmReply(context: Context, id: Int, text: String): String {
            val stale = "El aviso ha cambiado o ha caducado. Vuelve a revisarlo."
            if (Looper.myLooper() != Looper.getMainLooper()) return stale
            val notice = latest(context) ?: return stale
            val entry = current ?: return stale
            if (notice.id != id || entry.notice !== notice) return stale
            val reply = entry.reply ?: return "Esta aplicación no admite respuesta directa."
            if (!NotificationPolicy.validReply(text)) return "Revisa la respuesta. Usa entre 1 y 500 caracteres."
            if (service?.stillActive(entry, reply) != true || latest(context) !== notice) {
                if (current === entry) clear()
                return stale
            }
            clear() // Consume before dispatch. No automatic retries, even on failure.
            return try {
                val results = Bundle().apply { putCharSequence(reply.input.resultKey, text) }
                val intent = Intent()
                RemoteInput.addResultsToIntent(arrayOf(reply.input), intent, results)
                if (Build.VERSION.SDK_INT >= 28) RemoteInput.setResultsSource(intent, RemoteInput.SOURCE_FREE_FORM_INPUT)
                reply.target.send(context, 0, intent)
                "Respuesta pasada a la aplicación. Entrega pendiente de verificar."
            } catch (_: Exception) {
                "No se pudo responder. Compruébalo en la aplicación original."
            }
        }
    }
}

/** Conservative heuristics, not a guarantee. A person reviews every outgoing preview. */
internal object NotificationPolicy {
    const val TTL = 120_000L
    private val controls = Regex("""[\p{Cf}\p{Cc}]""")
    private val spaces = Regex("""\s+""")
    private val sensitive = Regex(
        """\b(otp|2fa|mfa|pin|tan|cvv|cvc|iban|bic|password|passcode|secret|token|clave|contraseña|contrasenya|""" +
        """c[oó]digo|codi|code|verific\w*|autentic\w*|authentic\w*|one.time|sign.in|login|""" +
        """pago\w*|pagament\w*|payment\w*|transfer\w*|tarjeta\w*|targeta\w*|card|bizum|paypal|""" +
        """saldo|cuenta|banco|banc|bank|eur|usd|gbp|euros?)\b|\p{Sc}|(?:\p{Nd}[ .-]*){4}"""
    )
    private val financialApp = Regex("""bank|banc|bbva|santander|paypal|bizum|wallet|revolut|pay(?:ment)?s?\b""")

    fun remaining(posted: Long, connected: Long, now: Long): Long {
        if (posted < connected || posted > now || now - posted >= TTL) return 0L
        return TTL - (now - posted)
    }

    fun safe(pkg: String, vararg fields: String): Boolean {
        if (financialApp.containsMatchIn(pkg.lowercase()) || fields.any { it.length > 4096 }) return false
        val normalized = Normalizer.normalize(fields.joinToString(" "), Normalizer.Form.NFKC)
        return !sensitive.containsMatchIn(controls.replace(normalized, "").lowercase())
    }

    fun preview(raw: String, limit: Int): String {
        val clean = spaces.replace(controls.replace(raw, " "), " ").trim()
        return if (clean.length <= limit) clean else clean.take(limit - 1).trimEnd { it.isHighSurrogate() } + "…"
    }

    fun validReply(text: String): Boolean =
        text.length in 1..500 && text.isNotBlank() && !controls.containsMatchIn(text.replace("\n", ""))
}
