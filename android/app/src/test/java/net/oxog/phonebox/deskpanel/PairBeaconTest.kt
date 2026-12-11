package net.oxog.phonebox.deskpanel

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Test

class PairBeaconTest {
    private val fp = "ab12cd34".padEnd(64, 'e')

    private fun beacon(json: String, from: String = "192.168.1.20"): NearbyPc? {
        val bytes = json.toByteArray()
        return PairBeacon.parse(bytes, bytes.size, from)
    }

    @Test fun readsAValidBeacon() {
        val pc = beacon("""{"app":"phonebox","fp":"$fp","name":"mi pc","port":8766,"v":1}""")
        assertEquals(NearbyPc("mi pc", fp, 8766, "192.168.1.20"), pc)
    }

    @Test fun rejectsAnythingElse() {
        assertNull(beacon("""{"app":"brisa","fp":"$fp","name":"x","port":8766,"v":1}"""))
        assertNull(beacon("""{"app":"phonebox","fp":"$fp","name":"x","port":8766,"v":2}"""))
        assertNull(beacon("""{"app":"phonebox","fp":"corto","name":"x","port":8766,"v":1}"""))
        assertNull(beacon("""{"app":"phonebox","fp":"$fp","name":"x","port":70000,"v":1}"""))
        assertNull(beacon("no es json"))
        // only private network addresses: a beacon cannot send the phone to the internet
        assertNull(beacon("""{"app":"phonebox","fp":"$fp","name":"x","port":8766,"v":1}""", "8.8.8.8"))
        assertNull(PairBeacon.parse(ByteArray(600) { 'a'.code.toByte() }, 600, "192.168.1.20"))
    }

    @Test fun cleansTheName() {
        val pc = beacon("""{"app":"phonebox","fp":"$fp","name":"Pi‮xel\u0007 de Ana","port":8766,"v":1}""")
        assertEquals("Pixel de Ana", pc?.name)
    }

    @Test fun theCodeMatchesTheAgent() {
        // the same inputs as desktop's tests: 32 hex characters of nonce on each side
        val a = "1".repeat(32)
        val b = "2".repeat(32)
        val real = "a".repeat(64)
        val code = PairBeacon.code(real, a, b)
        // the vector desktop's tst_phonebox_pairing checks too
        assertEquals("728273", code)
        assertEquals(code, PairBeacon.code(real, a, b))
        assertNotEquals(code, PairBeacon.code("b".repeat(64), a, b))
        assertNotEquals(code, PairBeacon.code(real, b, a))
        assertEquals("123 456", PairBeacon.spaced("123456"))
    }
}
