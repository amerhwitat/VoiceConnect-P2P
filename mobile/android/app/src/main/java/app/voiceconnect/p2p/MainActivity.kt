package app.voiceconnect.p2p

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject

class MainActivity : Activity() {
    private var engine = 0L
    private var selectedGuid = ""
    private lateinit var status: TextView
    private lateinit var peerList: LinearLayout
    private lateinit var message: EditText
    private val handler = Handler(Looper.getMainLooper())
    private val refreshTask = object : Runnable {
        override fun run() {
            refresh()
            handler.postDelayed(this, 1800)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        buildUi()
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            startNative()
        } else {
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 71)
        }
    }

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 24, 20, 16)
            setBackgroundColor(0xFF0B1424.toInt())
        }
        val title = TextView(this).apply {
            text = "VoiceConnect P2P"
            textSize = 25f
            setTextColor(0xFFF2F6FF.toInt())
        }
        status = TextView(this).apply {
            text = "Waiting for microphone permission…"
            textSize = 13f
            setTextColor(0xFF9FB5D5.toInt())
            setPadding(0, 8, 0, 14)
        }
        root.addView(title)
        root.addView(status)
        val actions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        actions.addView(button("Discover") { if (engine != 0L) NativeBridge.discover(engine) })
        actions.addView(button("Refresh") { refresh() })
        actions.addView(button("End call") { if (engine != 0L) NativeBridge.endCall(engine) })
        root.addView(actions)
        val heading = TextView(this).apply {
            text = "PEERS · tap a peer to select"
            textSize = 12f
            setTextColor(0xFF70C6FF.toInt())
            setPadding(0, 18, 0, 8)
        }
        root.addView(heading)
        val scroll = ScrollView(this)
        peerList = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        scroll.addView(peerList)
        root.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        message = EditText(this).apply {
            hint = "Write a message"
            setTextColor(0xFFF2F6FF.toInt())
            setHintTextColor(0xFF8193AD.toInt())
        }
        root.addView(message)
        val send = button("Send message") {
            val text = message.text.toString().trim()
            if (engine != 0L && selectedGuid.isNotEmpty() && text.isNotEmpty()) {
                NativeBridge.sendText(engine, selectedGuid, text)
                message.text.clear()
                refresh()
            } else {
                status.text = "Select an online or remembered peer before sending."
            }
        }
        root.addView(send)
        setContentView(root)
    }

    private fun button(label: String, action: () -> Unit) = Button(this).apply {
        text = label
        setOnClickListener { action() }
    }

    private fun startNative() {
        if (engine != 0L) return
        engine = NativeBridge.create(filesDir.absolutePath)
        status.text = if (engine != 0L) "Native C++ engine started" else "Engine failed: " + NativeBridge.lastError()
        refresh()
        handler.removeCallbacks(refreshTask)
        handler.post(refreshTask)
    }

    private fun refresh() {
        if (engine == 0L) return
        try {
            val data = JSONObject(NativeBridge.snapshot(engine))
            val online = data.optInt("online", 0)
            val known = data.optInt("known", 0)
            status.text = data.optString("state", "Unknown") + " · $online online / $known known · " + data.optString("ip", "")
            peerList.removeAllViews()
            val peers = data.optJSONArray("peers") ?: return
            for (i in 0 until peers.length()) {
                val peer = peers.getJSONObject(i)
                val guid = peer.optString("guid")
                val name = peer.optString("name", "Unknown peer")
                val onlinePeer = peer.optBoolean("online")
                val row = TextView(this).apply {
                    text = (if (onlinePeer) "●  " else "○  ") + name + "\n" + peer.optString("ip") + "  ·  " + guid.take(12)
                    textSize = 14f
                    setTextColor(if (guid == selectedGuid) 0xFF70C6FF.toInt() else 0xFFE5EDFA.toInt())
                    setPadding(12, 14, 12, 14)
                    setOnClickListener {
                        selectedGuid = guid
                        if (onlinePeer) {
                            val started = NativeBridge.callPeer(engine, guid)
                            status.text = if (started) "Calling $name…" else "Call could not be started"
                        } else {
                            status.text = "Selected $name · peer is offline"
                        }
                        refresh()
                    }
                }
                peerList.addView(row)
            }
        } catch (e: Exception) {
            status.text = "Status refresh failed: " + e.message
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, results)
        if (requestCode == 71 && results.isNotEmpty() && results[0] == PackageManager.PERMISSION_GRANTED) {
            startNative()
        } else {
            status.text = "Microphone permission denied; starting network/chat services without audio."\n            startNative()
        }
    }

    override fun onDestroy() {
        handler.removeCallbacks(refreshTask)
        if (engine != 0L) {
            NativeBridge.destroy(engine)
            engine = 0L
        }
        super.onDestroy()
    }
}
