package de.daniel.wuerfel

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioPlaybackCaptureConfiguration
import android.media.AudioRecord
import android.media.MediaRecorder
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.IBinder
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress

/**
 * Schickt den Ton des Handys (oder das Mikrofon) per UDP an den Würfel.
 * Paketformat wie tools/cube_audio.py am PC: "AUD1" + 320 Samples (16 kHz, mono, int16 little endian) = 20 ms.
 */
class AudioService : Service() {

    companion object {
        const val EXTRA_HOST = "host"
        const val EXTRA_PORT = "port"
        const val EXTRA_MIC = "mic"          // true = Mikrofon, false = Ton, der auf dem Handy läuft
        const val EXTRA_CODE = "code"        // Ergebnis der Bildschirmaufnahme-Freigabe
        const val EXTRA_DATA = "data"
        const val ACTION_STOP = "de.daniel.wuerfel.STOP"

        @Volatile var running = false
        @Volatile var packets = 0L
        @Volatile var peak = 0              // lauteste Stelle der letzten ca. 1 s (0..32767), zur Anzeige
        @Volatile var silentPackets = 0L    // Pakete in Folge, die nur Stille enthielten
        @Volatile var error: String? = null

        private const val CHANNEL = "ton"
        private const val NOTIF_ID = 7
        private const val RATE = 48000                 // Aufnahme, wird auf 16 kHz heruntergerechnet
        private const val FRAME_IN = 960               // 20 ms bei 48 kHz
        private const val FRAME_OUT = 320              // 20 ms bei 16 kHz
    }

    private var thread: Thread? = null
    @Volatile private var stopFlag = false
    private var projection: MediaProjection? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent == null || intent.action == ACTION_STOP) {
            stopSelf()
            return START_NOT_STICKY
        }
        if (running) return START_NOT_STICKY

        val host = intent.getStringExtra(EXTRA_HOST) ?: run { stopSelf(); return START_NOT_STICKY }
        val port = intent.getIntExtra(EXTRA_PORT, 9876)
        val mic = intent.getBooleanExtra(EXTRA_MIC, false)

        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(NotificationChannel(CHANNEL, "Ton zu CubePi75", NotificationManager.IMPORTANCE_LOW))
        val stopIntent = Intent(this, AudioService::class.java).setAction(ACTION_STOP)
        val stopPi = android.app.PendingIntent.getService(this, 0, stopIntent, android.app.PendingIntent.FLAG_IMMUTABLE)
        val openPi = android.app.PendingIntent.getActivity(this, 1, Intent(this, MainActivity::class.java), android.app.PendingIntent.FLAG_IMMUTABLE)
        val notif: Notification = Notification.Builder(this, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setContentTitle("CubePi75: Ton wird gesendet")
            .setContentText(if (mic) "Mikrofon → $host" else "Handy-Ton → $host")
            .setContentIntent(openPi)
            .addAction(Notification.Action.Builder(null, "Stopp", stopPi).build())
            .setOngoing(true)
            .build()

        // Der Dienst muss im Vordergrund laufen, bevor die Aufnahme beginnt (Android verlangt das für Mikrofon und Bildschirmfreigabe)
        try {
            if (Build.VERSION.SDK_INT >= 30) {
                val type = if (mic) ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE else ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
                startForeground(NOTIF_ID, notif, type)
            } else if (Build.VERSION.SDK_INT >= 29 && !mic) {
                startForeground(NOTIF_ID, notif, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
            } else {
                startForeground(NOTIF_ID, notif)
            }
        } catch (e: Exception) {
            error = "Vordergrunddienst: ${e.message}"
            stopSelf()
            return START_NOT_STICKY
        }

        val rec: AudioRecord? = try {
            buildRecorder(intent, mic)
        } catch (e: Exception) {
            error = "Aufnahme: ${e.message}"
            null
        }
        if (rec == null) {
            if (error == null) error = "Aufnahme konnte nicht gestartet werden"
            stopSelf()
            return START_NOT_STICKY
        }

        error = null
        packets = 0
        peak = 0
        silentPackets = 0
        stopFlag = false
        running = true
        val channels = if (mic) 1 else 2
        thread = Thread { loop(rec, channels, host, port) }.also {
            it.name = "wuerfel-ton"
            it.start()
        }
        return START_NOT_STICKY
    }

    private fun buildRecorder(intent: Intent, mic: Boolean): AudioRecord {
        val channelMask = if (mic) AudioFormat.CHANNEL_IN_MONO else AudioFormat.CHANNEL_IN_STEREO
        val channels = if (mic) 1 else 2
        val format = AudioFormat.Builder()
            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
            .setSampleRate(RATE)
            .setChannelMask(channelMask)
            .build()
        val minBuf = AudioRecord.getMinBufferSize(RATE, channelMask, AudioFormat.ENCODING_PCM_16BIT)
        val bufBytes = maxOf(minBuf, FRAME_IN * channels * 2 * 8)
        val builder = AudioRecord.Builder().setAudioFormat(format).setBufferSizeInBytes(bufBytes)
        if (mic) {
            builder.setAudioSource(MediaRecorder.AudioSource.MIC)
        } else {
            if (Build.VERSION.SDK_INT < 29) throw IllegalStateException("Handy-Ton braucht Android 10 oder neuer")
            val code = intent.getIntExtra(EXTRA_CODE, 0)
            @Suppress("DEPRECATION")
            val data: Intent = intent.getParcelableExtra<Intent>(EXTRA_DATA) ?: throw IllegalStateException("Freigabe fehlt")
            val mpm = getSystemService(Context.MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
            val proj = mpm.getMediaProjection(code, data) ?: throw IllegalStateException("Freigabe abgelehnt")
            proj.registerCallback(object : MediaProjection.Callback() {
                override fun onStop() {
                    stopSelf()
                }
            }, null)
            projection = proj
            val cfg = AudioPlaybackCaptureConfiguration.Builder(proj)
                .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
                .addMatchingUsage(AudioAttributes.USAGE_GAME)
                .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
                .build()
            builder.setAudioPlaybackCaptureConfig(cfg)
        }
        val rec = builder.build()
        if (rec.state != AudioRecord.STATE_INITIALIZED) {
            rec.release()
            throw IllegalStateException("AudioRecord nicht bereit (Berechtigung Mikrofon erteilt?)")
        }
        return rec
    }

    private fun loop(rec: AudioRecord, channels: Int, host: String, port: Int) {
        var socket: DatagramSocket? = null
        try {
            socket = DatagramSocket()
            val addr = InetAddress.getByName(host)
            val inBuf = ShortArray(FRAME_IN * channels)
            val out = ByteArray(4 + FRAME_OUT * 2)
            out[0] = 'A'.code.toByte(); out[1] = 'U'.code.toByte(); out[2] = 'D'.code.toByte(); out[3] = '1'.code.toByte()
            val pkt = DatagramPacket(out, out.size, addr, port)
            rec.startRecording()
            while (!stopFlag) {
                // genau 20 ms lesen (blockiert, bis alles da ist)
                var got = 0
                while (got < inBuf.size && !stopFlag) {
                    val n = rec.read(inBuf, got, inBuf.size - got)
                    if (n <= 0) { Thread.sleep(5); if (n < 0) { error = "Lesefehler $n"; stopFlag = true }; continue }
                    got += n
                }
                if (stopFlag || got < inBuf.size) break
                // 48 kHz -> 16 kHz: je 3 Frames mitteln (einfacher Tiefpass), Kanäle zu mono mischen
                var p = 0
                val per = 3 * channels
                for (i in 0 until FRAME_OUT) {
                    var s = 0
                    for (k in 0 until per) s += inBuf[p + k].toInt()
                    p += per
                    val v = s / per
                    out[4 + 2 * i] = (v and 0xFF).toByte()
                    out[5 + 2 * i] = ((v shr 8) and 0xFF).toByte()
                }
                // Pegel: lauteste Stelle dieses Pakets, Anzeige fällt langsam ab
                var mx = 0
                for (j in inBuf.indices) { val x = inBuf[j].toInt(); val ax = if (x < 0) -x else x; if (ax > mx) mx = ax }
                peak = if (mx >= peak) mx else peak - peak / 40
                if (mx == 0) silentPackets++ else silentPackets = 0
                socket.send(pkt)
                packets++
            }
        } catch (e: Exception) {
            if (!stopFlag) error = "Senden: ${e.message}"
        } finally {
            try { rec.stop() } catch (_: Exception) {}
            rec.release()
            socket?.close()
            running = false
            stopSelf()
        }
    }

    override fun onDestroy() {
        stopFlag = true
        try { thread?.join(500) } catch (_: Exception) {}
        projection?.stop()
        projection = null
        running = false
        super.onDestroy()
    }
}
