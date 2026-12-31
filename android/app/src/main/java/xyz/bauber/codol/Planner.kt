package xyz.bauber.codol

import android.Manifest
import android.app.AlertDialog
import android.app.TimePickerDialog
import android.content.ContentUris
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.CalendarContract.Instances
import android.speech.RecognizerIntent
import android.text.InputFilter
import android.text.InputType
import android.widget.*
import java.time.Instant
import java.time.LocalTime
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

/** Session-only content. The board receives the same short text the person approves. */
internal class Planner(private val app: MainActivity) {
    private lateinit var note: EditText
    private lateinit var task: EditText
    private lateinit var taskRows: LinearLayout
    private lateinit var appointmentRows: LinearLayout
    private lateinit var agendaHint: TextView
    private val items = mutableListOf<String>()
    private var agenda = emptyList<Appointment>()
    private var usedTime = 0L
    private var queryToken = 0
    private var speechTarget: EditText? = null
    private data class Appointment(val start: Long,val label: String)

    fun render(root: LinearLayout) = with(app) {
        with(root.card()) {
            label("Tiempo y concentración",21,paper,true,0)
            val minutes = input("Minutos del temporizador").apply {
                inputType=InputType.TYPE_CLASS_NUMBER
                filters = arrayOf(InputFilter.LengthFilter(4))
                setText("10")
            }
            put(minutes,14)
            action("Iniciar temporizador",true) {
                val n=minutes.text.toString().toIntOrNull()
                if (n==null || n !in 1..1440) say("Elige entre 1 y 1.440 minutos.")
                else sendOs(listOf(OsWire.action(1, n*60)))
            }
            action("Pomodoro de 25 min") { sendOs(listOf(OsWire.action(2))) }
            action("Cancelar un contador") {
                AlertDialog.Builder(app).setTitle("Detener en la placa")
                    .setItems(arrayOf("Primer temporizador","Segundo temporizador","Pomodoro")) { _,i ->
                        sendOs(listOf(OsWire.action(4,i)))
                    }.setNegativeButton("Volver",null).show()
            }
            action("Programar alarma diaria") {
                val now=LocalTime.now()
                TimePickerDialog(app,{ _,h,m ->
                    val time="%02d:%02d".format(Locale.ROOT,h,m)
                    AlertDialog.Builder(app).setTitle("Todos los días a las $time")
                        .setMessage("Se enviará la hora local del móvil y se sustituirá la alarma anterior de Còdol.")
                        .setPositiveButton("Programar") { _,_ -> timeFrame()?.let { sendOs(listOf(it,OsWire.action(3,h*60+m))) } }
                        .setNegativeButton("Cancelar",null).show()
                },now.hour,now.minute,true).show()
            }
            action("Desactivar alarma diaria") { sendOs(listOf(OsWire.action(5))) }
            label("Los contadores funcionan en Còdol. Verifica los avisos en tu placa antes de depender de una alarma.",13,peach)
        }
        with(root.card()) {
            label("Agenda de Android",20,paper,true,0)
            label("Lee solo las próximas 24 horas cuando lo solicitas. Tú eliges qué citas mostrar. Los títulos se borran al salir.")
            action("Consultar próximas citas") {
                if (checkSelfPermission(Manifest.permission.READ_CALENDAR)!=PackageManager.PERMISSION_GRANTED)
                    requestPermissions(arrayOf(Manifest.permission.READ_CALENDAR),178)
                else calendar()
            }
            agendaHint=label("",15,mint)
            appointmentRows=box()
            put(appointmentRows)
        }
        with(root.card()) {
            label("Nota rápida",20,paper,true,0)
            note=input("Escribe o dicta una nota").apply { filters=arrayOf(InputFilter.LengthFilter(280)) }
            put(note,12)
            action("Dictar una nota") { dictate(note) }
            action("Revisar nota para Còdol") { review(1,OsWire.note(note.text.toString())) }
            action("Borrar nota") {
                note.text.clear()
                if (os2) sendOs(OsWire.lines(1,listOf("")))
            }
        }
        with(root.card()) {
            label("Tareas de la sesión",20,paper,true,0)
            label("Al marcar una tarea sale de la lista. Las notas y tareas locales duran hasta cerrar o recrear esta pantalla. Se envían las tres primeras tareas pendientes.")
            task=input("Otra tarea").apply { filters=arrayOf(InputFilter.LengthFilter(100)) }
            put(task,10)
            action("Dictar una tarea") { dictate(task) }
            action("Añadir a mi lista") {
                val text=task.text.toString().trim()
                when {
                    text.isBlank() -> say("Escribe primero una tarea.")
                    items.size>=16 -> say("Completa una tarea para añadir otra.")
                    else -> {
                        items+=text
                        task.text.clear()
                        updateList()
                    }
                }
            }
            taskRows=box()
            put(taskRows)
            action("Revisar lista para Còdol") { review(2,items.take(3)) }
        }
        with(root.card()) {
            label("Datos privados",19,paper,true,0)
            action("Quitar notas, tareas y agenda de Còdol") {
                sendOs((1..3).flatMap { OsWire.lines(it,listOf("")) })
            }
        }
    }

    private fun updateList(): Unit = with(app) {
        taskRows.removeAllViews()
        items.forEachIndexed { index,item ->
            taskRows.option(item).setOnCheckedChangeListener { _,yes ->
                if (yes) { items.removeAt(index); updateList() }
            }
        }
    }

    private fun review(kind: Int, lines: List<String>) = with(app) {
        val preview = lines.map { Wire.plain(it).take(18) }.filter { it.isNotBlank() }.take(3)
        if (preview.isEmpty()) { say("Añade texto antes de compartir."); return@with }
        val epoch=session
        AlertDialog.Builder(app).setTitle("Visible en Còdol")
            .setMessage(preview.joinToString("\n") + "\n\nEstos datos se verán en la pantalla de la placa.")
            .setNegativeButton("Cancelar",null)
            .setPositiveButton("Mostrar") { _,_ ->
                if (epoch==session) sendOs(OsWire.lines(kind,preview))
                else say("Vuelve a revisar el destino tras el cambio de enlace.")
            }.secure()
    }

    @Suppress("DEPRECATION")
    private fun dictate(target: EditText) = with(app) {
        AlertDialog.Builder(app).setTitle("Dictado de Android")
            .setMessage("Se solicitará reconocimiento sin conexión. El proveedor de voz del teléfono podría procesar el audio en su servidor. Revísalo antes de compartir.")
            .setNegativeButton("Cancelar",null)
            .setPositiveButton("Dictar") { _,_ ->
                val request = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH)
                    .putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL,RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
                    .putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE,true)
                    .putExtra(RecognizerIntent.EXTRA_MAX_RESULTS,1)
                speechTarget=target
                runCatching { startActivityForResult(request,182) }.onFailure {
                    speechTarget=null
                    say("El dictado de voz no está disponible en este teléfono.")
                }
            }.show()
    }

    fun transcribed(intent: Intent) {
        val text=intent.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS)?.firstOrNull()
        if (!text.isNullOrBlank()) speechTarget?.setText(text)
        speechTarget=null
    }

    fun calendar() = with(app) {
        val token=++queryToken
        agendaHint.text="Consultando el calendario…"
        val now=System.currentTimeMillis()
        worker.execute {
            val result=runCatching {
                val uri=Instances.CONTENT_URI.buildUpon()
                ContentUris.appendId(uri,now)
                ContentUris.appendId(uri,now+86_400_000)
                val entries=mutableListOf<Appointment>()
                val clock=DateTimeFormatter.ofPattern("HH:mm").withZone(ZoneId.systemDefault())
                requireNotNull(contentResolver.query(uri.build(),arrayOf(Instances.BEGIN,Instances.TITLE),
                    "${Instances.BEGIN}>=? AND ${Instances.ALL_DAY}=0 AND ${Instances.VISIBLE}=1",
                    arrayOf(now.toString()),"${Instances.BEGIN} ASC")).use { cursor ->
                    while(entries.size<8 && cursor.moveToNext()) {
                        val start=cursor.getLong(0)
                        val title=cursor.getString(1)?.let { NotificationPolicy.preview(it,80) }.orEmpty()
                        val time=clock.format(Instant.ofEpochMilli(start))
                        entries+=Appointment(start,"$time  ${title.ifBlank { "Cita" }}")
                    }
                }
                entries.toList()
            }
            runOnUiThread {
                if (token!=queryToken || isDestroyed || isFinishing) return@runOnUiThread
                agenda=result.getOrDefault(emptyList())
                appointmentRows.removeAllViews()
                agendaHint.text = when {
                    result.isFailure -> "No se pudo consultar la agenda."
                    agenda.isEmpty() -> "No hay citas con hora en las próximas 24 h."
                    else -> "Elige hasta tres citas."
                }
                if (agenda.isNotEmpty()) {
                    val checks=agenda.map { appointmentRows.option(it.label) }
                    appointmentRows.action("Revisar selección para Còdol") {
                        val selected=agenda.filterIndexed { i,_ -> checks[i].isChecked }
                        if (selected.size !in 1..3) say("Elige de una a tres citas.")
                        else review(3,selected.map { it.label })
                    }
                }
            }
        }
    }

    /** Reuse USB diagnostic ticks. No timer, job or background calendar polling. */
    fun tick() = with(app) {
        if (!resumed || !Desk.events || !os2) return@with
        val now=System.currentTimeMillis()
        val soon=agenda.firstOrNull { it.start-now in 1..600_000L && it.start>usedTime }
        if (soon!=null && checkSelfPermission(Manifest.permission.READ_CALENDAR)==PackageManager.PERMISSION_GRANTED) {
            if (link.send(listOf(OsWire.event(2)))) usedTime=soon.start
        }
    }

    fun stopped() {
        ++queryToken
        agenda=emptyList()
        appointmentRows.removeAllViews()
        agendaHint.text=""
    }
}
