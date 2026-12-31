package xyz.bauber.codol

import android.annotation.SuppressLint
import android.bluetooth.*
import android.bluetooth.le.*
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import java.util.ArrayDeque
import java.util.UUID

/** One user-initiated session. No background scans, reconnects or saved addresses.
 * Android dispatches callbacks on binder threads. Every state change happens on main. */
@SuppressLint("MissingPermission") // Runtime checks in MainActivity, also handle revocation here.
internal class BoardLink(
    context: Context,
    private val onState: (String) -> Unit,
    private val onCheck: (String) -> Unit,
    private val onReady: (Boolean) -> Unit,
    private val onMetrics: (Metrics) -> Unit,
    private val onDraft: (Candidate) -> Unit,
    private val onProfile: (Profile) -> Unit
) {
    private val app = context.applicationContext
    private val main = Handler(Looper.getMainLooper())
    private val service = UUID.fromString("615f436f-646f-4c17-9500-426175626572")
    private val exchange = UUID.fromString("615f436f-646f-4c17-9501-426175626572")
    private enum class Phase { IDLE, SCAN, LINK, BOND, SERVICES, CHECK, HUMAN, VERIFY, READY }
    private var phase = Phase.IDLE
    private var scan: ScanCallback? = null
    private var scanner: BluetoothLeScanner? = null
    private var gatt: BluetoothGatt? = null
    private var channel: BluetoothGattCharacteristic? = null
    private val pending = ArrayDeque<ByteArray>()
    private var writing = false
    private var activeWrite: ByteArray? = null
    private var reading = false
    private val drafts = Drafts()
    var version = 0
        private set
    private val request = Runnable { poll() }
    private val timeout = Runnable { stop("Tiempo agotado. Vuelve a activar el enlace con PWR.") }

    private fun deadline(ms: Long) {
        main.removeCallbacks(timeout)
        if (ms > 0) main.postDelayed(timeout, ms)
    }

    private inline fun attempt(block: () -> Unit) {
        try {
            block()
        } catch (_: SecurityException) {
            stop("Revisa los permisos de Bluetooth.")
        } catch (_: RuntimeException) {
            stop("Bluetooth no está disponible. Actívalo y vuelve a intentarlo.")
        }
    }

    fun disconnect() = stop("Sin conexión")

    private fun endScan() {
        val current = scan
        scan = null
        if (current != null) runCatching { scanner?.stopScan(current) }
        scanner = null
    }

    private fun stop(reason: String) {
        phase = Phase.IDLE
        main.removeCallbacksAndMessages(null)
        endScan()
        val old = gatt
        gatt = null
        channel = null
        pending.forEach { it.fill(0) }
        activeWrite?.fill(0)
        activeWrite = null
        pending.clear()
        reading = false
        version = 0
        drafts.clear()
        writing = false
        runCatching { old?.disconnect() }
        runCatching { old?.close() }
        onReady(false)
        onState(reason)
    }

    fun connect() {
        if (phase != Phase.IDLE) {
            onState("Desconecta antes de iniciar otro enlace.")
            return
        }
        attempt {
            val adapter = app.getSystemService(BluetoothManager::class.java)?.adapter
            val le = adapter?.bluetoothLeScanner ?: return stop("Activa Bluetooth y pulsa Conectar.")
            scanner = le
            phase = Phase.SCAN
            onState("Buscando Còdol…")
            deadline(18_000)
            val callback = object : ScanCallback() {
                override fun onScanFailed(errorCode: Int) {
                    main.post { if (scan === this) stop("No se pudo buscar. Revisa Bluetooth y los permisos.") }
                }
                override fun onScanResult(callbackType: Int, result: ScanResult) {
                    main.post {
                        if (scan !== this || phase != Phase.SCAN) return@post
                        endScan()
                        attempt {
                            phase = Phase.LINK
                            onState("Conectando…")
                            deadline(15_000)
                            gatt = result.device.connectGatt(app, false, callbacks, BluetoothDevice.TRANSPORT_LE)
                            if (gatt == null) stop("No se pudo conectar.")
                        }
                    }
                }
            }
            scan = callback
            val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(service)).build()
            val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
            le.startScan(listOf(filter),settings,callback)
        }
    }

    private fun waitBond(g: BluetoothGatt, grace: Int) {
        if (g !== gatt || phase != Phase.BOND) return
        attempt {
            val state = g.device.bondState
            if (state == BluetoothDevice.BOND_BONDED) {
                phase = Phase.SERVICES
                deadline(12_000)
                onState("Verificando la placa…")
                if (!g.discoverServices()) stop("No se pudo leer el servicio de Còdol.")
            } else if (state == BluetoothDevice.BOND_NONE && grace <= 0) {
                stop("Emparejamiento cancelado. Activa de nuevo el enlace en la placa.")
            } else main.postDelayed({ waitBond(g,grace - 1) }, 350)
        }
    }

    private val callbacks = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g !== gatt) return@post
                if (status != BluetoothGatt.GATT_SUCCESS || newState == BluetoothProfile.STATE_DISCONNECTED) {
                    stop("Enlace cerrado. Para volver a conectar, mantén PWR 2,5 s.")
                    return@post
                }
                if (phase != Phase.LINK || newState != BluetoothProfile.STATE_CONNECTED) return@post
                attempt {
                    phase = Phase.BOND
                    deadline(60_000)
                    if (g.device.bondState == BluetoothDevice.BOND_NONE) {
                        onState("Introduce el PIN de la placa en Android.")
                        if (!g.device.createBond()) {
                            stop("No se pudo iniciar el emparejamiento.")
                            return@attempt
                        }
                    }
                    waitBond(g,5)
                }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g !== gatt || phase != Phase.SERVICES) return@post
                attempt {
                    val characteristic = g.getService(service)?.getCharacteristic(exchange)
                    if (status != BluetoothGatt.GATT_SUCCESS || characteristic == null ||
                        g.device.bondState != BluetoothDevice.BOND_BONDED) {
                        stop("Comprueba la versión del firmware de Còdol.")
                        return@attempt
                    }
                    channel = characteristic
                    phase = Phase.CHECK
                    deadline(12_000)
                    if (!g.readCharacteristic(characteristic)) stop("No se pudo comprobar el enlace.")
                }
            }
        }

        @Suppress("OVERRIDE_DEPRECATION", "DEPRECATION")
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (Build.VERSION.SDK_INT < 33) received(g,c,status,c.value?.clone() ?: byteArrayOf())
        }

        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic,
                                          value: ByteArray, status: Int) {
            received(g,c,status,value.clone())
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post {
                if (g !== gatt || c.uuid != exchange || !writing) return@post
                val type = activeWrite?.firstOrNull()?.toInt()
                activeWrite?.fill(0)
                activeWrite = null
                writing = false
                deadline(0)
                if (status != BluetoothGatt.GATT_SUCCESS) {
                    stop("La placa rechazó los datos. Vuelve a vincularla.")
                } else if (phase == Phase.VERIFY) {
                    phase = Phase.READY
                    onState(if (version in 2..3) "Còdol OS 0.$version conectado" else "Còdol 0.1 · funciones básicas")
                    onReady(true)
                    if (version in 2..3) {
                        runCatching { send(listOf(OsWire.time())) }
                        main.postDelayed(request,400)
                    }
                } else if (phase == Phase.READY) {
                    if (type==80) {
                        main.removeCallbacks(request)
                        main.postDelayed(request, 150)
                    }
                    if (pending.isEmpty()) {
                        onState(when (type) {
                            83,70 -> "Revisa Còdol y confirma con BOOT"
                            84 -> "Còdol OS 0.$version conectado"
                            else -> "Datos recibidos por Còdol"
                        })
                    } else pump()
                }
            }
        }
    }

    private fun received(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int, bytes: ByteArray) {
        main.post {
            if (g !== gatt || c.uuid != exchange) return@post
            if (phase == Phase.READY && reading) {
                deadline(0)
                reading = false
                if (status != BluetoothGatt.GATT_SUCCESS) {
                    stop("No se pudo leer el estado de Còdol.")
                    return@post
                }
                if (bytes.size==20 && bytes[0].toInt()==83) {
                    drafts.clear()
                    val settings = OsWire.decodeSettings(bytes)
                    if (settings != null) onProfile(settings)
                    else onState("Perfil incompatible. Revisa el firmware.")
                } else if (bytes.size==20 && bytes[0].toInt()==82) {
                    drafts.accept(bytes, android.os.SystemClock.elapsedRealtime())?.let(onDraft)
                } else {
                    drafts.clear()
                    val data = Metrics.decode(bytes)
                    if (data==null) {
                        stop("Comprueba la versión de Còdol.")
                        return@post
                    }
                    onMetrics(data)
                }
                bytes.fill(0)
                if (phase == Phase.READY) {
                    pump()
                    main.postDelayed(request, if (drafts.incomplete) 60L else 2_000L)
                }
                return@post
            }
            if (phase != Phase.CHECK) return@post
            if (status != BluetoothGatt.GATT_SUCCESS || bytes.size != 8 || bytes[0].toInt()!=67 ||
                bytes[1].toInt() !in 1..3 || bytes.drop(2).any { it.toInt() !in 48..57 }) {
                stop("No se pudo verificar Còdol. Si cambió la placa, olvida el vínculo en Ajustes.")
                return@post
            }
            version = bytes[1].toInt()
            phase = Phase.HUMAN
            deadline(45_000)
            onState("Compara los dos códigos")
            onCheck(String(bytes,2,6,Charsets.US_ASCII))
        }
    }

    private fun poll() {
        if (phase!=Phase.READY || version !in 2..3) return
        if (writing || reading || pending.isNotEmpty()) {
            main.postDelayed(request, 150)
            return
        }
        val g = gatt ?: return
        val c = channel ?: return
        attempt {
            reading = true
            deadline(5000)
            if (g.device.bondState!=BluetoothDevice.BOND_BONDED || !g.readCharacteristic(c))
                stop("No se pudo consultar Còdol.")
        }
    }

    fun confirm() {
        if (phase != Phase.HUMAN) return
        phase = Phase.VERIFY
        pending.addLast(byteArrayOf(86))
        pump()
    }

    fun send(frames: List<ByteArray>): Boolean {
        if (phase != Phase.READY || pending.size + frames.size > 18 || frames.isEmpty() ||
            frames.any { it.size !in 1..20 }) return false
        frames.forEach { pending.addLast(it.clone()) }
        pump()
        return phase == Phase.READY
    }

    @Suppress("DEPRECATION")
    private fun pump() {
        if (writing || reading || pending.isEmpty()) return
        val g = gatt ?: return
        val c = channel ?: return
        val frame = pending.removeFirst()
        activeWrite = frame
        attempt {
            if (g.device.bondState != BluetoothDevice.BOND_BONDED) {
                stop("Se perdió el vínculo con la placa.")
                return@attempt
            }
            writing = true
            deadline(5_000)
            val kind = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            val launched = if (Build.VERSION.SDK_INT >= 33)
                g.writeCharacteristic(c,frame,kind) == BluetoothStatusCodes.SUCCESS
            else {
                c.writeType = kind
                c.value = frame
                g.writeCharacteristic(c)
            }
            if (!launched) stop("No se pudo escribir en Còdol.")
        }
    }
}
