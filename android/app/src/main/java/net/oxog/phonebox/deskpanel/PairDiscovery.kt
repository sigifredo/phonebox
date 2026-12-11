package net.oxog.phonebox.deskpanel

import android.content.Context
import android.net.wifi.WifiManager
import java.net.DatagramPacket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.MulticastSocket
import java.net.NetworkInterface
import java.net.SocketTimeoutException

/** Listens for the beacons computers send (see [PairBeacon]) and collects the ones seen. */
class PairDiscovery(private val context: Context) {
    /**
     * Listens for [durationMs] and returns the computers heard, one per certificate, the last address seen for each.
     * Blocks: call it off the main thread. Android filters multicast unless the app holds a multicast lock.
     */
    fun scan(durationMs: Long, isCancelled: () -> Boolean = { false }): List<NearbyPc> {
        val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager
        val lock = wifi?.createMulticastLock("phonebox-pairing")?.apply { setReferenceCounted(false); acquire() }
        val found = LinkedHashMap<String, NearbyPc>()
        var socket: MulticastSocket? = null
        try {
            socket = MulticastSocket(null).apply {
                reuseAddress = true
                bind(InetSocketAddress(PairBeacon.PORT))
                soTimeout = 400
            }
            val group = InetAddress.getByName(PairBeacon.GROUP)
            for (iface in NetworkInterface.getNetworkInterfaces().toList().filter { it.isUp && !it.isLoopback && it.supportsMulticast() }) {
                try { socket.joinGroup(InetSocketAddress(group, 0), iface) } catch (_: Exception) { /* another interface may work */ }
            }
            val buffer = ByteArray(PairBeacon.MAX_DATAGRAM + 1)
            val end = System.currentTimeMillis() + durationMs
            while (System.currentTimeMillis() < end && !isCancelled()) {
                val packet = DatagramPacket(buffer, buffer.size)
                try { socket.receive(packet) } catch (_: SocketTimeoutException) { continue }
                val from = packet.address?.hostAddress ?: continue
                val pc = PairBeacon.parse(packet.data, packet.length, from) ?: continue
                // a limit so a flood of invented computers cannot fill the list
                if (found.size < 32 || found.containsKey(pc.fingerprint)) found[pc.fingerprint] = pc
            }
        } catch (_: Exception) {
            // no multicast on this network: the list stays as it is
        } finally {
            socket?.close()
            if (lock?.isHeld == true) lock.release()
        }
        return found.values.toList()
    }
}
