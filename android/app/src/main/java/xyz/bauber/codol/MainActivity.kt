package xyz.bauber.codol

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.Settings
import android.text.InputFilter
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.widget.*
import java.util.Locale
import java.util.concurrent.Executors

/** The S3 owns the display and input. This activity only supplies small data packets. */
class MainActivity : Activity() {
    private val night = Color.rgb(16, 22, 34)
    private val surface = Color.rgb(26, 36, 52)
    private val soft = Color.rgb(43, 58, 76)
    private val paper = Color.rgb(245, 248, 255)
    private val muted = Color.rgb(181, 199, 215)
    private val mint = Color.rgb(131, 229, 205)
    private val peach = Color.rgb(255, 202, 158)
    private val handler = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private lateinit var link: BoardLink
    private lateinit var state: TextView
    private lateinit var city: EditText
    private lateinit var report: TextView
    private lateinit var place: TextView
    private lateinit var stats: TextView
    private lateinit var inbox: TextView
    private lateinit var apps: TextView
    private lateinit var update: Button
    private lateinit var showReport: Button
    private lateinit var share: Button
    private lateinit var reply: Button
    private lateinit var demo: Button
    private lateinit var alerts: CheckBox
    private lateinit var refresh: CheckBox
    private var codeDialog: AlertDialog? = null
    private var resumed = false
    private var connected = false
    private var syncing = false
    private var last: Conditions? = null
    private var measured = 0L
    private var binding = false
    private var session = 0
    private val refreshTask = Runnable { if (connected && resumed && refresh.isChecked) loadWeather(true) }

    private fun dp(value: Int) = (value * resources.displayMetrics.density + 0.5f).toInt()
    private fun shape(color: Int, radius: Int) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(radius).toFloat()
    }
    private fun box() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
    private fun LinearLayout.put(view: View, gap: Int = 0) {
        addView(view, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(gap) })
    }
    private fun LinearLayout.card(): LinearLayout {
        val section = box().apply {
            background = shape(surface, 24)
            setPadding(dp(20),dp(18),dp(20),dp(20))
        }
        put(section, 16)
        return section
    }
    private fun LinearLayout.label(value: String, size: Int = 15, color: Int = muted,
                                   bold: Boolean = false, gap: Int = 8): TextView =
        TextView(context).also {
            it.text = value
            it.textSize = size.toFloat()
            it.setTextColor(color)
            if (bold) it.typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            it.setLineSpacing(dp(2).toFloat(), 1f)
            put(it, gap)
        }
    private fun LinearLayout.action(value: String, primary: Boolean = false, click: () -> Unit): Button =
        Button(context).also { b ->
            b.isAllCaps = false
            b.text = value
            b.textSize = 16f
            b.setTextColor(if (primary) night else paper)
            b.background = RippleDrawable(ColorStateList.valueOf(0x33FFFFFF),
                shape(if (primary) mint else soft, 17), null)
            b.minimumHeight = dp(50)
            b.setOnClickListener { click() }
            put(b, 12)
        }
    private fun LinearLayout.option(value: String) = CheckBox(context).also {
        it.text = value
        it.setTextColor(paper)
        it.textSize = 14f
        it.minHeight = dp(48)
        it.isSaveEnabled = false
        put(it, 6)
    }
    private fun input(label: String) = EditText(this).apply {
        hint = label
        setTextColor(paper)
        setHintTextColor(muted)
        setPadding(dp(15),dp(12),dp(15),dp(12))
        background = shape(night, 14)
        minHeight = dp(50)
        isSaveEnabled = false
        imeOptions = EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING
    }
    private fun View.active(yes: Boolean) {
        isEnabled = yes
        alpha = if (yes) 1f else .45f
    }
    private fun View.visible(yes: Boolean) { visibility = if (yes) View.VISIBLE else View.GONE }
    private fun say(value: String) = Toast.makeText(this, value, Toast.LENGTH_LONG).show()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        val scroll = ScrollView(this).apply { setBackgroundColor(night) }
        val root = box()
        scroll.addView(root)
        scroll.setOnApplyWindowInsetsListener { _, insets ->
            @Suppress("DEPRECATION")
            if (Build.VERSION.SDK_INT >= 30) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars() or
                    WindowInsets.Type.displayCutout() or WindowInsets.Type.ime())
                scroll.setPadding(bars.left,bars.top,bars.right,bars.bottom)
            } else scroll.setPadding(0,insets.systemWindowInsetTop,0,insets.systemWindowInsetBottom)
            insets
        }
        root.setPadding(dp(18),dp(14),dp(18),dp(30))
        val top = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        val title = box()
        title.label("Mi Còdol", 32, paper, true, 0)
        title.label("AMOLED 1.75C   /   ESP32-S3", 12, mint, true, 3)
        top.addView(title, LinearLayout.LayoutParams(0,-2,1f))
        val icon = ImageView(this).apply {
            setImageResource(R.drawable.pelusa)
            background = shape(surface, 38)
        }
        top.addView(icon, dp(76), dp(76))
        root.put(top)
        with(root.card()) {
            state = label("Sin conexión", 20, paper, true, 0)
            label("Conecta la placa por USB. Mantén PWR unos 2,5 s y suelta cuando vayas a vincularla.")
            val row = LinearLayout(context)
            val connect = row.action("Conectar", true) { connectBoard() }
            val stop = row.action("Desconectar") { link.disconnect() }
            listOf(connect, stop).forEachIndexed { index, b ->
                b.layoutParams = LinearLayout.LayoutParams(0,-2,1f).apply {
                    if (index == 1) marginStart = dp(8)
                }
            }
            put(row, 14)
            demo = action("Probar aviso en la placa") {
                send(Wire.notice("DEMO", "PELUSA", "El enlace funciona. Toca para cerrar."))
            }
        }
        with(root.card()) {
            label("El tiempo", 22, paper, true, 0)
            city = input("Ciudad, país").apply {
                setSingleLine()
                filters = arrayOf(InputFilter.LengthFilter(84))
                setText(getPreferences(MODE_PRIVATE).getString("city", "Barcelona, ES"))
                imeOptions = imeOptions or EditorInfo.IME_ACTION_SEARCH
                setOnEditorActionListener { _, action, _ ->
                    if (action == EditorInfo.IME_ACTION_SEARCH) { loadWeather(); true } else false
                }
            }
            put(city, 12)
            update = action("Consultar el tiempo") { loadWeather() }
            place = label("Busca una ciudad para ver el parte. No usamos el GPS.", 14)
            report = label("", 27, paper, true, 4)
            stats = label("", 15, muted, false, 4)
            showReport = action("Mostrar en Còdol", true) {
                val w = last
                if (w == null || SystemClock.elapsedRealtime() - measured >= 15 * 60_000L)
                    say("Actualiza el parte antes de mostrarlo.")
                else send(listOf(Wire.sky(w, true)))
            }
            refresh = option("Actualizar la última ciudad consultada cada 15 min con la app abierta")
            refresh.setOnCheckedChangeListener { _, on ->
                handler.removeCallbacks(refreshTask)
                if (on && connected && resumed) loadWeather(true)
            }
            label("Datos de Open-Meteo y GeoNames · open-meteo.com", 12, mint)
        }
        with(root.card()) {
            label("Avisos y correo", 22, paper, true, 0)
            apps = label("")
            action("Elegir aplicaciones") { selectApps() }
            action("Acceso a notificaciones") {
                AlertDialog.Builder(this@MainActivity)
                    .setTitle("Permiso de Android")
                    .setMessage("Android concede acceso general a los avisos. Mi Còdol filtra las aplicaciones elegidas y conserva solo el último aviso compatible durante dos minutos. Puedes revocar el permiso en Ajustes.")
                    .setNegativeButton("Cancelar", null)
                    .setPositiveButton("Abrir ajustes") { _, _ ->
                        runCatching { startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) }
                            .onFailure { say("Abre el acceso a notificaciones en Ajustes.") }
                    }.show()
            }
            alerts = option("Mantener avisos al guardar el móvil")
            label("Mientras dure el enlace, Android mantendrá una notificación activa. En la placa aparecerá el nombre de la app. Si el móvil está bloqueado, solo verás «Nuevo aviso».", 13)
            alerts.setOnCheckedChangeListener { _, on ->
                if (!binding) {
                    if (!on) Desk.disable(this@MainActivity)
                    else if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                        requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 176)
                    } else startAlerts()
                }
            }
            inbox = label("", 16, paper)
            share = action("Revisar para mostrar en Còdol", true) { reviewNotice() }
            reply = action("Responder desde Android") { compose() }
            action("Descartar aviso") {
                NotificationRelay.clear()
                if (connected) link.send(Wire.clear())
            }
            label("El contenido solo se muestra en la placa después de revisarlo. Las respuestas se confirman aquí.", 13, peach)
        }
        setContentView(scroll)
        link = Desk.board(this)
        connected = Desk.ready
        state.text = Desk.status
        Desk.onStatus = { state.text = it }
        Desk.onCheck = { checkCode(it) }
        Desk.onReady = { ready ->
            connected = ready
            if (!ready) {
                ++session
                codeDialog?.dismiss()
                codeDialog = null
                alerts.isChecked = false
                refresh.isChecked = false
            }
            updateUi()
        }
        updateUi()
    }

    private fun startAlerts() {
        if (!Desk.start(this)) say("Activa las notificaciones de Mi Còdol y el acceso a avisos en Ajustes.")
        updateUi()
    }

    private fun connectBoard() {
        val permissions = if (Build.VERSION.SDK_INT >= 31)
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        if (permissions.any { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED })
            requestPermissions(permissions, 175)
        else link.connect()
    }
    override fun onRequestPermissionsResult(code: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(code, permissions, results)
        if (code == 176) {
            if (results.firstOrNull() == PackageManager.PERMISSION_GRANTED && connected) startAlerts()
            else updateUi()
            return
        }
        if (code != 175) return
        if (results.isNotEmpty() && results.all { it == PackageManager.PERMISSION_GRANTED }) link.connect()
        else state.text = "Falta permiso para buscar la placa"
    }

    private fun checkCode(code: String) {
        if (isFinishing || isDestroyed) return
        codeDialog?.dismiss()
        codeDialog = AlertDialog.Builder(this)
            .setTitle("Comprueba el código  $code")
            .setMessage("¿Aparece este mismo número en tu Còdol? Si no coincide, cancela.")
            .setPositiveButton("Coincide") { _, _ -> link.confirm() }
            .setNegativeButton("Cancelar") { _, _ -> link.disconnect() }
            .setOnCancelListener { link.disconnect() }.show()
    }

    private fun send(bytes: List<ByteArray>) {
        if (!resumed || !connected || !link.send(bytes)) say("Conecta la placa y vuelve a intentarlo.")
    }

    private fun loadWeather(automatic: Boolean = false) {
        if (syncing) return
        val query = if (automatic) getPreferences(MODE_PRIVATE).getString("city", null)
            ?: city.text.toString().trim() else city.text.toString().trim()
        val epoch = session
        val sync = automatic && refresh.isChecked
        syncing = true
        update.active(false)
        place.text = "Consultando Open-Meteo…"
        last = null
        report.text = ""
        stats.text = ""
        updateUi()
        worker.execute {
            val result = runCatching { Weather.fetch(query) }
            runOnUiThread {
                if (isDestroyed || isFinishing) return@runOnUiThread
                syncing = false
                update.active(true)
                result.onSuccess { w ->
                    last = w
                    measured = SystemClock.elapsedRealtime()
                    getPreferences(MODE_PRIVATE).edit().putString("city",query).apply()
                    place.text = "%s  ·  %02d:%02d".format(Locale.ROOT, w.place, w.hour, w.minute)
                    report.text = "${w.temp}°  ${w.description}"
                    stats.text = "Sensación de ${w.feels} °C   ·   ${w.humidity} % de humedad\n" +
                        "%.1f mm en 15 min   ·   %d km/h".format(Locale.getDefault(), w.rain10/10.0, w.wind)
                    if ((sync || !automatic) && epoch == session && resumed && connected && refresh.isChecked)
                        send(listOf(Wire.sky(w,false)))
                }.onFailure { place.text = "No se pudo consultar la ciudad. Revisa la conexión, el nombre y la hora." }
                updateUi()
                handler.removeCallbacks(refreshTask)
                if (connected && resumed && refresh.isChecked) handler.postDelayed(refreshTask, 15 * 60_000L)
            }
        }
    }

    private fun selectApps() {
        val launcher = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
        val chosen = NotificationRelay.allowed(this).toMutableSet()
        @Suppress("DEPRECATION")
        val packages = packageManager.queryIntentActivities(launcher, 0)
            .associate { it.activityInfo.packageName to it.loadLabel(packageManager).toString() }
        val keys = (packages.keys + chosen).filter { it != packageName }.sortedBy { packages[it] ?: it }
        val labels = keys.map { (packages[it] ?: it) + "\n" + it }.toTypedArray()
        AlertDialog.Builder(this).setTitle("Permitir avisos de")
            .setMultiChoiceItems(labels, BooleanArray(keys.size) { keys[it] in chosen }) { _, index, allow ->
                if (allow) chosen.add(keys[index]) else chosen.remove(keys[index])
            }
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Guardar") { _, _ ->
                val old = NotificationRelay.allowed(this)
                (old - chosen).forEach { NotificationRelay.allow(this,it,false) }
                (chosen - old).forEach { NotificationRelay.allow(this,it,true) }
                updateUi()
            }.show()
    }

    private fun updateUi() {
        val notice = if (resumed) NotificationRelay.latest(this) else null
        val granted = NotificationRelay.isGranted(this)
        val count = NotificationRelay.allowed(this).size
        apps.text = (if (granted) "Acceso activo" else "Acceso desactivado") + "   ·   $count apps elegidas"
        inbox.text = notice?.let { "${it.app} · ${it.title}\n${it.text}" } ?: "Sin avisos recientes"
        share.visible(notice != null)
        share.active(connected)
        reply.visible(notice?.canReply == true)
        if (Desk.enabled && (!granted || count == 0 || !Desk.canNotify(this))) Desk.disable(this)
        binding = true
        alerts.isChecked = Desk.enabled
        binding = false
        alerts.active(connected && granted && count > 0)
        demo.visible(connected)
        refresh.active(connected && last != null && !syncing || refresh.isChecked)
        showReport.visible(last != null)
        showReport.active(connected)
        report.visible(last != null)
        stats.visible(last != null)
    }

    private fun reviewNotice() {
        val n = NotificationRelay.latest(this) ?: return
        val epoch = session
        val preview = Wire.preview(n.app,n.title,n.text).joinToString("\n") { it.trimEnd() }
        AlertDialog.Builder(this).setTitle("Visible durante 10 s").setMessage(preview)
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Mostrar") { _, _ ->
                if (epoch == session && n.id == NotificationRelay.latest(this)?.id)
                    send(Wire.notice(n.app,n.title,n.text))
                else say("Ha cambiado el aviso o el enlace. Vuelve a revisarlo.")
            }.secure()
    }

    private fun compose() {
        val n = NotificationRelay.latest(this)?.takeIf { it.canReply } ?: return
        val edit = input("Escribe tu respuesta").apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES or
                InputType.TYPE_TEXT_FLAG_MULTI_LINE
            filters = arrayOf(InputFilter.LengthFilter(500))
        }
        AlertDialog.Builder(this).setTitle(n.title).setMessage(n.app + "\n" + n.text)
            .setView(edit).setNegativeButton("Cancelar",null)
            .setPositiveButton("Revisar") { _, _ ->
                val text = edit.text.toString()
                if (!NotificationPolicy.validReply(text)) say("Revisa el texto de la respuesta.")
                else AlertDialog.Builder(this).setTitle("Enviar mediante ${n.app}")
                    .setMessage("${n.title}\n${n.text}\n\nTu respuesta\n$text")
                    .setNegativeButton("Cancelar",null)
                    .setPositiveButton("Enviar") { _, _ ->
                        if (resumed) say(NotificationRelay.confirmReply(this,n.id,text))
                    }.secure()
            }.secure()
    }

    private var sensitive: AlertDialog? = null
    private fun AlertDialog.Builder.secure() {
        sensitive = create().also {
            it.window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
            it.show()
        }
    }

    override fun onResume() {
        super.onResume()
        resumed = true
        NotificationRelay.observe {
            sensitive?.dismiss()
            updateUi()
        }
        updateUi()
    }

    override fun onPause() {
        resumed = false
        NotificationRelay.observe(null)
        super.onPause()
    }

    override fun onStop() {
        handler.removeCallbacks(refreshTask)
        sensitive?.dismiss()
        sensitive = null
        // The system PIN activity can cover us while establishing the bond.
        refresh.isChecked = false
        if ((connected && !Desk.enabled) || codeDialog?.isShowing == true) link.disconnect()
        inbox.text = ""
        super.onStop()
    }

    override fun onDestroy() {
        handler.removeCallbacksAndMessages(null)
        worker.shutdownNow()
        codeDialog?.dismiss()
        Desk.onStatus = null
        Desk.onCheck = null
        Desk.onReady = null
        if (!Desk.enabled) link.disconnect()
        super.onDestroy()
    }
}
