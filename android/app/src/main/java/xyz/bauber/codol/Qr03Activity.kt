@file:Suppress("DEPRECATION")
package xyz.bauber.codol

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.ImageFormat
import android.hardware.Camera
import android.os.Bundle
import android.os.SystemClock
import android.view.Gravity
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.TextView
import android.widget.Toast
import com.google.zxing.BarcodeFormat
import com.google.zxing.BinaryBitmap
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import com.google.zxing.qrcode.QRCodeWriter
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.roundToInt

/** Single-purpose camera. Only luminance is decoded in memory. No photos, files or network. */
class Qr03Activity:Activity(),SurfaceHolder.Callback {
    private lateinit var frame:FrameLayout
    private lateinit var preview:SurfaceView
    private var camera:Camera?=null
    private var foreground=false
    private var started=0L
    private val worker=Executors.newSingleThreadExecutor()
    private val decoding=AtomicBoolean(false)
    private var ready=false

    override fun onCreate(savedInstanceState:Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        setResult(RESULT_CANCELED)
        val inset=(32*resources.displayMetrics.density).toInt()
        frame=FrameLayout(this).also { it.setBackgroundColor(Color.BLACK) }
        preview=SurfaceView(this)
        preview.holder.addCallback(this)
        frame.addView(preview,FrameLayout.LayoutParams(-1,-1,Gravity.CENTER))
        frame.addView(TextView(this).apply {
            setBackgroundColor(0xa6101622.toInt())
            setPadding(inset,2*inset,inset,inset)
            text="Escanea el QR de Empremta\nEl código se lee en este teléfono."
            textSize=18f; setTextColor(Color.WHITE)
            gravity=Gravity.CENTER
        },FrameLayout.LayoutParams(-1,-2,Gravity.TOP))
        frame.addView(Button(this).apply {
            text="Cancelar"
            isAllCaps=false
            setOnClickListener { finish() }
        },FrameLayout.LayoutParams(-2,-2,Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL).apply { bottomMargin=2*inset })
        setContentView(frame)
        if(checkSelfPermission(Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED)
            requestPermissions(arrayOf(Manifest.permission.CAMERA),191)
    }
    override fun onRequestPermissionsResult(code:Int,permissions:Array<out String>,results:IntArray) {
        super.onRequestPermissionsResult(code,permissions,results)
        if(code!=191) return
        if(results.firstOrNull()!=PackageManager.PERMISSION_GRANTED) finish() else open()
    }
    override fun onResume() { super.onResume(); foreground=true; open() }
    override fun onPause() { foreground=false; closeCamera(); super.onPause() }
    override fun onDestroy() { worker.shutdownNow(); super.onDestroy() }
    override fun surfaceCreated(holder:SurfaceHolder) { ready=true; open() }
    override fun surfaceDestroyed(holder:SurfaceHolder) { ready=false; closeCamera() }
    override fun surfaceChanged(holder:SurfaceHolder,format:Int,width:Int,height:Int) { open() }
    private fun closeCamera() {
        val c=camera ?: return
        camera=null
        runCatching { c.setPreviewCallback(null); c.stopPreview() }
        runCatching { c.release() }
    }
    private fun open() {
        if(!foreground || !ready || isFinishing || camera!=null || frame.width==0 ||
            checkSelfPermission(Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED) return
        try {
            val info=Camera.CameraInfo()
            val index=(0 until Camera.getNumberOfCameras()).first {
                Camera.getCameraInfo(it,info)
                info.facing==Camera.CameraInfo.CAMERA_FACING_BACK
            }
            val c=Camera.open(index)
            camera=c
            val angle=when(windowManager.defaultDisplay.rotation) {
                Surface.ROTATION_90 -> 90
                Surface.ROTATION_180 -> 180
                Surface.ROTATION_270 -> 270
                else -> 0
            }
            val turn=(info.orientation-angle+360)%360
            c.setDisplayOrientation(turn)
            val params=c.parameters
            val size=params.supportedPreviewSizes.filter { it.width<=1920 && it.height<=1440 }
                .minBy { abs(it.width-1280)+abs(it.height-720) }
            params.setPreviewSize(size.width,size.height)
            params.previewFormat=ImageFormat.NV21
            if (Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE in params.supportedFocusModes.orEmpty())
                params.focusMode=Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE
            c.parameters=params
            val w=if(turn%180==0) size.width else size.height
            val h=if(turn%180==0) size.height else size.width
            val scale=max(frame.width.toDouble()/w, frame.height.toDouble()/h)
            preview.layoutParams=FrameLayout.LayoutParams((w*scale).roundToInt(),(h*scale).roundToInt(),Gravity.CENTER)
            c.setPreviewDisplay(preview.holder)
            c.setPreviewCallback { data,source ->
                val t=SystemClock.elapsedRealtime()
                if(data==null || source!==camera || !foreground || t-started<230 || !decoding.compareAndSet(false,true))
                    return@setPreviewCallback
                started=t
                val y=data.copyOf(size.width*size.height)
                worker.execute {
                    val text=try {
                        val src=PlanarYUVLuminanceSource(y,size.width,size.height,0,0,size.width,size.height,false)
                        val raw=QRCodeReader().decode(BinaryBitmap(HybridBinarizer(src))).text
                        HubProtocol03.invite(raw)
                        raw
                    } catch(_:Exception){ null } finally { y.fill(0); decoding.set(false) }
                    if(text!=null) runOnUiThread {
                        if(foreground && camera===source && !isFinishing) {
                            closeCamera()
                            setResult(RESULT_OK,Intent().putExtra("invite",text))
                            finish()
                        }
                    }
                }
            }
            c.startPreview()
        } catch(_:Exception){
            closeCamera()
            Toast.makeText(this,"No se ha abierto la cámara. Puedes pegar el enlace de Empremta.",Toast.LENGTH_LONG).show()
            finish()
        }
    }

    companion object {
        internal fun qr(text:String):Bitmap {
            HubProtocol03.invite(text)
            val m=QRCodeWriter().encode(text,BarcodeFormat.QR_CODE,600,600)
            val pixels=IntArray(m.width*m.height){ i -> if(m[i%m.width,i/m.width]) Color.BLACK else Color.WHITE }
            return Bitmap.createBitmap(pixels,m.width,m.height,Bitmap.Config.ARGB_8888)
        }
    }
}

