package net.oxog.phonebox.deskpanel

import java.io.IOException
import java.net.URL
import java.security.MessageDigest
import java.security.SecureRandom
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import javax.net.ssl.HttpsURLConnection
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLSocketFactory
import javax.net.ssl.X509TrustManager
import org.json.JSONObject

/** A computer that announced itself on the network (see docs/DISCOVERY-PAIRING.md). Nothing in it is trusted yet. */
data class NearbyPc(val name: String, val fingerprint: String, val port: Int, val host: String)

/** The announcement the computer sends and the number both sides show. */
object PairBeacon {
    const val GROUP = "239.255.42.100"
    const val PORT = 45456
    const val MAX_DATAGRAM = 512
    private val FINGERPRINT = Regex("^[0-9a-f]{64}$")

    /**
     * Reads a datagram. Anything that is not a PhoneBox beacon, or does not come from a private network address, is null:
     * anyone on the network can send one, and a beacon only suggests where to connect.
     */
    fun parse(data: ByteArray, length: Int, from: String): NearbyPc? {
        if (length <= 0 || length > MAX_DATAGRAM || !AgentLink.PairLink.isLocalAddress(from)) return null
        val j = try { JSONObject(String(data, 0, length, Charsets.UTF_8)) } catch (_: Exception) { return null }
        if (j.optString("app") != "phonebox" || j.optInt("v") != 1) return null
        val fp = j.optString("fp").lowercase().takeIf { FINGERPRINT.matches(it) } ?: return null
        val port = j.optInt("port").takeIf { it in 1..65535 } ?: return null
        val name = j.optString("name").filter { it >= ' ' && it != '\u007f' && it !in '‪'..'‮' && it !in '⁦'..'⁩' }.trim().take(64).ifBlank { "PC" }
        return NearbyPc(name, fp, port, from)
    }

    /**
     * The six digits both sides show: the first four bytes of SHA-256("phonebox-pair-v1" + the certificate fingerprint
     * the phone saw + the phone's random value + the computer's) as a big endian number, modulo a million. A computer
     * answering with another certificate gives another number.
     */
    fun code(fingerprint: String, phoneNonce: String, agentNonce: String): String {
        val digest = MessageDigest.getInstance("SHA-256")
        digest.update("phonebox-pair-v1".toByteArray())
        digest.update(hex(fingerprint))
        digest.update(hex(phoneNonce))
        digest.update(hex(agentNonce))
        val h = digest.digest()
        val value = ((h[0].toLong() and 0xff) shl 24) or ((h[1].toLong() and 0xff) shl 16) or ((h[2].toLong() and 0xff) shl 8) or (h[3].toLong() and 0xff)
        return "%06d".format(value % 1_000_000)
    }

    /** "123456" as "123 456". */
    fun spaced(code: String): String = if (code.length == 6) code.substring(0, 3) + " " + code.substring(3) else code

    private fun hex(text: String): ByteArray = ByteArray(text.length / 2) { text.substring(it * 2, it * 2 + 2).toInt(16).toByte() }
}

/**
 * One pairing started from the list of nearby computers. [begin] asks the computer to pair and gives the number to show;
 * [poll] asks whether the person at the computer accepted. The certificate seen on the first connection is the one every
 * later call is pinned to, and it must be the one the beacon announced.
 */
class PairByRequest(private val pc: NearbyPc, private val deviceName: String) {
    sealed class Begin {
        data class Shown(val code: String) : Begin()
        object Busy : Begin()
        object NotAllowed : Begin()
        object WrongCertificate : Begin()
        object Unreachable : Begin()
        data class BadAnswer(val status: Int) : Begin()
    }

    sealed class Poll {
        object Pending : Poll()
        object Rejected : Poll()
        object Expired : Poll()
        object Lost : Poll()
        data class Accepted(val answer: JSONObject) : Poll()
    }

    private val phoneNonce = ByteArray(16).also { SecureRandom().nextBytes(it) }.joinToString("") { "%02x".format(it) }
    private var id = ""
    private var seen = ""

    fun begin(): Begin {
        var conn: HttpsURLConnection? = null
        try {
            val capture = CapturingTrust()
            val c = open("/api/pair/request", capture.factory())
            conn = c
            c.outputStream.use { it.write(JSONObject().put("name", deviceName).put("nonce", phoneNonce).toString().toByteArray()) }
            val status = c.responseCode
            seen = capture.fingerprint ?: return Begin.Unreachable
            // the announced certificate must be the one the computer really uses, or the beacon was not its own
            if (!seen.equals(pc.fingerprint, ignoreCase = true)) return Begin.WrongCertificate
            when (status) {
                200 -> {}
                403 -> return Begin.NotAllowed
                409, 429 -> return Begin.Busy
                else -> return Begin.BadAnswer(status)
            }
            val j = JSONObject(c.inputStream.bufferedReader().readText())
            id = j.getString("id")
            return Begin.Shown(PairBeacon.code(seen, phoneNonce, j.getString("nonce")))
        } catch (_: IOException) {
            return Begin.Unreachable
        } catch (_: Exception) {
            return Begin.BadAnswer(0)
        } finally {
            conn?.disconnect()
        }
    }

    fun poll(): Poll {
        var conn: HttpsURLConnection? = null
        try {
            val c = open("/api/pair/poll", pinned(seen))
            conn = c
            c.outputStream.use { it.write(JSONObject().put("id", id).put("nonce", phoneNonce).toString().toByteArray()) }
            if (c.responseCode != 200) return Poll.Lost
            val j = JSONObject(c.inputStream.bufferedReader().readText())
            return when (j.optString("state")) {
                "pending" -> Poll.Pending
                "rejected" -> Poll.Rejected
                "expired" -> Poll.Expired
                "accepted" -> if (j.optString("fingerprint").equals(seen, ignoreCase = true)) Poll.Accepted(j) else Poll.Lost
                else -> Poll.Lost
            }
        } catch (_: Exception) {
            return Poll.Lost
        } finally {
            conn?.disconnect()
        }
    }

    val name: String get() = pc.name
    val fingerprint: String get() = seen
    val port: Int get() = pc.port
    val host: String get() = pc.host

    private fun open(path: String, factory: SSLSocketFactory): HttpsURLConnection {
        val c = URL("https://${pc.host}:${pc.port}$path").openConnection() as HttpsURLConnection
        c.instanceFollowRedirects = false
        c.sslSocketFactory = factory
        c.hostnameVerifier = javax.net.ssl.HostnameVerifier { _, _ -> true } // identity is the certificate, not the name
        c.connectTimeout = 3000
        c.readTimeout = 8000
        c.requestMethod = "POST"
        c.doOutput = true
        c.setRequestProperty("Content-Type", "application/json")
        return c
    }

    /** Accepts any certificate and keeps its fingerprint: the number the people compare is what protects the pairing. */
    private class CapturingTrust : X509TrustManager {
        @Volatile var fingerprint: String? = null
        override fun checkClientTrusted(chain: Array<X509Certificate>, authType: String) = throw CertificateException()
        override fun checkServerTrusted(chain: Array<X509Certificate>, authType: String) {
            fingerprint = MessageDigest.getInstance("SHA-256").digest(chain[0].encoded).joinToString("") { "%02x".format(it) }
        }
        override fun getAcceptedIssuers(): Array<X509Certificate> = arrayOf()
        fun factory(): SSLSocketFactory = SSLContext.getInstance("TLS").apply { init(null, arrayOf(this@CapturingTrust), SecureRandom()) }.socketFactory
    }

    private fun pinned(pin: String): SSLSocketFactory {
        val tm = object : X509TrustManager {
            override fun checkClientTrusted(chain: Array<X509Certificate>, authType: String) = throw CertificateException()
            override fun checkServerTrusted(chain: Array<X509Certificate>, authType: String) {
                val fp = MessageDigest.getInstance("SHA-256").digest(chain[0].encoded).joinToString("") { "%02x".format(it) }
                if (!fp.equals(pin, ignoreCase = true)) throw CertificateException("certificate changed during pairing")
            }
            override fun getAcceptedIssuers(): Array<X509Certificate> = arrayOf()
        }
        return SSLContext.getInstance("TLS").apply { init(null, arrayOf(tm), SecureRandom()) }.socketFactory
    }
}
