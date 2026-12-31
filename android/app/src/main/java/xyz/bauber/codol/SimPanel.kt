package xyz.bauber.codol

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.*
import android.view.MotionEvent
import android.view.View
import java.nio.ShortBuffer
import kotlin.math.min

/** The display surface is always 466×466, independent of the handset density. */
internal class SimPanel(context:Context, private val contact:(Int,Int,Int)->Unit):View(context) {
    private val pixels=ShortArray(466*466)
    private val buffer=ShortBuffer.wrap(pixels)
    private val bitmap=Bitmap.createBitmap(466,466,Bitmap.Config.RGB_565)
    private val paint=Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val display=RectF()
    private val border=Path()
    private var intensity=255
    private var active=false
    private val dp=resources.displayMetrics.density
    init {
        contentDescription="Pantalla táctil de Còdol. Toca para hablar o desliza hacia arriba para el menú."
        isClickable=true
        isFocusable=true
    }
    fun frame(now:Int,mode:Int,elapsed:Int,pcm:ShortArray?,head:Int,armed:Boolean,brightness:Int) {
        val changed=SimNative.render(pixels,now,mode,elapsed,pcm,head,armed)
        val level=85+brightness*170/100
        if(changed) {
            buffer.rewind()
            bitmap.copyPixelsFromBuffer(buffer)
        }
        if(changed || intensity!=level) {
            intensity=level
            invalidate()
        }
    }
    override fun onMeasure(w:Int,h:Int) {
        val size=min(MeasureSpec.getSize(w),min((365*dp).toInt(),(resources.displayMetrics.heightPixels*.45f).toInt()))
        setMeasuredDimension(size,size)
    }
    override fun onSizeChanged(w:Int,h:Int,oldw:Int,oldh:Int) {
        val edge=10*dp
        display.set(edge,edge,w-edge,h-edge)
        border.reset()
        border.addOval(display,Path.Direction.CW)
        paint.shader=LinearGradient(0f,0f,w.toFloat(),h.toFloat(),
            intArrayOf(0xffdbebe9.toInt(),0xff677483.toInt(),0xff273340.toInt(),0xffa4b9c1.toInt()),
            floatArrayOf(0f,.35f,.7f,1f), Shader.TileMode.CLAMP)
    }
    private val screenPaint=Paint(Paint.FILTER_BITMAP_FLAG)
    override fun onDraw(canvas:Canvas) {
        val r=width*.5f
        canvas.drawCircle(r,r,r,paint)
        screenPaint.color=Color.BLACK
        canvas.drawCircle(r,r,r-2*dp,screenPaint)
        canvas.save()
        canvas.clipPath(border)
        screenPaint.alpha=intensity
        canvas.drawBitmap(bitmap,null,display,screenPaint)
        canvas.restore()
    }
    override fun performClick():Boolean {
        super.performClick()
        contact(MotionEvent.ACTION_DOWN,240,240)
        postDelayed({ contact(MotionEvent.ACTION_UP,240,240) },50L)
        return true
    }
    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(event:MotionEvent):Boolean {
        val action=event.actionMasked
        if(action==MotionEvent.ACTION_DOWN) {
            val x=event.x-display.centerX()
            val y=event.y-display.centerY()
            if(x*x+y*y>display.width()*display.width()*.25f) return false
            active=true
            parent.requestDisallowInterceptTouchEvent(true)
        }
        if(!active) return false
        if(action==MotionEvent.ACTION_POINTER_DOWN || action==MotionEvent.ACTION_CANCEL) {
            contact(MotionEvent.ACTION_CANCEL,0,0)
            active=false
        } else {
            val x=((event.x-display.left)*480/display.width()).toInt().coerceIn(0,479)
            val y=((event.y-display.top)*480/display.height()).toInt().coerceIn(0,479)
            contact(action,x,y)
            if(action==MotionEvent.ACTION_UP) active=false
        }
        if(!active) parent.requestDisallowInterceptTouchEvent(false)
        return true
    }
}
