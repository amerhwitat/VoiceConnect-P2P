package app.voiceconnect.p2p

object NativeBridge {
    init { System.loadLibrary("voiceconnect_mobile") }
    @JvmStatic external fun create(dataDir: String): Long
    @JvmStatic external fun destroy(handle: Long)
    @JvmStatic external fun snapshot(handle: Long): String
    @JvmStatic external fun discover(handle: Long)
    @JvmStatic external fun sendText(handle: Long, guid: String, text: String)
    @JvmStatic external fun callPeer(handle: Long, guid: String): Boolean
    @JvmStatic external fun callGroup(handle: Long): Boolean
    @JvmStatic external fun endCall(handle: Long)
    @JvmStatic external fun setAvatar(handle: Long, base64Png: String): Boolean
    @JvmStatic external fun threadMessages(handle: Long, guid: String): String
    @JvmStatic external fun lastError(): String
}
