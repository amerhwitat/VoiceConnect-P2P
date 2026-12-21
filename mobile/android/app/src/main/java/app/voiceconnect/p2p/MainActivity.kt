package app.voiceconnect.p2p

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
import android.os.Bundle
import android.os.Build
import android.net.wifi.WifiManager
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.app.AlertDialog
import android.text.InputType
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.URL
import javax.net.ssl.HttpsURLConnection

class MainActivity : Activity() {
    private var engine = 0L
    private var selectedAvatar = "🪐"
    private lateinit var titleLabel: TextView
    private var selectedGuid = ""
    private var multicastLock: WifiManager.MulticastLock? = null
    private lateinit var status: TextView
    private lateinit var peerList: LinearLayout
    private lateinit var message: EditText
    private lateinit var chatHistory: TextView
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
        val required = mutableListOf(Manifest.permission.RECORD_AUDIO)
        if (Build.VERSION.SDK_INT >= 33) required.add(Manifest.permission.NEARBY_WIFI_DEVICES)
        val missing = required.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
        if (missing.isEmpty()) startNative() else requestPermissions(missing.toTypedArray(), 71)
    }

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 24, 20, 16)
            setBackgroundColor(0xFF0B1424.toInt())
        }
        titleLabel = TextView(this).apply {
            text = "$selectedAvatar VoiceConnect P2P"
            textSize = 25f
            setTextColor(0xFFF2F6FF.toInt())
        }
        status = TextView(this).apply {
            text = "Waiting for microphone permission…"
            textSize = 13f
            setTextColor(0xFF9FB5D5.toInt())
            setPadding(0, 8, 0, 14)
        }
        root.addView(titleLabel)
        root.addView(button("Choose avatar") { chooseAvatar() })
        root.addView(status)
        val actions = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val primaryActions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        primaryActions.addView(button("Discover") { if (engine != 0L) NativeBridge.discover(engine) })
        primaryActions.addView(button("Refresh") { refresh() })
        primaryActions.addView(button("End call") { if (engine != 0L) NativeBridge.endCall(engine) })
        val groupActions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        groupActions.addView(button("Group chat") { selectedGuid = ""; refresh() })
        groupActions.addView(button("Group call") {
            if (engine != 0L) status.text = if (NativeBridge.callGroup(engine)) "Group call started" else "No reachable peers for group call"
        })
        val directoryActions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        directoryActions.addView(button("Room directory") { promptRoomDirectory() })
        directoryActions.addView(button("Internet peers") { promptPeerDirectory() })
        actions.addView(primaryActions)
        actions.addView(groupActions)
        actions.addView(directoryActions)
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
        root.addView(button("Send to group / room") {
            val text = message.text.toString().trim()
            if (engine != 0L && text.isNotEmpty()) {
                NativeBridge.sendText(engine, "", text)
                message.text.clear()
                selectedGuid = ""
                refresh()
            } else status.text = "Enter a message first."
        })
        val chatHeading = TextView(this).apply {
            text = "CHAT · group or selected peer"
            textSize = 12f
            setTextColor(0xFF70C6FF.toInt())
            setPadding(0, 14, 0, 6)
        }
        root.addView(chatHeading)
        chatHistory = TextView(this).apply {
            text = "No group messages yet."
            textSize = 13f
            setTextColor(0xFFE5EDFA.toInt())
            setBackgroundColor(0xFF111F35.toInt())
            setPadding(12, 10, 12, 10)
        }
        root.addView(chatHistory, LinearLayout.LayoutParams(-1, 180))
        setContentView(root)
    }

    private fun chooseAvatar() {
        val avatars = arrayOf("🪐 Orbit", "☄️ Comet", "🌊 Wave", "✨ Spark", "🦊 Fox", "🦉 Owl", "🐈 Cat", "🐕 Dog", "🍃 Leaf", "🌸 Flower", "🏔️ Mountain", "🤖 Robot", "🛰️ Satellite", "🌙 Moon", "☀️ Sun", "💜 Heart")
        AlertDialog.Builder(this).setTitle("Choose your avatar").setItems(avatars) { _, which ->
            selectedAvatar = avatars[which].substringBefore(" ")
            titleLabel.text = "$selectedAvatar VoiceConnect P2P"
        }.setNegativeButton("Cancel", null).show()
    }

    private fun button(label: String, action: () -> Unit) = Button(this).apply {
        text = label
        setOnClickListener { action() }
    }


    private fun promptRoomDirectory() {
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 8, 24, 0)
        }
        val endpoint = EditText(this).apply {
            hint = "https://host/v1/discovery/rooms"
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
        }
        val token = EditText(this).apply {
            hint = "Bearer token (not saved)"
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        }
        panel.addView(endpoint)
        panel.addView(token)
        AlertDialog.Builder(this)
            .setTitle("Authenticated room discovery")
            .setView(panel)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Fetch") { _, _ ->
                fetchRoomDirectory(endpoint.text.toString().trim(), token.text.toString())
            }
            .show()
    }


    private fun promptPeerDirectory() {
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 8, 24, 0)
        }
        val endpoint = EditText(this).apply {
            hint = "https://host/v1/discovery/peers"
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
        }
        val token = EditText(this).apply {
            hint = "Bearer token (not saved)"
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        }
        panel.addView(endpoint)
        panel.addView(token)
        AlertDialog.Builder(this)
            .setTitle("Authenticated internet peer discovery")
            .setView(panel)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Discover") { _, _ ->
                fetchPeerDirectory(endpoint.text.toString().trim(), token.text.toString())
            }
            .show()
    }

    private fun fetchPeerDirectory(endpoint: String, bearerToken: String) {
        val parsedEndpoint = try { URL(endpoint) } catch (_: Exception) { null }
        if (parsedEndpoint == null || parsedEndpoint.protocol != "https" || parsedEndpoint.userInfo != null || bearerToken.length < 32) {
            status.text = "Use an HTTPS directory URL and a valid bearer token."
            return
        }
        status.text = "Fetching authenticated peer directory…"
        Thread {
            var connection: HttpsURLConnection? = null
            try {
                val url = URL(endpoint)
                connection = (url.openConnection() as HttpsURLConnection).apply {
                    requestMethod = "GET"
                    connectTimeout = 8000
                    readTimeout = 8000
                    instanceFollowRedirects = false
                    setRequestProperty("Authorization", "Bearer $bearerToken")
                    setRequestProperty("Accept", "application/json")
                    setRequestProperty("Cache-Control", "no-store")
                }
                val code = connection.responseCode
                if (code != 200) throw IllegalStateException("Peer directory returned HTTP $code")
                if (connection.contentLengthLong > 1024L * 1024L)
                    throw IllegalStateException("Peer directory response exceeds 1 MiB")
                val output = ByteArrayOutputStream()
                connection.inputStream.use { input ->
                    val buffer = ByteArray(8192)
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        if (output.size() + count > 1024 * 1024)
                            throw IllegalStateException("Peer directory response exceeds 1 MiB")
                        output.write(buffer, 0, count)
                    }
                }
                val json = output.toString(Charsets.UTF_8.name())
                val accepted = NativeBridge.mergePeerDirectory(engine, json)
                runOnUiThread {
                    status.text = if (accepted) "Internet peer directory updated; peers remain pending approval." else
                        "Peer directory response rejected: " + NativeBridge.lastError()
                    refresh()
                }
            } catch (e: Exception) {
                runOnUiThread { status.text = "Peer discovery failed: " + (e.message ?: "network error") }
            } finally {
                connection?.disconnect()
            }
        }.start()
    }

    private fun fetchRoomDirectory(endpoint: String, bearerToken: String) {
        val parsedEndpoint = try { URL(endpoint) } catch (_: Exception) { null }
        if (parsedEndpoint == null || parsedEndpoint.protocol != "https" || parsedEndpoint.userInfo != null || bearerToken.length < 32) {
            status.text = "Use an HTTPS directory URL and a valid bearer token."
            return
        }
        status.text = "Fetching authenticated room directory…"
        Thread {
            var connection: HttpsURLConnection? = null
            try {
                connection = (URL(endpoint).openConnection() as HttpsURLConnection).apply {
                    requestMethod = "GET"
                    connectTimeout = 8000
                    readTimeout = 8000
                    instanceFollowRedirects = false
                    setRequestProperty("Authorization", "Bearer $bearerToken")
                    setRequestProperty("Accept", "application/json")
                    setRequestProperty("Cache-Control", "no-store")
                }
                val code = connection.responseCode
                if (code != 200) throw IllegalStateException("Directory returned HTTP $code")
                if (connection.contentLengthLong > 1024L * 1024L)
                    throw IllegalStateException("Directory response exceeds 1 MiB")
                val output = ByteArrayOutputStream()
                connection.inputStream.use { input ->
                    val buffer = ByteArray(8192)
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        if (output.size() + count > 1024 * 1024)
                            throw IllegalStateException("Directory response exceeds 1 MiB")
                        output.write(buffer, 0, count)
                    }
                }
                val json = output.toString(Charsets.UTF_8.name())
                val accepted = NativeBridge.mergeRoomDirectory(engine, json)
                runOnUiThread {
                    status.text = if (accepted) "Room directory updated and saved." else
                        "Directory response rejected: " + NativeBridge.lastError()
                }
            } catch (e: Exception) {
                runOnUiThread { status.text = "Room directory failed: " + (e.message ?: "network error") }
            } finally {
                connection?.disconnect()
            }
        }.start()
    }

    private fun startNative() {
        if (engine != 0L) return
        engine = NativeBridge.create(filesDir.absolutePath)
        status.text = if (engine != 0L) "Native C++ engine started" else "Engine failed: " + NativeBridge.lastError()
        if (engine != 0L) acquireMulticastLock()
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
            val roomCount = data.optJSONArray("rooms")?.length() ?: 0
            val internetPeerCount = data.optJSONArray("discoveredPeers")?.length() ?: 0
            status.text = data.optString("state", "Unknown") + " · $online online / $known known · $roomCount rooms · $internetPeerCount internet peers · " + data.optString("ip", "")
            peerList.removeAllViews()
            renderChatHistory()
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
            val internetPeers = data.optJSONArray("discoveredPeers")
            if (internetPeers != null && internetPeers.length() > 0) {
                peerList.addView(TextView(this).apply {
                    text = "INTERNET PEERS · PENDING APPROVAL"
                    textSize = 12f
                    setTextColor(0xFF70C6FF.toInt())
                    setPadding(12, 18, 12, 6)
                })
                for (i in 0 until internetPeers.length()) {
                    val peer = internetPeers.getJSONObject(i)
                    peerList.addView(TextView(this).apply {
                        text = peer.optString("displayName") + "\n" +
                            peer.optString("peerId") + " · Pending; identity not verified"
                        textSize = 13f
                        setTextColor(0xFFE5EDFA.toInt())
                        setPadding(12, 10, 12, 10)
                    })
                }
            }
            val rooms = data.optJSONArray("rooms")
            if (rooms != null && rooms.length() > 0) {
                peerList.addView(TextView(this).apply {
                    text = "DISCOVERABLE ROOMS"
                    textSize = 12f
                    setTextColor(0xFF70C6FF.toInt())
                    setPadding(12, 18, 12, 6)
                })
                for (i in 0 until rooms.length()) {
                    val room = rooms.getJSONObject(i)
                    peerList.addView(TextView(this).apply {
                        text = room.optString("id") + " · " + room.optInt("peerCount") + " participants"
                        textSize = 13f
                        setTextColor(0xFFE5EDFA.toInt())
                        setPadding(12, 10, 12, 10)
                    })
                }
            }
        } catch (e: Exception) {
            status.text = "Status refresh failed: " + e.message
        }
    }

    private fun renderChatHistory() {
        if (engine == 0L) return
        try {
            val messages = org.json.JSONArray(NativeBridge.threadMessages(engine, selectedGuid))
            val lines = StringBuilder()
            for (m in 0 until messages.length()) {
                val item = messages.getJSONObject(m)
                lines.append(if (item.optBoolean("outgoing")) "You: " else "Peer: ")
                    .append(item.optString("text")).append("\n")
            }
            chatHistory.text = if (lines.isEmpty()) {
                if (selectedGuid.isEmpty()) "No group messages yet." else "No messages in this conversation yet."
            } else lines.toString()
        } catch (e: Exception) {
            chatHistory.text = "Chat history unavailable: ${e.message}"
        }
    }

    private fun acquireMulticastLock() {
        if (multicastLock?.isHeld == true) return
        val wifi = applicationContext.getSystemService(WIFI_SERVICE) as WifiManager
        multicastLock = wifi.createMulticastLock("VoiceConnectP2P").apply {
            setReferenceCounted(false)
            acquire()
        }
    }

    private fun releaseMulticastLock() {
        multicastLock?.let { if (it.isHeld) it.release() }
    }

    override fun onResume() {
        super.onResume()
        if (engine != 0L) acquireMulticastLock()
    }

    override fun onPause() {
        releaseMulticastLock()
        super.onPause()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, results)
        if (requestCode == 71) {
            if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
                status.text = "Microphone permission denied; network and chat remain available."
            } else if (Build.VERSION.SDK_INT >= 33 &&
                checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) != PackageManager.PERMISSION_GRANTED) {
                status.text = "Nearby Wi-Fi permission denied; LAN discovery may be limited."
            }
            startNative()
        }
    }

    override fun onDestroy() {
        handler.removeCallbacks(refreshTask)
        releaseMulticastLock()
        if (engine != 0L) {
            NativeBridge.destroy(engine)
            engine = 0L
        }
        super.onDestroy()
    }
}
