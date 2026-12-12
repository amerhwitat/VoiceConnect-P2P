package app.voiceconnect.p2p

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Paint
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Base64
import android.view.Gravity
import android.widget.Button
import android.widget.EditText
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject
import java.io.ByteArrayOutputStream

class MainActivity : Activity() {
    private var engine = 0L
    private var selectedGuid = ""
    private var localAvatar = "🎙️"
    private lateinit var status: TextView
    private lateinit var peerList: LinearLayout
    private lateinit var message: EditText
    private lateinit var chatHistory: TextView
    private lateinit var avatarButton: Button
    private val handler = Handler(Looper.getMainLooper())
    private val refreshTask = object : Runnable {
        override fun run() { refresh(); handler.postDelayed(this, 1800) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        localAvatar = getPreferences(MODE_PRIVATE).getString("avatar", "🎙️") ?: "🎙️"
        buildUi()
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) startNative()
        else requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 71)
    }

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 24, 20, 16)
            setBackgroundColor(0xFF0B1424.toInt())
        }
        val header = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        val title = TextView(this).apply { text = "VoiceConnect P2P"; textSize = 25f; setTextColor(0xFFF2F6FF.toInt()) }
        avatarButton = button(localAvatar) { chooseAvatar() }
        header.addView(title, LinearLayout.LayoutParams(0, -2, 1f))
        header.addView(avatarButton)
        root.addView(header)
        status = TextView(this).apply {
            text = "Waiting for microphone permission…"; textSize = 13f
            setTextColor(0xFF9FB5D5.toInt()); setPadding(0, 8, 0, 14)
        }
        root.addView(status)
        val actions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        actions.addView(button("Discover") { if (engine != 0L) NativeBridge.discover(engine) })
        actions.addView(button("Group chat") { selectedGuid = ""; refresh() })
        actions.addView(button("Group call") {
            if (engine != 0L) status.text = if (NativeBridge.callGroup(engine)) "Group call started" else "No reachable peers for group call"
        })
        actions.addView(button("Refresh") { refresh() })
        actions.addView(button("End call") { if (engine != 0L) NativeBridge.endCall(engine) })
        root.addView(actions)
        root.addView(TextView(this).apply {
            text = "PEERS · tap a peer to select"; textSize = 12f
            setTextColor(0xFF70C6FF.toInt()); setPadding(0, 18, 0, 8)
        })
        val scroll = ScrollView(this)
        peerList = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        scroll.addView(peerList)
        root.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        chatHistory = TextView(this).apply {
            text = "Select a peer to view your conversation."
            textSize = 13f
            setTextColor(0xFFE5EDFA.toInt())
            setPadding(8, 10, 8, 10)
        }
        root.addView(chatHistory, LinearLayout.LayoutParams(-1, 110))
        message = EditText(this).apply {
            hint = "Write a message"; setTextColor(0xFFF2F6FF.toInt()); setHintTextColor(0xFF8193AD.toInt())
        }
        root.addView(message)
        val emojis = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        listOf("😊", "❤️", "👍", "🎉", "✨", "😂").forEach { emoji -> emojis.addView(button(emoji) { insertEmoji(emoji) }) }
        root.addView(emojis)
        root.addView(button("Send message") {
            val text = message.text.toString().trim()
            if (engine != 0L && selectedGuid.isNotEmpty() && text.isNotEmpty()) {
                NativeBridge.sendText(engine, selectedGuid, text); message.text.clear(); refresh()
            } else status.text = "Select an online or remembered peer before sending."
        })
        root.addView(button("Send to group / room") {
            val text = message.text.toString().trim()
            if (engine != 0L && text.isNotEmpty()) {
                NativeBridge.sendText(engine, "", text)
                message.text.clear()
                selectedGuid = ""
                refresh()
            } else status.text = "Enter a message first."
        })
        setContentView(root)
    }

    private fun button(label: String, action: () -> Unit) = Button(this).apply { text = label; setOnClickListener { action() } }

    private fun insertEmoji(emoji: String) {
        val start = message.selectionStart.coerceAtLeast(0)
        val end = message.selectionEnd.coerceAtLeast(start)
        message.text.replace(start, end, emoji)
    }

    private fun chooseAvatar() {
        val choices = arrayOf("🎙️", "🌟", "🦊", "🐼", "🦉", "🐬", "🌙", "🔥", "🌿", "🚀", "💎", "🎧")
        AlertDialog.Builder(this).setTitle("Choose your VoiceConnect avatar").setItems(choices) { _, which ->
            localAvatar = choices[which]
            avatarButton.text = localAvatar
            getPreferences(MODE_PRIVATE).edit().putString("avatar", localAvatar).apply()
            if (engine != 0L) status.text = if (NativeBridge.setAvatar(engine, avatarPngBase64(localAvatar)))
                "Avatar saved to your VoiceConnect profile." else "Could not save profile avatar."
        }.show()
    }

    private fun avatarPngBase64(emoji: String): String {
        val bitmap = Bitmap.createBitmap(128, 128, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        canvas.drawColor(0xFF123D78.toInt())
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply { textSize = 76f; textAlign = Paint.Align.CENTER }
        canvas.drawText(emoji, 64f, 88f, paint)
        val bytes = ByteArrayOutputStream()
        bitmap.compress(Bitmap.CompressFormat.PNG, 100, bytes)
        bitmap.recycle()
        return Base64.encodeToString(bytes.toByteArray(), Base64.NO_WRAP)
    }

    private fun startNative() {
        if (engine != 0L) return
        engine = NativeBridge.create(filesDir.absolutePath)
        status.text = if (engine != 0L) "Native C++ engine started" else "Engine failed: " + NativeBridge.lastError()
        if (engine != 0L) NativeBridge.setAvatar(engine, avatarPngBase64(localAvatar))
        refresh(); handler.removeCallbacks(refreshTask); handler.post(refreshTask)
    }

    private fun refresh() {
        if (engine == 0L) return
        try {
            val data = JSONObject(NativeBridge.snapshot(engine))
            status.text = data.optString("state", "Unknown") + " · " + data.optInt("online", 0) +
                " online / " + data.optInt("known", 0) + " known · " + data.optString("ip", "")
            peerList.removeAllViews()
            if (selectedGuid.isNotEmpty()) {
                val messages = org.json.JSONArray(NativeBridge.threadMessages(engine, selectedGuid))
                val lines = StringBuilder()
                for (m in 0 until messages.length()) {
                    val item = messages.getJSONObject(m)
                    lines.append(if (item.optBoolean("outgoing")) "You: " else "Peer: ")
                        .append(item.optString("text")).append("\n")
                }
                chatHistory.text = if (lines.isEmpty()) "No messages in this conversation yet." else lines.toString()
            }
            val peers = data.optJSONArray("peers") ?: return
            for (i in 0 until peers.length()) {
                val peer = peers.getJSONObject(i)
                val guid = peer.optString("guid")
                val name = peer.optString("name", "Unknown peer")
                val online = peer.optBoolean("online")
                val row = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.CENTER_VERTICAL
                    setPadding(8, 8, 8, 8)
                }
                val avatar = peer.optString("avatar")
                val avatarView = ImageView(this)
                val bitmap = if (avatar.isNotEmpty() && avatar.length < 2_000_000) {
                    try {
                        val bytes = Base64.decode(avatar, Base64.DEFAULT)
                        BitmapFactory.decodeByteArray(bytes, 0, bytes.size)
                    } catch (_: Exception) { null }
                } else null
                if (bitmap != null) avatarView.setImageBitmap(bitmap)
                else avatarView.setImageResource(android.R.drawable.sym_def_app_icon)
                row.addView(avatarView, LinearLayout.LayoutParams(48, 48))
                row.addView(TextView(this).apply {
                    text = (if (online) "●  " else "○  ") + name + if (guid == selectedGuid) "  ✓" else ""
                    textSize = 15f
                    setTextColor(if (guid == selectedGuid) 0xFF70C6FF.toInt() else 0xFFE5EDFA.toInt())
                    setPadding(12, 14, 12, 14)
                }, LinearLayout.LayoutParams(0, -2, 1f))
                row.setOnClickListener {
                    selectedGuid = guid
                    status.text = if (online && NativeBridge.callPeer(engine, guid)) "Calling $name…" else "Selected $name"
                    refresh()
                }
                peerList.addView(row)
            }
        } catch (e: Exception) { status.text = "Status refresh failed: " + e.message }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, results)
        if (requestCode == 71 && results.isNotEmpty() && results[0] == PackageManager.PERMISSION_GRANTED) startNative()
        else if (requestCode == 71) {
            status.text = "Microphone permission denied; starting network/chat services without audio."
            startNative()
        }
    }

    override fun onDestroy() {
        handler.removeCallbacks(refreshTask)
        if (engine != 0L) { NativeBridge.destroy(engine); engine = 0L }
        super.onDestroy()
    }
}
