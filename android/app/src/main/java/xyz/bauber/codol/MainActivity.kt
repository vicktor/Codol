package xyz.bauber.codol

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.app.KeyguardManager
import android.view.inputmethod.InputMethodManager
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
    internal val night = Color.rgb(16, 22, 34)
    internal val surface = Color.rgb(26, 36, 52)
    internal val soft = Color.rgb(43, 58, 76)
    internal val paper = Color.rgb(245, 248, 255)
    internal val muted = Color.rgb(181, 199, 215)
    internal val mint = Color.rgb(131, 229, 205)
    internal val peach = Color.rgb(255, 202, 158)
    internal val handler = Handler(Looper.getMainLooper())
    internal val worker = Executors.newSingleThreadExecutor()
    internal lateinit var link: BoardLink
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
    private lateinit var forecast: LinearLayout
    private lateinit var dictated: Button
    private lateinit var connection: TextView
    private lateinit var device: DevicePanel
    private lateinit var planner: Planner
    private var draft: Candidate? = null
    private var page = 0
    private var interestedId = 0
    internal val os2 get() = connected && link.version in 2..3
    internal val os3 get() = connected && link.version==3
    private lateinit var hub: Hub03
    private lateinit var showSection: (Int) -> Unit
    private var codeDialog: AlertDialog? = null
    internal var resumed = false
    internal var connected = false
    private var syncing = false
    private var last: Conditions? = null
    private var measured = 0L
    private var binding = false
    internal var session = 0
    private val refreshTask = Runnable { if (connected && resumed && refresh.isChecked) loadWeather(true) }

    internal fun dp(value: Int) = (value * resources.displayMetrics.density + 0.5f).toInt()
    internal fun shape(color: Int, radius: Int) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(radius).toFloat()
    }
    internal fun box() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
    internal fun LinearLayout.put(view: View, gap: Int = 0) {
        addView(view, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(gap) })
    }
    internal fun LinearLayout.card(): LinearLayout {
        val section = box().apply {
            background = shape(surface, 24)
            setPadding(dp(20),dp(18),dp(20),dp(20))
        }
        put(section, 16)
        return section
    }
    internal fun LinearLayout.label(value: String, size: Int = 15, color: Int = muted,
                                   bold: Boolean = false, gap: Int = 8): TextView =
        TextView(context).also {
            it.text = value
            it.textSize = size.toFloat()
            it.setTextColor(color)
            if (bold) it.typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            it.setLineSpacing(dp(2).toFloat(), 1f)
            put(it, gap)
        }
    internal fun LinearLayout.action(value: String, primary: Boolean = false, click: () -> Unit): Button =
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
    internal fun LinearLayout.option(value: String) = CheckBox(context).also {
        it.text = value
        it.setTextColor(paper)
        it.textSize = 14f
        it.minHeight = dp(48)
        it.isSaveEnabled = false
        put(it, 6)
    }
    internal fun input(label: String) = EditText(this).apply {
        hint = label
        setTextColor(paper)
        setHintTextColor(muted)
        setPadding(dp(15),dp(12),dp(15),dp(12))
        background = shape(night, 14)
        minHeight = dp(50)
        isSaveEnabled = false
        imeOptions = EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING
    }
    internal fun View.active(yes: Boolean) {
        isEnabled = yes
        alpha = if (yes) 1f else .45f
    }
    internal fun View.visible(yes: Boolean) { visibility = if (yes) View.VISIBLE else View.GONE }
    internal fun say(value: String) = Toast.makeText(this, value, Toast.LENGTH_LONG).show()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        link = Desk.board(this)
        connected = Desk.ready
        device = DevicePanel(this)
        planner = Planner(this)
        hub = Hub03(this)
        val windowBox = box().apply { setBackgroundColor(night) }
        val scroll = ScrollView(this).apply { isFillViewport = true }
        val tabs = HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false }
        val tabBar = LinearLayout(this).apply { setPadding(dp(18), dp(6), dp(18), dp(6)) }
        tabs.addView(tabBar)
        val root = box()
        scroll.addView(root)
        windowBox.setOnApplyWindowInsetsListener { _, insets ->
            @Suppress("DEPRECATION")
            if (Build.VERSION.SDK_INT >= 30) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars() or
                    WindowInsets.Type.displayCutout() or WindowInsets.Type.ime())
                windowBox.setPadding(bars.left,bars.top,bars.right,bars.bottom)
            } else windowBox.setPadding(0,insets.systemWindowInsetTop,0,insets.systemWindowInsetBottom)
            insets
        }
        root.setPadding(dp(16),0,dp(16),dp(26))
        val top = LinearLayout(this).apply {
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(20),dp(10),dp(18),dp(4))
        }
        val title = box()
        title.label("Mi Còdol", 29, paper, true, 0)
        connection = title.label("ESP32-S3   /   OS 0.3", 13, mint, true, 2)
        top.addView(title, LinearLayout.LayoutParams(0,-2,1f))
        val icon = ImageView(this).apply {
            setImageResource(R.drawable.pelusa)
            background = shape(surface, 38)
        }
        top.addView(icon, dp(62), dp(62))
        windowBox.put(top)
        windowBox.put(tabs)
        windowBox.addView(scroll, LinearLayout.LayoutParams(-1,0,1f))
        val pages = List(7) { box().also { root.put(it) } }
        val names = listOf("Inicio","Pelusa","Agenda","Tiempo","Avisos","Sistema","Empremta")
        fun choose(index: Int) {
            page = index
            pages.forEachIndexed { i, body ->
                val selected = index==i
                body.visible(selected)
                val b = tabBar.getChildAt(i) as Button
                b.isSelected = selected
                b.setTextColor(if (selected) night else muted)
                b.background = shape(if (selected) mint else surface, 24)
            }
            val b = tabBar.getChildAt(index)
            tabs.post { tabs.smoothScrollTo(b.left - (tabs.width-b.width)/2, 0) }
            currentFocus?.let {
                getSystemService(InputMethodManager::class.java).hideSoftInputFromWindow(it.windowToken,0)
                it.clearFocus()
            }
            scroll.scrollTo(0,0)
        }
        showSection = ::choose
        names.forEachIndexed { i, name ->
            val b = Button(this).apply {
                text = name
                isAllCaps = false
                minWidth = 0
                minimumWidth = 0
                setPadding(dp(17),0,dp(17),0)
                textSize = 15f
                setOnClickListener { choose(i) }
            }
            tabBar.addView(b, LinearLayout.LayoutParams(-2,dp(48)).apply { marginEnd = dp(8) })
        }
        icon.contentDescription = "Volver al inicio"
        icon.setOnClickListener { choose(0) }
        with(pages[0].card()) {
            label("Pelusa en tu móvil",21,paper,true,0)
            label("Prueba la pantalla, la voz y los gestos de la 1.75C sin conectar la placa.")
            action("Abrir simulador",true) {
                startActivity(Intent(this@MainActivity,SimulatorActivity::class.java))
            }
            action("Empremta y casa") { choose(6) }
        }
        with(pages[0].card()) {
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
        hub.render(pages[6])
        device.home(pages[0])
        device.pelusa(pages[1])
        planner.render(pages[2])
        device.system(pages[5])
        with(pages[3].card()) {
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
        forecast = pages[3]
        with(pages[4].card()) {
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
                    if (!on) Desk.configure(this@MainActivity, alerts=false)
                    else if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                        requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 176)
                    } else startAlerts()
                }
            }
            inbox = label("", 16, paper)
            share = action("Revisar para mostrar en Còdol", true) { reviewNotice() }
            dictated = action("Revisar respuesta dictada en Còdol") { compose(draft?.text.orEmpty()) }
            reply = action("Responder desde Android") { compose() }
            action("Descartar aviso") {
                NotificationRelay.clear()
                if (connected) link.send(Wire.clear())
            }
            label("El contenido solo se muestra en la placa después de revisarlo. Las respuestas se confirman aquí.", 13, peach)
        }
        setContentView(windowBox)
        choose(savedInstanceState?.getInt("page",0)?.coerceIn(0,6)
            ?: if (intent.getBooleanExtra("hub03",false)) 6 else 0)
        state.text = Desk.status
        Desk.onStatus = { state.text = it }
        Desk.onCheck = { checkCode(it) }
        Desk.onMetrics = { sample ->
            device.onMetrics(sample)
            planner.tick()
        }
        Desk.onProfile = { if (resumed) device.received(it) }
        Desk.onDraft = { candidate ->
            if (resumed && interestedId==candidate.id &&
                NotificationRelay.latest(this)?.let { it.id==candidate.id && it.canReply }==true) {
                draft = candidate
                updateUi()
                say("Respuesta dictada disponible en Avisos. Revísala antes de enviar.")
            }
        }
        Desk.onReady = { ready ->
            connected = ready
            if (!ready) {
                ++session
                hub.disconnected()
                draft=null
                interestedId=0
                device.disconnected()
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
        if (!Desk.configure(this, alerts=true)) say("Activa las notificaciones de Mi Còdol y el acceso a avisos en Ajustes.")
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
        if (hub.permission(code)) return
        if (code == 177) {
            if (results.firstOrNull()==PackageManager.PERMISSION_GRANTED && os2)
                device.enableMedia()
            else updateUi()
            return
        }
        if (code == 178) {
            if (results.firstOrNull()==PackageManager.PERMISSION_GRANTED) planner.calendar()
            else say("Se mantuvo privado el calendario.")
            return
        }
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

    internal fun send(bytes: List<ByteArray>) {
        if (!resumed || !connected || !link.send(bytes)) say("Conecta la placa y vuelve a intentarlo.")
    }

    internal fun sendOs(frames: List<ByteArray>): Boolean {
        if (!os2 || !resumed || getSystemService(KeyguardManager::class.java)?.isDeviceLocked!=false) {
            say("Vincula la placa con Còdol OS 0.2 o posterior y desbloquea Android.")
            return false
        }
        if (link.send(frames)) return true
        say("La placa está ocupada. Inténtalo otra vez.")
        return false
    }

    internal fun timeFrame(): ByteArray? = runCatching { OsWire.time() }.getOrElse {
        say("Revisa la fecha y la zona horaria de Android.")
        null
    }

    private fun forecast(w: Conditions) {
        fun section(title: String, data: List<Outlook>, daily: Boolean) {
            if (data.isEmpty()) return
            with(forecast.card()) {
                label(title,20,paper,true,0)
                data.forEach { d ->
                    val temp = if (daily) "${d.low}° a ${d.high}°" else "${d.high}°"
                    label("${d.time}   ·   $temp   ·   ${d.rain} %", 16, mint, true, 13)
                    label(d.description, 14, muted, false, 1)
                }
                action("Pasar los tres primeros a Còdol") {
                    if (last!==w || SystemClock.elapsedRealtime()-measured >= 15*60_000L)
                        say("Actualiza primero el tiempo.")
                    else sendOs(OsWire.lines(4,data.take(3).map {
                        val whenText = if (daily) it.time.take(3) else it.time
                        "$whenText ${it.high}C P${it.rain}"
                    }))
                }
            }
        }
        section("Por horas · lluvia",w.hours,false)
        section("Próximos días · lluvia",w.days,true)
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
        if (forecast.childCount>1) forecast.removeViews(1,forecast.childCount-1)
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
                    forecast(w)
                    if ((sync || !automatic) && epoch == session && resumed && connected && refresh.isChecked) {
                        val outlook = if (os2 && w.hours.isNotEmpty())
                            OsWire.lines(4,w.hours.take(3).map { "${it.time} ${it.high}C P${it.rain}" }) else emptyList()
                        val rain = if (os2 && Desk.events && w.hours.take(3).any { it.rain>=70 })
                            listOf(OsWire.event(5)) else emptyList()
                        send(listOf(Wire.sky(w,false))+outlook+rain)
                    }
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
        if (Desk.enabled && !Desk.canNotify(this)) Desk.disable(this)
        else if (Desk.notices && (!granted || count==0)) Desk.configure(this,alerts=false)
        if (resumed && notice?.id!=interestedId) { draft=null; interestedId=0 }
        dictated.visible(connected && draft!=null && draft?.id==notice?.id && notice?.canReply==true)
        connection.text = when {
            os3 -> "OS 0.3   ·   Conectado por Bluetooth"
            os3 -> "OS 0.3   ·   Conectado por Bluetooth"
            os2 -> "OS 0.2   ·   Conectado por Bluetooth"
            connected -> "OS 0.1   ·   Funciones básicas"
            else -> "ESP32-S3   ·   Sin conexión"
        }
        device.update()
        binding = true
        alerts.isChecked = Desk.notices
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
        fun present(dictate: Boolean) {
            if (epoch != session || n.id != NotificationRelay.latest(this)?.id || !connected || !resumed) {
                say("Ha cambiado el aviso o el enlace. Vuelve a revisarlo.")
                return
            }
            val prefix = if (dictate) listOf(OsWire.reply(n.id)) else emptyList()
            interestedId = 0
            draft = null
            if (link.send(prefix + Wire.notice(n.app,n.title,n.text))) {
                if (dictate) interestedId=n.id
            } else say("La placa está ocupada.")
            updateUi()
        }
        val withReply = os2 && n.canReply
        val tip = if (withReply) "\n\nCon dictado, el audio irá al servidor de voz configurado. Tendrás que revisar y confirmar la respuesta en Android." else ""
        val dialog = AlertDialog.Builder(this).setTitle("Visible durante 10 s").setMessage(preview + tip)
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Mostrar") { _, _ -> present(false) }
        if (withReply) dialog.setNeutralButton("Con dictado") { _, _ -> present(true) }
        dialog.secure()
    }

    internal fun compose(initial: String = "") {
        val n = NotificationRelay.latest(this)?.takeIf { it.canReply } ?: return
        val edit = input("Escribe tu respuesta").apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES or
                InputType.TYPE_TEXT_FLAG_MULTI_LINE
            filters = arrayOf(InputFilter.LengthFilter(500))
            setText(initial)
            setSelection(initial.length)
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
    internal fun AlertDialog.Builder.secure() {
        sensitive = create().also {
            it.window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
            it.show()
        }
    }

    override fun onSaveInstanceState(outState: Bundle) {
        outState.putInt("page",page)
        super.onSaveInstanceState(outState)
    }

    @Suppress("OVERRIDE_DEPRECATION","DEPRECATION")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode,resultCode,data)
        if (hub.result(requestCode,resultCode,data)) return
        if (resultCode != RESULT_OK || data==null) return
        when (requestCode) {
            180,181 -> data.data?.let { device.document(requestCode,it) }
            182 -> planner.transcribed(data)
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        if (intent.getBooleanExtra("hub03",false)) showSection(6)
    }

    override fun onResume() {
        super.onResume()
        resumed = true
        hub.resume()
        NotificationRelay.observe {
            sensitive?.dismiss()
            updateUi()
        }
        updateUi()
    }

    override fun onPause() {
        resumed = false
        hub.pause()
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
        draft=null
        interestedId=0
        device.stopped()
        planner.stopped()
        super.onStop()
    }

    override fun onDestroy() {
        hub.destroy()
        handler.removeCallbacksAndMessages(null)
        worker.shutdownNow()
        codeDialog?.dismiss()
        Desk.onStatus = null
        Desk.onCheck = null
        Desk.onReady = null
        Desk.onMetrics = null
        Desk.onDraft = null
        Desk.onProfile = null
        if (!Desk.enabled) link.disconnect()
        super.onDestroy()
    }
}
