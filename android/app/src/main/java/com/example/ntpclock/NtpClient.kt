package com.example.ntpclock

import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.security.SecureRandom

/** 一次测量的结果。 */
data class NtpResult(
    /** 服务器名 */
    val server: String,
    /** 标准时间 - 本机时间，单位 ms（正数=本机偏慢） */
    val offsetMs: Double,
    /** 往返时延，单位 ms */
    val rttMs: Double,
    /** 服务器标准时间的 UTC 毫秒值（T2/T3 中点） */
    val ntpTimeMs: Long
)

/**
 * 极简 SNTP 客户端：UDP 123，48 字节报文，mode 3 请求。
 * 按列表顺序依次尝试，前一台失败（超时/校验不过）就换下一台。
 */
class NtpClient(
    private val servers: List<String>,
    private val timeoutMs: Int = 1500
) {
    companion object {
        /** 1900-01-01 到 1970-01-01 的毫秒数 */
        private const val NTP_EPOCH_DELTA_MS = 2208988800.0 * 1000.0
    }

    private val random = SecureRandom()

    fun measure(): Result<NtpResult> {
        var lastError = "没有可用的服务器"
        for (server in servers) {
            try {
                val r = query(server)
                if (r != null) return Result.success(r)
                lastError = "$server 返回的数据无效"
            } catch (e: Exception) {
                lastError = "$server: ${e.javaClass.simpleName}"
            }
        }
        return Result.failure(IllegalStateException(lastError))
    }

    private fun query(server: String): NtpResult? {
        DatagramSocket().use { socket ->
            socket.soTimeout = timeoutMs

            val request = ByteArray(48)
            // LI=0, VN=3, Mode=3(客户端)
            request[0] = 0x1B
            // 用一个随机 64 位 cookie 占住 transmit timestamp，等服务器回显校验
            val cookie = ByteArray(8)
            random.nextBytes(cookie)
            System.arraycopy(cookie, 0, request, 40, 8)

            val address = InetAddress.getByName(server)

            val t1Wall = System.currentTimeMillis()
            val t1Mono = System.nanoTime()

            socket.send(DatagramPacket(request, request.size, address, 123))

            val response = ByteArray(48)
            val packet = DatagramPacket(response, response.size)
            socket.receive(packet)

            val t4Mono = System.nanoTime()
            val t4Wall = t1Wall + (t4Mono - t1Mono) / 1_000_000.0

            // 校验：originate 字段必须回显我们的 cookie
            for (i in 0 until 8) {
                if (response[24 + i] != cookie[i]) return null
            }

            val mode = response[0].toInt() and 0x07
            val leap = (response[0].toInt() shr 6) and 0x03
            val stratum = response[1].toInt() and 0xFF
            if (mode != 4 && mode != 5) return null
            if (leap == 3) return null
            if (stratum == 0 || stratum > 15) return null

            // receive(32..39)=T2，transmit(40..47)=T3，单位是 1900 起的秒+小数
            val t2 = readTimestamp(response, 32) - NTP_EPOCH_DELTA_MS
            val t3 = readTimestamp(response, 40) - NTP_EPOCH_DELTA_MS
            if (t2 <= 0.0 || t3 <= 0.0) return null

            val offset = ((t2 - t1Wall) + (t3 - t4Wall)) / 2.0
            val delay = (t4Wall - t1Wall) - (t3 - t2)
            val mid = (t2 + t3) / 2.0

            return NtpResult(
                server = server,
                offsetMs = offset,
                rttMs = delay.coerceAtLeast(0.0),
                ntpTimeMs = mid.toLong()
            )
        }
    }

    private fun readTimestamp(buf: ByteArray, offset: Int): Double {
        var seconds = 0L
        for (i in 0 until 4) seconds = (seconds shl 8) or (buf[offset + i].toLong() and 0xFF)
        var fraction = 0L
        for (i in 0 until 4) fraction = (fraction shl 8) or (buf[offset + 4 + i].toLong() and 0xFF)
        return seconds * 1000.0 + fraction * 1000.0 / 4294967296.0
    }
}
