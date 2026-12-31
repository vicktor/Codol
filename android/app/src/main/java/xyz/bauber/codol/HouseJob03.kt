package xyz.bauber.codol

import android.Manifest
import android.app.*
import android.app.job.*
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import java.util.concurrent.Executors
import org.json.JSONObject

/** Optional alerts. Android chooses when to run. No microphone, BLE, location or wake lock. */
class HouseJob03: JobService() {
    private val worker=Executors.newSingleThreadExecutor()
    @Volatile private var running:JobParameters?=null
    override fun onStartJob(params:JobParameters):Boolean {
        running=params
        worker.execute {
            runCatching {
                val user=HubStore03.read(this) ?: return@runCatching
                if(!allowed(this)) return@runCatching
                val result=HubHttp03.post(user,"events",JSONObject().put("notifications",true))
                val ids=HubProtocol03.unread(result)
                if(running===params && ids.isNotEmpty()) {
                    val current=HubStore03.read(this)
                    if(user.base==current?.base && current.token==user.token)
                        notifyOnce(this,ids)
                }
            }
            mainExecutorCompat {
                if(running===params) { running=null; jobFinished(params,false) }
            }
        }
        return true
    }
    private fun mainExecutorCompat(task:()->Unit) { android.os.Handler(mainLooper).post(task) }
    override fun onStopJob(params:JobParameters):Boolean { running=null; return false }
    override fun onDestroy() { running=null; worker.shutdownNow(); super.onDestroy() }

    companion object {
        private const val job=30301
        private const val channel="codol_house03"
        private fun prefs(c:Context)=c.getSharedPreferences("alerts03",Context.MODE_PRIVATE)
        fun allowed(c:Context)= (Build.VERSION.SDK_INT<33 ||
            c.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)==PackageManager.PERMISSION_GRANTED) &&
            c.getSystemService(NotificationManager::class.java)?.areNotificationsEnabled()==true
        fun active(c:Context)=c.getSystemService(JobScheduler::class.java)?.getPendingJob(job)!=null
        @Synchronized fun stop(c:Context) {
            c.getSystemService(JobScheduler::class.java)?.cancel(job)
            c.getSystemService(NotificationManager::class.java)?.cancel(job)
            prefs(c).edit().clear().apply()
        }
        @Synchronized fun start(c:Context):Boolean {
            if(!allowed(c)) return false
            val mgr=c.getSystemService(NotificationManager::class.java) ?: return false
            mgr.createNotificationChannel(NotificationChannel(channel,"Avisos de Còdol",NotificationManager.IMPORTANCE_DEFAULT))
            if(mgr.getNotificationChannel(channel)?.importance==NotificationManager.IMPORTANCE_NONE) return false
            val info=JobInfo.Builder(job,ComponentName(c,HouseJob03::class.java))
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setRequiresBatteryNotLow(true)
                .setPeriodic(15*60*1000L).build()
            return c.getSystemService(JobScheduler::class.java)?.schedule(info)==JobScheduler.RESULT_SUCCESS
        }
        @Synchronized private fun notifyOnce(c:Context,ids:Set<String>) {
            if(!active(c) || !allowed(c) || prefs(c).getStringSet("seen",emptySet()).orEmpty().containsAll(ids)) return
            val open=Intent(c,MainActivity::class.java).putExtra("hub03",true)
            val action=PendingIntent.getActivity(c,job,open,PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
            val notice=Notification.Builder(c,channel).setSmallIcon(android.R.drawable.ic_dialog_info)
                .setContentTitle("Mi Còdol").setContentText("Hay avisos pendientes. Toca para revisarlos.")
                .setVisibility(Notification.VISIBILITY_SECRET)
                .setContentIntent(action).setAutoCancel(true).build()
            c.getSystemService(NotificationManager::class.java)?.notify(job,notice)
            prefs(c).edit().putStringSet("seen",ids).apply()
        }
    }
}
