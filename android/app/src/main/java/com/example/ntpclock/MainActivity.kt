package com.example.ntpclock

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.res.Configuration
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.text.SpannableString
import android.text.Spanned
import android.text.style.RelativeSizeSpan
import android.view.WindowManager
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.TextView
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone
import java.util.concurrent.Executors
import kotlin.math.abs

class MainActivity : Activity() {

    companion object {
        // 自动跟随的节奏与阈值
        private const val FOLLOW_SECONDS = 20
        private const val FOLLOW_MAX_STEP_MS = 3.0   // 单次最多调整 3 ms
        private const val FOLLOW_DEADBAND_MS = 5.0   // 差 5 ms 以内不动
        private const val LOG_LINES = 5

        private const val DEFAULT_SERVERS =
            "ntp.aliyun.com,ntp.tencent.com,ntp.ntsc.ac.cn,time.windows.com,cn.pool.ntp.org"

        private const val PREFS = "ntp"
        private const val KEY_OFFSET = "offset_ms"
        private const val KEY_SERVERS = "servers"
        private const val KEY_FOLLOW = "follow"
        private const val KEY_LANG = "lang"
        private const val KEY_LOG = "log"
    }

    private val main = Handler(Looper.getMainLooper())
    private val io = Executors.newSingleThreadExecutor()

    private lateinit var tvDate: TextView
    private lateinit var tvLang: TextView
    private lateinit var tvClock: TextView
    private lateinit var tvDiff: TextView
    private lateinit var tvNtp: TextView
    private lateinit var tvSys: TextView
    private lateinit var tvOffset: TextView
    private lateinit var tvShown: TextView
    private lateinit var tvStatus: TextView
    private lateinit var tvLog: TextView
    private lateinit var tvServers: TextView
    private lateinit var cbFollow: CheckBox
    private lateinit var btnMeasure: Button
    private lateinit var btnForce: Button

    private var langTag = "en"
    private lateinit var appLocale: Locale
    private lateinit var hmsFmt: SimpleDateFormat
    private lateinit var dateFmt: SimpleDateFormat

    /** 当前采用的补偿量（标准时间 - 本机时间），正数表示本机偏慢 */
    private var offsetMs = 0.0

    private var measuredOffset: Double? = null
    private var lastServer = ""
    private var lastRttMs = 0.0
    private var lastMeasureAt = 0L
    private var nextDueAt = 0L
    private var busy = false
    private var pendingForce = false
    private var followNote = ""

    // 记录按「类型|时间|参数」存，渲染时才套文案，切换语言后旧记录也跟着换语言
    private val logEntries = mutableListOf<String>()
    private var lastStatusSecond = -1L

    // ---------------------------------------------------------------- 语言

    override fun attachBaseContext(newBase: Context) {
        val tag = newBase.getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_LANG, "en") ?: "en"
        val locale = if (tag == "zh") Locale.SIMPLIFIED_CHINESE else Locale.US
        Locale.setDefault(locale)
        val config = Configuration(newBase.resources.configuration)
        config.setLocale(locale)
        super.attachBaseContext(newBase.createConfigurationContext(config))
    }

    private fun prefs() = getSharedPreferences(PREFS, MODE_PRIVATE)

    private fun switchLanguage() {
        val next = if (langTag == "zh") "en" else "zh"
        prefs().edit().putString(KEY_LANG, next).commit()
        recreate()
    }

    // ---------------------------------------------------------------- 生命周期

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        setContentView(R.layout.activity_main)

        langTag = prefs().getString(KEY_LANG, "en") ?: "en"
        appLocale = if (langTag == "zh") Locale.SIMPLIFIED_CHINESE else Locale.US
        hmsFmt = SimpleDateFormat("HH:mm:ss", Locale.US)
        dateFmt = SimpleDateFormat(getString(R.string.date_pattern), appLocale)

        tvDate = findViewById(R.id.tvDate)
        tvLang = findViewById(R.id.tvLang)
        tvClock = findViewById(R.id.tvClock)
        tvDiff = findViewById(R.id.tvDiff)
        tvNtp = findViewById(R.id.tvNtp)
        tvSys = findViewById(R.id.tvSys)
        tvOffset = findViewById(R.id.tvOffset)
        tvShown = findViewById(R.id.tvShown)
        tvStatus = findViewById(R.id.tvStatus)
        tvLog = findViewById(R.id.tvLog)
        tvServers = findViewById(R.id.tvServers)
        cbFollow = findViewById(R.id.cbFollow)
        btnMeasure = findViewById(R.id.btnMeasure)
        btnForce = findViewById(R.id.btnForce)

        offsetMs = prefs().getString(KEY_OFFSET, null)?.toDoubleOrNull() ?: 0.0
        cbFollow.isChecked = prefs().getBoolean(KEY_FOLLOW, false)

        tvServers.text = serversSummary()
        tvLang.setOnClickListener { switchLanguage() }

        btnMeasure.setOnClickListener { startMeasure(manual = true) }
        btnForce.setOnClickListener { startForceAlign() }

        cbFollow.setOnCheckedChangeListener { _, checked ->
            prefs().edit().putBoolean(KEY_FOLLOW, checked).apply()
            if (checked) {
                followNote = ""
                startMeasure(manual = false)
            }
            scheduleNext()
            updateStatus()
        }

        tvServers.setOnClickListener { editServers() }

        // 长按偏移量清零（回到系统原始时间）
        tvOffset.setOnLongClickListener {
            offsetMs = 0.0
            saveOffset()
            addLog("cleared", System.currentTimeMillis())
            renderClock()
            updateStatus()
            true
        }

        loadLog()
        renderLog()
        renderClock()
        updateDiffLine()
        startMeasure(manual = false)

        main.post(ticker)
    }

    override fun onDestroy() {
        main.removeCallbacksAndMessages(null)
        io.shutdownNow()
        super.onDestroy()
    }

    // ---------------------------------------------------------------- 渲染

    private val ticker = object : Runnable {
        override fun run() {
            renderClock()
            if (nextDueAt > 0 && System.currentTimeMillis() >= nextDueAt && !busy) {
                nextDueAt = 0
                startMeasure(manual = false)
            }
            val sec = System.currentTimeMillis() / 1000
            if (sec != lastStatusSecond) {
                lastStatusSecond = sec
                updateStatus()
            }
            main.postDelayed(this, 20)
        }
    }

    private fun renderClock() {
        val sysNow = System.currentTimeMillis()
        val shown = (sysNow + offsetMs).toLong()

        val hms = hmsFmt.format(Date(shown))
        val millis = "." + millisOf(shown)
        val text = SpannableString(hms + millis)
        text.setSpan(
            RelativeSizeSpan(0.5f),
            hms.length,
            hms.length + millis.length,
            Spanned.SPAN_EXCLUSIVE_EXCLUSIVE
        )
        tvClock.text = text

        tvDate.text = dateFmt.format(Date(shown)) + "   " + tzLabel()

        tvSys.text = hmsFmt.format(Date(sysNow)) + "." + millisOf(sysNow)
        tvOffset.text = "${signOf(offsetMs)}${fmt1(abs(offsetMs))} ms"
        tvShown.text = hms + "." + millisOf(shown)
    }

    private fun updateDiffLine() {
        val m = measuredOffset
        if (m == null) {
            tvDiff.text = getString(R.string.diff_unknown)
            tvDiff.setTextColor(resources.getColor(R.color.textDim))
            tvNtp.setTextColor(resources.getColor(R.color.textDim))
            tvNtp.text = getString(R.string.diff_sub_unknown)
            return
        }
        val mag = abs(m)
        val color = when {
            mag <= 5.0 -> R.color.accent
            mag <= 100.0 -> R.color.warn
            else -> R.color.bad
        }
        val word = getString(if (m > 0) R.string.word_slow else R.string.word_fast)
        tvDiff.text = getString(R.string.diff_prefix, signOf(m), fmt1(mag))
        tvDiff.setTextColor(resources.getColor(color))
        tvNtp.setTextColor(resources.getColor(color))
        tvNtp.text = getString(R.string.diff_sub, word, hmsFmt.format(Date(lastMeasureAt)))
    }

    private fun updateStatus() {
        if (lastMeasureAt == 0L) {
            tvStatus.text = getString(if (busy) R.string.status_measuring else R.string.status_idle)
            return
        }
        val parts = mutableListOf<String>()
        parts += lastServer
        parts += getString(R.string.status_rtt, fmt1(lastRttMs))
        parts += getString(R.string.status_measured, hmsFmt.format(Date(lastMeasureAt)))
        val left = if (nextDueAt > 0)
            ((nextDueAt - System.currentTimeMillis()) / 1000).coerceAtLeast(0) else -1
        if (left >= 0 && cbFollow.isChecked)
            parts += getString(R.string.status_next_follow, left.toString())
        var text = parts.joinToString("   ·   ")
        if (followNote.isNotEmpty()) text += "\n" + followNote
        tvStatus.text = text
    }

    private fun renderLog() {
        if (logEntries.isEmpty()) {
            tvLog.text = getString(R.string.log_empty)
            return
        }
        val lines = logEntries.mapNotNull { entry ->
            val p = entry.split("|")
            if (p.size < 5) return@mapNotNull null
            val t = hmsFmt.format(Date(p[1].toLongOrNull() ?: 0L))
            when (p[0]) {
                "cleared" -> getString(R.string.log_cleared, t)
                "adopt" -> getString(R.string.first_adopt, t, signed(p[2].toDoubleOrNull() ?: 0.0))
                "force" -> getString(R.string.force_aligned_log, t, signed(p[2].toDoubleOrNull() ?: 0.0))
                "follow" -> {
                    val target = p[2].toDoubleOrNull() ?: 0.0
                    val step = p[3].toDoubleOrNull() ?: 0.0
                    val remain = p[4].toDoubleOrNull() ?: 0.0
                    val word = getString(if (target > 0) R.string.word_slow else R.string.word_fast)
                    getString(R.string.follow_log, t, word, fmt1(abs(target)), signed(step), fmt1(abs(remain)))
                }
                else -> null
            }
        }
        tvLog.text = lines.joinToString("\n")
    }

    private fun addLog(kind: String, at: Long, a: Double = 0.0, b: Double = 0.0, c: Double = 0.0) {
        logEntries.add(0, "$kind|$at|$a|$b|$c")
        while (logEntries.size > LOG_LINES) logEntries.removeAt(logEntries.size - 1)
        prefs().edit().putString(KEY_LOG, logEntries.joinToString("\n")).apply()
        renderLog()
    }

    private fun loadLog() {
        val raw = prefs().getString(KEY_LOG, "") ?: ""
        logEntries.clear()
        if (raw.isNotEmpty()) logEntries.addAll(raw.split("\n").filter { it.split("|").size >= 5 })
    }

    // ---------------------------------------------------------------- 测量

    private fun servers(): List<String> {
        val raw = prefs().getString(KEY_SERVERS, DEFAULT_SERVERS) ?: DEFAULT_SERVERS
        return raw.split(",", "，", ";", "；", " ", "\n")
            .map { it.trim() }
            .filter { it.isNotEmpty() }
    }

    private fun serversSummary(): String {
        val list = servers()
        val head = list.firstOrNull() ?: "--"
        return if (list.size > 1)
            getString(R.string.servers_hint_more, head, list.size)
        else
            getString(R.string.servers_hint, head)
    }

    private fun startMeasure(manual: Boolean) {
        if (busy) return
        busy = true
        btnMeasure.isEnabled = false
        if (manual) tvStatus.text = getString(R.string.status_measuring)

        val list = servers()
        io.execute {
            val result = NtpClient(list).measure()
            main.post {
                busy = false
                btnMeasure.isEnabled = true
                val r = result.getOrNull()
                if (r == null) {
                    tvStatus.text = getString(
                        R.string.status_fail,
                        result.exceptionOrNull()?.message ?: ""
                    )
                    scheduleNext()
                } else {
                    onMeasured(r)
                }
            }
        }
    }

    private fun onMeasured(r: NtpResult) {
        lastServer = r.server
        lastRttMs = r.rttMs
        lastMeasureAt = System.currentTimeMillis()
        measuredOffset = r.offsetMs

        if (pendingForce) {
            pendingForce = false
            updateDiffLine()
            scheduleNext()
            showForceDialog(r)
            return
        }

        if (cbFollow.isChecked) {
            applyFollow(r.offsetMs)
        } else if (prefs().getString(KEY_OFFSET, null) == null) {
            // 第一次测量：还没有补偿量，直接采用
            offsetMs = r.offsetMs
            saveOffset()
            addLog("adopt", System.currentTimeMillis(), r.offsetMs)
        }

        updateDiffLine()
        renderClock()
        scheduleNext()
        updateStatus()
    }

    /** 自动跟随：只改补偿量，逐步逼近实测值 */
    private fun applyFollow(target: Double) {
        val err = target - offsetMs
        if (abs(err) <= FOLLOW_DEADBAND_MS) {
            followNote = getString(
                R.string.follow_tolerance,
                signed(err),
                fmt1(FOLLOW_DEADBAND_MS)
            )
            return
        }
        val step = err.coerceIn(-FOLLOW_MAX_STEP_MS, FOLLOW_MAX_STEP_MS)
        offsetMs += step
        saveOffset()

        val remain = target - offsetMs
        addLog("follow", System.currentTimeMillis(), target, step, remain)
        followNote = getString(R.string.follow_note, signed(step), fmt1(abs(remain)))
    }

    private fun scheduleNext() {
        val secs = if (cbFollow.isChecked) FOLLOW_SECONDS else 0
        nextDueAt = if (secs > 0) System.currentTimeMillis() + secs * 1000L else 0
    }

    // ---------------------------------------------------------------- 强制对齐

    private fun startForceAlign() {
        if (busy) return
        pendingForce = true
        tvStatus.text = getString(R.string.status_measuring)
        startMeasure(manual = false)
    }

    private fun showForceDialog(r: NtpResult) {
        val m = r.offsetMs
        val word = getString(if (m > 0) R.string.word_short_slow else R.string.word_short_fast)
        val message = getString(
            R.string.force_message,
            word,
            fmt1(abs(m)),
            fmt1(r.rttMs),
            fmt1(r.rttMs / 2.0),
            signed(offsetMs),
            signed(m)
        )
        AlertDialog.Builder(this)
            .setTitle(R.string.force_title)
            .setMessage(message)
            .setPositiveButton(R.string.force_ok) { _, _ ->
                offsetMs = m
                saveOffset()
                addLog("force", System.currentTimeMillis(), m)
                followNote = getString(R.string.force_note, signed(m))
                renderClock()
                updateDiffLine()
                updateStatus()
            }
            .setNegativeButton(R.string.force_cancel, null)
            .show()
    }

    // ---------------------------------------------------------------- 其它

    private fun editServers() {
        val edit = EditText(this)
        edit.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
        edit.setText(prefs().getString(KEY_SERVERS, DEFAULT_SERVERS))
        edit.setSelection(edit.text.length)

        val density = resources.displayMetrics.density
        val pad = (16 * density).toInt()
        val box = FrameLayout(this)
        box.setPadding(pad, pad / 2, pad, 0)
        box.addView(edit)

        AlertDialog.Builder(this)
            .setTitle(R.string.servers_edit_title)
            .setView(box)
            .setPositiveButton(R.string.save) { _, _ ->
                prefs().edit().putString(KEY_SERVERS, edit.text.toString().trim()).apply()
                tvServers.text = serversSummary()
                scheduleNext()
                startMeasure(manual = true)
            }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    private fun saveOffset() {
        prefs().edit().putString(KEY_OFFSET, offsetMs.toString()).apply()
    }

    private fun millisOf(ms: Long): String {
        var v = ms % 1000
        if (v < 0) v += 1000
        return String.format(Locale.US, "%03d", v)
    }

    private fun fmt1(v: Double): String = String.format(Locale.US, "%.1f", v)

    private fun signed(v: Double): String = (if (v >= 0) "+" else "-") + fmt1(abs(v))

    private fun signOf(v: Double): String = if (v >= 0) "+" else "-"

    private fun tzLabel(): String {
        val tz = TimeZone.getDefault()
        val totalMin = tz.getOffset(System.currentTimeMillis()) / 60000
        val sign = if (totalMin >= 0) "+" else "-"
        val h = abs(totalMin) / 60
        val m = abs(totalMin) % 60
        return String.format(Locale.US, "UTC%s%02d:%02d", sign, h, m)
    }
}
