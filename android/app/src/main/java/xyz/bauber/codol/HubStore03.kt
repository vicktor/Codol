package xyz.bauber.codol

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.AtomicFile
import java.io.File
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec
import org.json.JSONObject

/** Device token and optional geographic anchors stay in this app's no-backup directory.
 * No relay access token is persisted in the profile, Intent, log or OS backup. */
internal object HubStore03 {
    private const val alias="MiCodol.Empremta.03"
    private const val transformation="AES/GCM/NoPadding"
    private fun file(c:Context)=AtomicFile(File(c.noBackupFilesDir,"hub03.bin"))
    private fun key(create:Boolean):SecretKey {
        val ks=KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        val present=ks.getKey(alias,null) as? SecretKey
        if(present!=null) return present
        check(create)
        return KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES,"AndroidKeyStore").apply {
            init(KeyGenParameterSpec.Builder(alias,KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256).build())
        }.generateKey()
    }
    private fun document(c:Context):JSONObject {
        val bytes=file(c).readFully()
        require(bytes.size in 29..4096)
        val cipher=Cipher.getInstance(transformation)
        cipher.init(Cipher.DECRYPT_MODE,key(false),GCMParameterSpec(128,bytes,0,12))
        val data=cipher.doFinal(bytes,12,bytes.size-12)
        return try { JSONObject(data.toString(Charsets.UTF_8)) } finally { data.fill(0) }
    }
    private fun save(c:Context,doc:JSONObject) {
        val cipher=Cipher.getInstance(transformation)
        cipher.init(Cipher.ENCRYPT_MODE,key(true))
        val iv=cipher.iv
        require(iv.size==12)
        val clear=doc.toString().toByteArray()
        val data=try { iv+cipher.doFinal(clear) } finally { clear.fill(0) }
        require(data.size<=4096)
        val file=file(c)
        val stream=file.startWrite()
        try {
            stream.write(data)
            file.finishWrite(stream)
        } catch(e:Exception) {
            file.failWrite(stream)
            throw e
        }
    }
    @Synchronized fun read(context:Context):HubAccount03? = runCatching {
        val json=document(context)
        HubAccount03(json.getString("base"),json.getString("token"))
    }.getOrNull()
    @Synchronized fun write(context:Context, account:HubAccount03) {
        save(context,JSONObject().put("base",account.base).put("token",account.token))
    }
    @Synchronized fun clear(context:Context) {
        file(context).delete()
        KeyStore.getInstance("AndroidKeyStore").apply { load(null); deleteEntry(alias) }
    }
    @Synchronized fun anchors(c:Context):Map<String,Pair<Double,Double>> {
        val json=document(c)
        return listOf("home","work").mapNotNull { name ->
            json.optJSONObject(name)?.let { name to (it.getDouble("lat") to it.getDouble("lon")) }
        }.toMap()
    }
    @Synchronized fun anchor(c:Context,account:HubAccount03,place:String,pair:Pair<Double,Double>?) {
        val json=document(c)
        require(place=="home" || place=="work")
        require(account.base==json.getString("base") && account.token==json.getString("token"))
        if(pair==null) json.remove(place)
        else json.put(place,JSONObject().put("lat",pair.first).put("lon",pair.second))
        save(c,json)
    }
}

