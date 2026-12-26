package de.daniel.wuerfel

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.app.TimePickerDialog
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.drawable.GradientDrawable
import android.graphics.Typeface
import android.media.ExifInterface
import android.media.projection.MediaProjectionManager
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.net.Uri
import android.net.wifi.ScanResult
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.OpenableColumns
import android.provider.Settings
import android.text.Editable
import android.text.InputFilter
import android.text.InputType
import android.text.TextUtils
import android.text.TextWatcher
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.HorizontalScrollView
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayInputStream
import java.net.Inet4Address
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

/**
 * Fernbedienung für den LED-Würfel (Raspberry Pi, pi_cube --web).
 * Sie spricht dieselbe Schnittstelle wie die Webseite: /api/state, /api/list, /api/set?...
 * Der Würfel wird im WLAN gesucht (Port 80, Antwort von /api/state); Ton vom Handy geht per UDP an Port 9876.
 */
class MainActivity : Activity() {

    private companion object { var splashDone = false }

    private val bg = Color.rgb(14, 16, 22)
    private val panel = Color.rgb(26, 28, 40)
    private val good = Color.rgb(70, 210, 120)
    private val warn = Color.rgb(255, 176, 32)
    private val bad = Color.rgb(255, 80, 90)
    private val accent = Color.rgb(176, 80, 255)
    private val textCol = Color.rgb(230, 230, 240)
    private val dim = Color.rgb(140, 140, 160)

    private val io = Executors.newFixedThreadPool(3)
    private val ui = Handler(Looper.getMainLooper())

    private var host: String? = null
    private var searching = false
    private var polling = false

    private val names = ArrayList<String>()
    private var curAnim = -1
    private var listId = -1
    private var filter = ""

    private var guard = false                 // true, solange die Oberfläche vom Würfel-Zustand gesetzt wird
    private var seekTouching = false
    private var autoSeconds = -1

    private lateinit var statusText: TextView
    private lateinit var hostEdit: EditText
    private lateinit var seek: SeekBar
    private lateinit var seekLabel: TextView
    private lateinit var autoButtons: List<Pair<Int, TextView>>
    private lateinit var imuSwitch: Switch
    private lateinit var imuInfo: TextView
    private lateinit var musicSwitch: Switch
    private lateinit var micBox: CheckBox
    private lateinit var musicInfo: TextView
    private lateinit var musicHint: TextView
    private lateinit var levelBar: ProgressBar
    private lateinit var nowName: TextView
    private lateinit var nowSub: TextView
    private lateinit var dot: View
    private lateinit var topStatus: TextView
    private lateinit var filterEdit: EditText
    private lateinit var chipRow: LinearLayout
    private lateinit var gridBox: LinearLayout
    private lateinit var hintText: TextView
    private lateinit var testBox: LinearLayout
    private lateinit var settingsView: View
    private lateinit var galleryView: View
    private lateinit var imgCard: LinearLayout
    private lateinit var updCard: LinearLayout
    private lateinit var ghStatus: TextView
    private lateinit var liveView: View
    private lateinit var liveCard: LinearLayout
    private lateinit var liveSummary: TextView
    private lateinit var liveStatus: TextView
    private lateinit var liveInfo: TextView
    private lateinit var livePlace: TextView
    private lateinit var liveQuery: EditText
    private lateinit var liveResBox: LinearLayout
    private lateinit var liveOptBox: LinearLayout
    private lateinit var livePagesBox: LinearLayout
    private lateinit var liveFxBox: LinearLayout
    private lateinit var liveWp: SeekBar
    private lateinit var liveRf: SeekBar
    private lateinit var liveCp: SeekBar
    private lateinit var liveWpLabel: TextView
    private lateinit var liveRfLabel: TextView
    private lateinit var liveCpLabel: TextView
    private var liveTouch = false
    private lateinit var alarmView: View
    private lateinit var alarmCard: LinearLayout
    private lateinit var padCard: LinearLayout
    private lateinit var padBtSwitch: Switch
    private var padBtGuard = false
    private var padBtUntil = 0L
    private lateinit var alarmSummary: TextView
    private lateinit var ringBar: LinearLayout
    private lateinit var ringText: TextView
    private lateinit var alStatus: TextView
    private lateinit var alTimerStat: TextView
    private lateinit var alMin: EditText
    private lateinit var alSec: EditText
    private lateinit var alCtlRow: LinearLayout
    private lateinit var alPauseBtn: Button
    private lateinit var alListBox: LinearLayout
    private lateinit var alSandBox: LinearLayout
    private lateinit var alPlanBox: LinearLayout
    private lateinit var alNightBox: LinearLayout
    private lateinit var alPlanStat: TextView
    private lateinit var alSandDur: SeekBar
    private lateinit var alSandLabel: TextView
    private var alTouch = false
    private var alBusy = false
    private var alSig = ""
    private var alJson: JSONObject? = null
    private lateinit var imgSummary: TextView
    private lateinit var galGrid: LinearLayout
    private lateinit var galSel: LinearLayout
    private lateinit var galStatus: TextView
    private lateinit var upModeBox: LinearLayout
    private lateinit var upFitBox: LinearLayout
    private lateinit var upFxBox: LinearLayout
    private lateinit var upMvBox: LinearLayout
    private lateinit var upNameEdit: EditText

    private val autoChoices = listOf(0 to "Aus", 10 to "10 s", 30 to "30 s", 60 to "1 min", 300 to "5 min")

    // ---------------------------------------------------------------- Aufbau

    override fun onResume() {
        super.onResume()
        // Das Handy kann das WLAN gewechselt haben (z. B. in den Einstellungen): wieder an das aktuelle WLAN binden
        bindToWifi()
        if (this::wlanView.isInitialized && wlanView.visibility == View.VISIBLE) wlanRefresh()
        if (this::ghStatus.isInitialized) checkGithub(false)
        ui.removeCallbacks(alarmPoll)
        ui.post(alarmPoll)
    }

    override fun onPause() {
        ui.removeCallbacks(alarmPoll)
        super.onPause()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor = bg
        window.navigationBarColor = bg
        bindToWifi()
        buildUi()
        host = getSharedPreferences("cube", MODE_PRIVATE).getString("host", null)
        hostEdit.setText(host ?: "")
        if (host != null) connectTo(host!!) else search()
    }

    private fun dp(v: Int): Int = (v * resources.displayMetrics.density + 0.5f).toInt()

    private val MATCH = ViewGroup.LayoutParams.MATCH_PARENT
    private val WRAP = ViewGroup.LayoutParams.WRAP_CONTENT

    private fun rounded(color: Int, radiusDp: Int, stroke: Int = 0, strokeDp: Int = 0): GradientDrawable =
        GradientDrawable().apply {
            setColor(color)
            cornerRadius = dp(radiusDp).toFloat()
            if (strokeDp > 0) setStroke(dp(strokeDp), stroke)
        }

    private fun oval(color: Int): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.OVAL
            setColor(color)
        }

    private fun label(text: String, size: Float = 15f, color: Int = textCol, bold: Boolean = false): TextView =
        TextView(this).apply {
            this.text = text
            textSize = size
            setTextColor(color)
            if (bold) setTypeface(null, Typeface.BOLD)
        }

    private fun button(text: String, onClick: () -> Unit): Button =
        Button(this).apply {
            this.text = text
            isAllCaps = false
            textSize = 14f
            setTextColor(textCol)
            background = rounded(Color.rgb(48, 51, 70), 12)
            stateListAnimator = null
            minimumHeight = dp(44)
            minHeight = dp(44)
            setOnClickListener { onClick() }
        }

    private fun chip(text: String, selected: Boolean, onClick: () -> Unit): TextView =
        TextView(this).apply {
            this.text = text
            textSize = 13f
            gravity = Gravity.CENTER
            setTextColor(if (selected) Color.WHITE else textCol)
            background = rounded(if (selected) accent else Color.rgb(40, 43, 60), 18)
            setPadding(dp(14), dp(8), dp(14), dp(8))
            isClickable = true
            setOnClickListener { onClick() }
        }

    private fun styleChip(v: TextView, selected: Boolean) {
        v.setTextColor(if (selected) Color.WHITE else textCol)
        v.background = rounded(if (selected) accent else Color.rgb(40, 43, 60), 18)
    }

    private fun row(vararg views: View, weights: Boolean = true): LinearLayout =
        LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            for (v in views) {
                val lp = if (weights) LinearLayout.LayoutParams(0, WRAP, 1f)
                else LinearLayout.LayoutParams(WRAP, WRAP)
                lp.setMargins(dp(2), dp(2), dp(2), dp(2))
                addView(v, lp)
            }
        }

    private fun card(vararg views: View): LinearLayout =
        LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(panel, 16)
            setPadding(dp(14), dp(12), dp(14), dp(12))
            for (v in views) addView(v, LinearLayout.LayoutParams(MATCH, WRAP))
            val lp = LinearLayout.LayoutParams(MATCH, WRAP)
            lp.setMargins(0, 0, 0, dp(10))
            layoutParams = lp
        }

    // ---------------------------------------------------------------- Animationen: Namen, Kategorien, Favoriten

    private class Entry(val idx: Int, val raw: String, val title: String, val cat: String, val hidden: Boolean)

    private val entries = ArrayList<Entry>()
    private var selCat = ""                   // "" = noch nicht gewählt, "fav", "all" oder der Name einer Kategorie
    private var lastRendered = -2

    private val catOrder = listOf("Bilder", "Natur", "Weltraum", "Physik", "Muster", "Spiele", "Hologramme", "Musik", "Licht", "Shader", "Weitere")

    // Roh-Name vom Würfel -> (schöner Name, Kategorie). Unbekannte Namen landen unter "Weitere".
    private val catalog: Map<String, Pair<String, String>> = listOf(
        Triple("sanduhr", "Sanduhr", "Weitere"), Triple("timer", "Timer", "Weitere"), Triple("regen", "Regen", "Natur"), Triple("feuer", "Feuer", "Natur"), Triple("blitze", "Blitze", "Natur"),
        Triple("wasser", "Wasser", "Natur"), Triple("schnee", "Schnee", "Natur"), Triple("aurora", "Polarlicht", "Natur"),
        Triple("gluehwuermchen", "Glühwürmchen", "Natur"), Triple("wellen", "Wellen", "Natur"), Triple("rauch", "Rauch", "Natur"),
        Triple("seifenblase", "Seifenblase", "Natur"), Triple("korallen", "Korallen", "Natur"), Triple("tageshimmel", "Tageshimmel", "Natur"), Triple("wetterszene", "Wetterszene", "Natur"), Triple("kantenlauf", "Kantenlauf", "Licht"), Triple("wuerfeln", "Würfeln", "Spiele"), Triple("kamin", "Kamin", "Natur"), Triple("unterwasser", "Unterwasser", "Natur"), Triple("fraktal", "Fraktal", "Muster"), Triple("tetris", "Tetris", "Spiele"), Triple("pong", "Pong", "Spiele"), Triple("schwarm", "Schwarm", "Natur"),
        Triple("auge", "Auge", "Natur"), Triple("marmor", "Marmor", "Natur"),
        Triple("galaxie", "Galaxie", "Weltraum"), Triple("sterne", "Sternenhimmel", "Weltraum"), Triple("schwarzesloch", "Schwarzes Loch", "Weltraum"),
        Triple("supernova", "Supernova", "Weltraum"), Triple("planet", "Planet", "Weltraum"), Triple("sternschnuppen", "Sternschnuppen", "Weltraum"),
        Triple("sternenstaub", "Sternenstaub", "Weltraum"),
        Triple("sand", "Sand", "Physik"), Triple("sandflach", "Sand flach", "Physik"), Triple("sandhaufen", "Sandhaufen", "Physik"),
        Triple("murmeln", "Murmeln", "Physik"), Triple("flummis", "Flummis", "Physik"), Triple("stroemung", "Strömung", "Physik"),
        Triple("lorenz", "Lorenz", "Physik"), Triple("attraktor", "Attraktor", "Physik"), Triple("kuramoto", "Kuramoto", "Physik"),
        Triple("zufallsfarben", "Zufallsfarben", "Muster"), Triple("muster", "Muster", "Muster"), Triple("physarum", "Physarum", "Muster"),
        Triple("lenia", "Lenia", "Muster"), Triple("spirograph", "Spirograph", "Muster"), Triple("kaleidoskop", "Kaleidoskop", "Muster"),
        Triple("moire", "Moiré", "Muster"), Triple("chladni", "Chladni", "Muster"), Triple("buntglas", "Buntglas", "Muster"),
        Triple("voronoi", "Voronoi", "Muster"), Triple("zyklisch", "Zyklisch", "Muster"), Triple("gehirn", "Gehirn", "Muster"),
        Triple("hodgepodge", "Hodgepodge", "Muster"), Triple("reaktion", "Reaktion", "Muster"), Triple("leben", "Spiel des Lebens", "Muster"),
        Triple("ameise", "Ameise", "Muster"), Triple("tesserakt", "Tesserakt", "Muster"), Triple("schaltkreis", "Schaltkreis", "Muster"),
        Triple("glasfaser", "Glasfaser", "Muster"),
        Triple("pacman", "Pac-Man", "Spiele"), Triple("pacmanunten", "Pac-Man unten", "Spiele"), Triple("pacman6", "Pac-Man 6", "Spiele"),
        Triple("schlange", "Schlange", "Spiele"), Triple("tron", "Tron", "Spiele"), Triple("zauberwuerfel", "Zauberwürfel", "Spiele"),
        Triple("hologramm", "Hologramm", "Hologramme"), Triple("holoformen", "Holo-Formen", "Hologramme"),
        Triple("holoraster", "Holo-Raster", "Hologramme"), Triple("startlogo", "Startlogo", "Hologramme"), Triple("reaktorkern", "Reaktorkern", "Hologramme"),
        Triple("bild", "Eigene Bilder", "Bilder"), Triple("musik", "Musik", "Musik"), Triple("musikkreis", "Musikkreis", "Musik"), Triple("musikschock", "Schockwelle", "Musik"),
        Triple("musikfall", "Wasserfall", "Musik"), Triple("musikfluessig", "Flüssigkeit", "Musik"), Triple("musikwarp", "Sternenflug", "Musik"),
        Triple("musikmandala", "Mandala", "Musik"), Triple("musikfeuerwerk", "Musik-Feuerwerk", "Musik"), Triple("musikbass", "Bassdrum", "Musik"),
        Triple("musikplasma", "Audio-Plasma", "Musik"), Triple("musikleben", "Musik-Leben", "Musik"), Triple("musikwelle", "Oszilloskop", "Musik"),
        Triple("lichterkette", "Lichterkette", "Licht"), Triple("zuckerstange", "Zuckerstange", "Licht"),
        Triple("feuerwerk", "Feuerwerk", "Licht"), Triple("plasmakugel", "Plasmakugel", "Licht")
    ).associate { it.first to (it.second to it.third) }

    private val shaderTitles: Map<String, String> = mapOf(
        "plasma" to "Plasma", "nebel" to "Nebel", "tiefe" to "Tiefe (schwer)", "feuer" to "Feuer", "tunnel" to "Tunnel",
        "wellen" to "Wellen", "lava" to "Lavalampe", "matrix" to "Matrix", "seifenblase" to "Seifenblase",
        "marmor" to "Marmor", "kaleidoskop" to "Kaleidoskop", "moire" to "Moiré", "chladni" to "Chladni", "buntglas" to "Buntglas",
        "galaxie" to "Galaxie", "tesserakt" to "Tesserakt", "sterne" to "Sternenhimmel", "plasmasturm" to "Plasma-Sturm",
        "sternhaufen" to "Sternhaufen", "kern" to "Glühender Kern"
    )

    private fun pretty(s: String): String = s.replace('_', ' ').replaceFirstChar { it.uppercase() }

    private fun describe(idx: Int, raw: String): Entry {
        if (raw.startsWith("test: ")) return Entry(idx, raw, "Test · " + raw.removePrefix("test: "), "Test", true)
        if (raw == "kalibrierbild") return Entry(idx, raw, "Kalibrierbild", "Test", true)
        if (raw.startsWith("gl: ")) {
            val n = raw.removePrefix("gl: ")
            return when {
                n.endsWith("-original") -> Entry(idx, raw, "Shader · " + (shaderTitles[n.removeSuffix("-original")] ?: pretty(n)) + " (Vergleich)", "Test", true)
                n == "position" -> Entry(idx, raw, "Shader · Positionstest", "Test", true)
                else -> Entry(idx, raw, shaderTitles[n] ?: pretty(n), "Shader", false)
            }
        }
        val c = catalog[raw]
        return if (c != null) Entry(idx, raw, c.first, c.second, false) else Entry(idx, raw, pretty(raw), "Weitere", false)
    }

    private fun favs(): Set<String> = getSharedPreferences("cube", MODE_PRIVATE).getStringSet("favs", emptySet()) ?: emptySet()

    /** true = jetzt Favorit, false = nicht mehr */
    private fun toggleFav(raw: String): Boolean {
        val cur = HashSet<String>(favs())
        val added = if (cur.contains(raw)) { cur.remove(raw); false } else { cur.add(raw); true }
        getSharedPreferences("cube", MODE_PRIVATE).edit().putStringSet("favs", cur).apply()
        return added
    }

    private fun onListLoaded() {
        entries.clear()
        for (i in names.indices) entries.add(describe(i, names[i]))
        if (selCat.isEmpty()) {
            val fv = favs()
            selCat = if (entries.any { !it.hidden && fv.contains(it.raw) }) "fav" else "all"
        }
        renderChips()
        renderGrid()
        renderTests()
        imgCard.visibility = if (entries.any { it.raw == "bild" }) View.VISIBLE else View.GONE
        liveCard.visibility = if (entries.any { it.raw == "wetter" || it.raw == "digitaluhr" }) View.VISIBLE else View.GONE
        loadImgs()
    }

    private fun pickCategory(c: String) {
        selCat = c
        if (filter.isNotEmpty()) filterEdit.setText("") else renderGrid()   // setText löst renderGrid() über den TextWatcher aus
        renderChips()
    }

    private fun renderChips() {
        chipRow.removeAllViews()
        fun add(text: String, key: String) {
            val c = chip(text, selCat == key) { pickCategory(key) }
            chipRow.addView(c, LinearLayout.LayoutParams(WRAP, WRAP).apply { setMargins(0, 0, dp(8), 0) })
        }
        add("★ Favoriten", "fav")
        add("Alle", "all")
        val have = entries.filter { !it.hidden }.map { it.cat }.distinct()
        for (c in catOrder) if (have.contains(c)) add(c, c)
    }

    private fun tile(e: Entry, fav: Boolean): View {
        val cur = e.idx == curAnim
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(12), dp(14), dp(12))
            background = if (cur) rounded(Color.rgb(58, 36, 90), 14, accent, 2) else rounded(Color.rgb(30, 32, 46), 14)
            minimumHeight = dp(72)
            isClickable = true
            val t = label(e.title + (if (fav) "  ★" else ""), 15f, if (cur) Color.WHITE else textCol, true)
            t.maxLines = 2
            t.ellipsize = TextUtils.TruncateAt.END
            addView(t, LinearLayout.LayoutParams(MATCH, WRAP))
            addView(label(e.cat + (if (cur) " · läuft" else ""), 12f, if (cur) Color.rgb(214, 170, 255) else dim),
                LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(2) })
            setOnClickListener { this@MainActivity.set("anim=${e.idx}") }
            setOnLongClickListener {
                val added = toggleFav(e.raw)
                Toast.makeText(this@MainActivity, if (added) "${e.title}: zu den Favoriten gelegt" else "${e.title}: aus den Favoriten entfernt", Toast.LENGTH_SHORT).show()
                renderGrid()
                true
            }
        }
    }

    private fun renderGrid() {
        lastRendered = curAnim
        gridBox.removeAllViews()
        val q = filter
        val fv = favs()
        val vis = entries.filter { !it.hidden }
        val shownList: List<Entry> = when {
            q.isNotEmpty() -> vis.filter { it.title.lowercase().contains(q) || it.cat.lowercase().contains(q) }
            selCat == "fav" -> vis.filter { fv.contains(it.raw) }
            selCat == "all" || selCat.isEmpty() -> vis
            else -> vis.filter { it.cat == selCat }
        }.sortedBy { it.title.lowercase() }

        hintText.text = when {
            entries.isEmpty() -> "Noch keine Verbindung. Die Animationen erscheinen, sobald CubePi75 gefunden ist."
            shownList.isEmpty() && q.isNotEmpty() -> "Nichts gefunden."
            shownList.isEmpty() && selCat == "fav" -> "Noch keine Favoriten. Eine Animation lange gedrückt halten, dann erscheint sie hier."
            selCat == "all" && fv.isEmpty() && q.isEmpty() -> "Tipp: Eine Animation lange gedrückt halten, um sie als Favorit zu merken."
            else -> ""
        }
        hintText.visibility = if (hintText.text.isEmpty()) View.GONE else View.VISIBLE

        var i = 0
        while (i < shownList.size) {
            val r = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            for (k in 0..1) {
                val e = shownList.getOrNull(i + k)
                val lp = LinearLayout.LayoutParams(0, WRAP, 1f)
                lp.setMargins(if (k == 0) 0 else dp(5), 0, if (k == 0) dp(5) else 0, dp(10))
                r.addView(if (e != null) tile(e, fv.contains(e.raw)) else View(this), lp)
            }
            gridBox.addView(r, LinearLayout.LayoutParams(MATCH, WRAP))
            i += 2
        }
    }

    private fun renderTests() {
        testBox.removeAllViews()
        for (e in entries) {
            if (!e.hidden) continue
            val tv = label(e.title, 14f, textCol).apply {
                setPadding(dp(12), dp(10), dp(12), dp(10))
                background = rounded(Color.rgb(36, 38, 54), 10)
                isClickable = true
                setOnClickListener { this@MainActivity.set("anim=${e.idx}") }
            }
            testBox.addView(tv, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
        }
    }

    private fun updateTopStatus(t: String) {
        val (c, s) = when {
            t.startsWith("Verbunden") -> good to "Verbunden"
            t.startsWith("Suche") || t.startsWith("Verbinde") -> warn to "Suche …"
            else -> bad to "Nicht verbunden"
        }
        dot.background = oval(c)
        topStatus.text = s
    }

    private fun showSettings(on: Boolean) {
        settingsView.visibility = if (on) View.VISIBLE else View.GONE
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (wlanView.visibility == View.VISIBLE) showWlan(false)
        else if (alarmView.visibility == View.VISIBLE) showAlarm(false)
        else if (liveView.visibility == View.VISIBLE) showLive(false)
        else if (galleryView.visibility == View.VISIBLE) showGallery(false)
        else if (settingsView.visibility == View.VISIBLE) showSettings(false)
        else super.onBackPressed()
    }

    // ---------------------------------------------------------------- Aufbau der Oberfläche

    private fun buildUi() {
        val version = try { packageManager.getPackageInfo(packageName, 0).versionName ?: "" } catch (e: Exception) { "" }

        // --- Kopfzeile: Logo, Verbindungspunkt, Zahnrad
        dot = View(this).apply { background = oval(warn) }
        topStatus = label("Suche …", 12f, dim)
        val gear = TextView(this).apply {
            text = "⚙"
            textSize = 26f
            setTextColor(dim)
            gravity = Gravity.CENTER
            setPadding(dp(10), dp(4), dp(4), dp(4))
            contentDescription = "Einstellungen"
            isClickable = true
            setOnClickListener { showSettings(true) }
        }
        val logo = ImageView(this).apply {
            setImageResource(R.drawable.logo_lockup)
            scaleType = ImageView.ScaleType.FIT_START
            contentDescription = "CubePi75"
        }
        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(logo, LinearLayout.LayoutParams(0, dp(34), 1f))
            addView(dot, LinearLayout.LayoutParams(dp(9), dp(9)).apply { rightMargin = dp(6) })
            addView(topStatus, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(gear, LinearLayout.LayoutParams(WRAP, WRAP))
        }

        // --- Einstellungen (Verbindung) – Elemente früh anlegen, weil die Statuszeile die Kopfzeile steuert
        statusText = label("Suche CubePi75 …", 14f, dim)
        statusText.addTextChangedListener(object : TextWatcher {
            override fun beforeTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
            override fun onTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
            override fun afterTextChanged(s: Editable?) { updateTopStatus(s.toString()) }
        })
        hostEdit = EditText(this).apply {
            hint = "IP-Adresse (z. B. 192.168.178.59)"
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 14f
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            setSingleLine(true)
            background = rounded(Color.rgb(36, 38, 54), 10)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        val connectBtn = button("Verbinden") {
            val h = hostEdit.text.toString().trim()
            if (h.isNotEmpty()) connectTo(h)
        }
        val searchBtn = button("Suchen") { search() }

        // --- Karte "Läuft gerade"
        nowName = label("–", 26f, textCol, true).apply {
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.END
        }
        nowSub = label("", 13f, dim)
        seekLabel = label("100 %", 13f, dim).apply { gravity = Gravity.END }
        seek = SeekBar(this).apply {
            max = 255
            progressTintList = ColorStateList.valueOf(accent)
            thumbTintList = ColorStateList.valueOf(accent)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(s: SeekBar?, p: Int, fromUser: Boolean) {
                    seekLabel.text = "${p * 100 / 255} %"
                }
                override fun onStartTrackingTouch(s: SeekBar?) { seekTouching = true }
                override fun onStopTrackingTouch(s: SeekBar?) {
                    seekTouching = false
                    set("bright=${seek.progress}")
                }
            })
        }
        val brightRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(label("☀", 18f, dim), LinearLayout.LayoutParams(WRAP, WRAP))
            addView(seek, LinearLayout.LayoutParams(0, WRAP, 1f))
            addView(seekLabel, LinearLayout.LayoutParams(dp(46), WRAP))
        }
        val btns = autoChoices.map { (sec, name) -> sec to chip(name, false) { set("auto=$sec") } }
        autoButtons = btns
        val nowCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(Color.rgb(34, 30, 54), 20, Color.argb(110, 176, 80, 255), 1)
            setPadding(dp(16), dp(14), dp(16), dp(12))
            addView(label("LÄUFT GERADE", 11f, dim).apply { letterSpacing = 0.12f }, LinearLayout.LayoutParams(MATCH, WRAP))
            addView(nowName, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(2) })
            addView(nowSub, LinearLayout.LayoutParams(MATCH, WRAP))
            addView(row(button("◀  Zurück") { set("prev=1") }, button("Weiter  ▶") { set("next=1") }),
                LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(12) })
            addView(brightRow, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
            addView(label("Automatisch wechseln", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
            addView(row(*btns.map { it.second }.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
            layoutParams = LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(10) }
        }

        // --- Musik
        musicSwitch = Switch(this).apply {
            text = "Musik an CubePi75 senden"
            setTextColor(textCol)
            setOnCheckedChangeListener { _, on -> if (!guard) { if (on) startMusic() else stopMusic() } }
        }
        levelBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
            progressTintList = ColorStateList.valueOf(accent)
            visibility = View.GONE
        }
        musicHint = label("", 13f, warn).apply { visibility = View.GONE }
        imgSummary = label("", 13f, dim)
        imgCard = card(label("Eigene Bilder", 16f, textCol, true), imgSummary)
        imgCard.addView(row(button("Galerie öffnen  ›") { showGallery(true) }), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        imgCard.visibility = View.GONE
        liveSummary = label("", 13f, dim)
        liveCard = card(label("Uhr und Wetter", 16f, textCol, true), liveSummary)
        liveCard.addView(row(button("Einstellungen öffnen  ›") { showLive(true) }), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        liveCard.visibility = View.GONE
        alarmSummary = label("", 13f, dim)
        alarmCard = card(label("Timer, Wecker und Nachtruhe", 16f, textCol, true), alarmSummary)
        alarmCard.addView(row(button("Öffnen  ›") { showAlarm(true) }), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        alarmCard.visibility = View.GONE
        padCard = card(label("Controller (Bluetooth)", 16f, textCol, true),
            label("Für die Spiele (Pac-Man, Schlange, Tron, Tetris, Pong, Würfeln, Zauberwürfel). Ohne Controller spielen sie von selbst. Koppeln geht auf der Web-Seite des Würfels.", 13f, dim))
        padBtSwitch = Switch(this).apply {
            text = "Bluetooth am Würfel"
            setTextColor(textCol)
            isEnabled = false
            setOnCheckedChangeListener { _, on -> if (!padBtGuard) setPadBluetooth(on) }
        }
        padCard.addView(padBtSwitch, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        padCard.addView(row(button("Controller koppeln  ›") { openPadPage() }), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        padCard.visibility = View.GONE
        ringText = label("", 16f, Color.WHITE, true)
        ringBar = card(ringText)
        ringBar.background = rounded(Color.rgb(138, 47, 0), 16)
        ringBar.addView(row(
            button("Quittieren") { alarmApi("/api/alarm/dismiss") }.apply { background = rounded(accent, 12) },
            button("Schlummern 5 min") { alarmApi("/api/alarm/snooze?min=5") }
        ), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        ringBar.visibility = View.GONE
        updCard = card()
        updCard.visibility = View.GONE
        val musicCard = card(musicSwitch)
        musicCard.addView(levelBar, LinearLayout.LayoutParams(MATCH, dp(6)).apply { topMargin = dp(8) })
        musicCard.addView(musicHint, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })

        // --- Animationen
        filterEdit = EditText(this).apply {
            hint = "Animation suchen …"
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 15f
            setSingleLine(true)
            background = rounded(panel, 14)
            setPadding(dp(14), dp(10), dp(14), dp(10))
            addTextChangedListener(object : TextWatcher {
                override fun beforeTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
                override fun onTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
                override fun afterTextChanged(s: Editable?) { filter = s.toString().trim().lowercase(); renderGrid() }
            })
        }
        chipRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        val chipScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            addView(chipRow, FrameLayout.LayoutParams(WRAP, WRAP))
        }
        hintText = label("", 13f, dim).apply { setPadding(dp(2), dp(4), dp(2), dp(8)); visibility = View.GONE }
        gridBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(4), dp(14), dp(24))
            addView(ringBar)
            addView(updCard)
            addView(nowCard)
            addView(musicCard)
            addView(imgCard)
            addView(liveCard)
            addView(alarmCard)
            addView(padCard)
            addView(label("Animationen", 18f, textCol, true), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6); bottomMargin = dp(8) })
            addView(filterEdit, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(10) })
            addView(chipScroll, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(12) })
            addView(hintText, LinearLayout.LayoutParams(MATCH, WRAP))
            addView(gridBox, LinearLayout.LayoutParams(MATCH, WRAP))
        }
        val scroll = ScrollView(this).apply {
            isVerticalScrollBarEnabled = false
            addView(content, FrameLayout.LayoutParams(MATCH, WRAP))
        }
        val main = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            addView(topBar, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(scroll, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }
        content.setPadding(0, dp(4), 0, dp(24))

        // --- Einstellungen
        imuSwitch = Switch(this).apply {
            text = "Lagesensor (IMU) benutzen"
            setTextColor(textCol)
            setOnCheckedChangeListener { _, on -> if (!guard) set("imu=${if (on) 1 else 0}") }
        }
        imuInfo = label("", 13f, dim)
        micBox = CheckBox(this).apply {
            text = "Mikrofon statt Handy-Ton"
            setTextColor(textCol)
            isChecked = getSharedPreferences("cube", MODE_PRIVATE).getBoolean("mic", Build.VERSION.SDK_INT < 29)
            if (Build.VERSION.SDK_INT < 29) { isChecked = true; isEnabled = false }
            setOnCheckedChangeListener { _, on -> getSharedPreferences("cube", MODE_PRIVATE).edit().putBoolean("mic", on).apply() }
        }
        musicInfo = label("", 13f, dim)
        testBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }

        val settingsBody = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(4), 0, dp(24))
            addView(card(label("Verbindung", 16f, textCol, true), statusText, hostEdit, row(connectBtn, searchBtn), button("WLAN von CubePi75 einrichten …") { showSettings(false); showWlan(true) }))
            addView(card(label("Lagesensor", 16f, textCol, true), imuSwitch, imuInfo))
            addView(card(label("Ton", 16f, textCol, true), micBox, musicInfo))
            addView(card(
                label("Test- und Kalibriermuster", 16f, textCol, true),
                label("Zum Einrichten von CubePi75. Ein Tipp startet das Muster.", 13f, dim),
                testBox
            ))
            addView(buildFwCard())
            addView(buildPowerCard())
            addView(card(label("Über", 16f, textCol, true), label("CubePi75 · App-Version $version", 13f, dim)))
        }
        val back = TextView(this).apply {
            text = "‹"
            textSize = 34f
            setTextColor(textCol)
            gravity = Gravity.CENTER
            setPadding(dp(4), 0, dp(14), dp(4))
            contentDescription = "Zurück"
            isClickable = true
            setOnClickListener { showSettings(false) }
        }
        val settingsTop = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(back, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(label("Einstellungen", 20f, textCol, true), LinearLayout.LayoutParams(WRAP, WRAP))
        }
        settingsView = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            visibility = View.GONE
            isClickable = true   // Antippen darf nicht zur Hauptseite darunter durchgehen
            addView(settingsTop, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(ScrollView(this@MainActivity).apply {
                isVerticalScrollBarEnabled = false
                addView(settingsBody, FrameLayout.LayoutParams(MATCH, WRAP))
            }, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }

        val container = FrameLayout(this)
        container.addView(main, FrameLayout.LayoutParams(MATCH, MATCH))
        container.addView(settingsView, FrameLayout.LayoutParams(MATCH, MATCH))
        galleryView = buildGallery()
        container.addView(galleryView, FrameLayout.LayoutParams(MATCH, MATCH))
        liveView = buildLive()
        container.addView(liveView, FrameLayout.LayoutParams(MATCH, MATCH))
        alarmView = buildAlarm()
        container.addView(alarmView, FrameLayout.LayoutParams(MATCH, MATCH))
        wlanView = buildWlan()
        container.addView(wlanView, FrameLayout.LayoutParams(MATCH, MATCH))
        if (!splashDone) {
            splashDone = true  // nur beim echten Start, nicht nach Drehen des Handys
            val splash = buildSplash()
            container.addView(splash, FrameLayout.LayoutParams(MATCH, MATCH))
            var closing = false
            fun close() {
                if (closing) return
                closing = true
                splash.animate().alpha(0f).setDuration(350).withEndAction { container.removeView(splash) }.start()
            }
            splash.setOnClickListener { close() }  // Antippen beendet den Start-Bildschirm sofort
            splash.postDelayed({ close() }, 1900)
        }
        setContentView(container)
        renderChips()
        renderGrid()
    }

    // Start-Bildschirm: Logo-Wuerfel, darunter der Schriftzug, darunter die App-Version
    private fun buildSplash(): View {
        val version = try { packageManager.getPackageInfo(packageName, 0).versionName ?: "" } catch (e: Exception) { "" }
        fun fadeIn(v: View, delay: Long, scaleFrom: Float = 1f) {
            v.alpha = 0f
            v.scaleX = scaleFrom
            v.scaleY = scaleFrom
            v.animate().alpha(1f).scaleX(1f).scaleY(1f).setStartDelay(delay).setDuration(450).start()
        }
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(bg)
            isClickable = true
            val cube = ImageView(this@MainActivity).apply { setImageResource(R.drawable.logo_cube); contentDescription = "CubePi75" }
            addView(cube, LinearLayout.LayoutParams(dp(160), dp(160)))
            val word = ImageView(this@MainActivity).apply { setImageResource(R.drawable.logo_wordmark); adjustViewBounds = true }
            addView(word, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(20) })
            val ver = label("Version $version", 14f, Color.rgb(140, 146, 160)).apply { gravity = Gravity.CENTER }
            addView(ver, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(26) })
            fadeIn(cube, 0, 0.88f)
            fadeIn(word, 350)
            fadeIn(ver, 700)
        }
    }

    // ---------------------------------------------------------------- Netz

    /** Verkehr über das WLAN leiten, auch wenn das WLAN kein Internet hat (sonst nimmt Android das Mobilnetz). */
    private fun bindToWifi() {
        try {
            val cm = getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager
            @Suppress("DEPRECATION")
            for (n in cm.allNetworks) {
                val caps = cm.getNetworkCapabilities(n) ?: continue
                if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
                    cm.bindProcessToNetwork(n)
                    break
                }
            }
        } catch (_: Exception) {
        }
    }

    private fun localPrefix(): String? {
        try {
            val cm = getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager
            @Suppress("DEPRECATION")
            for (n in cm.allNetworks) {
                val caps = cm.getNetworkCapabilities(n) ?: continue
                if (!caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) continue
                val lp = cm.getLinkProperties(n) ?: continue
                for (la in lp.linkAddresses) {
                    val a = la.address
                    if (a is Inet4Address) {
                        val b = a.address
                        return "${b[0].toInt() and 255}.${b[1].toInt() and 255}.${b[2].toInt() and 255}."
                    }
                }
            }
        } catch (_: Exception) {
        }
        return null
    }

    private fun httpGet(h: String, path: String, timeoutMs: Int = 2000): String? {
        return try {
            val c = URL("http://$h$path").openConnection() as HttpURLConnection
            c.connectTimeout = timeoutMs
            c.readTimeout = timeoutMs
            c.useCaches = false
            try {
                if (c.responseCode != 200) null else c.inputStream.bufferedReader().use { it.readText() }
            } finally {
                c.disconnect()
            }
        } catch (e: Exception) {
            null
        }
    }

    private fun probe(h: String, timeoutMs: Int): JSONObject? {
        val s = httpGet(h, "/api/state", timeoutMs) ?: return null
        return try {
            val js = JSONObject(s)
            if (js.has("anim") && js.has("count")) js else null
        } catch (e: Exception) {
            null
        }
    }

    /** Würfel suchen: zuerst bekannte Adressen, dann das ganze /24-Netz des Handys. */
    private fun search() {
        if (searching) return
        searching = true
        bindToWifi()
        statusText.text = "Suche CubePi75 im WLAN …"
        Thread {
            var found: String? = null
            val saved = getSharedPreferences("cube", MODE_PRIVATE).getString("host", null)
            val cands = listOfNotNull(saved, "192.168.178.59", "Cube75.local", "10.42.0.1")
            for (c in cands) {
                if (probe(c, 700) != null) { found = c; break }
            }
            if (found == null) {
                val prefix = localPrefix()
                if (prefix != null) {
                    val pool = Executors.newFixedThreadPool(64)
                    val hit = AtomicReference<String?>(null)
                    val latch = CountDownLatch(254)
                    for (i in 1..254) {
                        pool.execute {
                            try {
                                if (hit.get() == null) {
                                    val h = prefix + i
                                    if (probe(h, 600) != null) hit.compareAndSet(null, h)
                                }
                            } finally {
                                latch.countDown()
                            }
                        }
                    }
                    latch.await(30, TimeUnit.SECONDS)
                    pool.shutdownNow()
                    found = hit.get()
                }
            }
            ui.post {
                searching = false
                if (found != null) {
                    connectTo(found)
                } else {
                    host = null
                    statusText.text = "CubePi75 nicht gefunden. Ist das Handy im selben WLAN? Neuer CubePi75 ohne WLAN: unten „WLAN von CubePi75 einrichten“."
                }
            }
        }.start()
    }

    private fun connectTo(h: String) {
        host = h
        hostEdit.setText(h)
        getSharedPreferences("cube", MODE_PRIVATE).edit().putString("host", h).apply()
        statusText.text = "Verbinde mit $h …"
        listId = -1
        io.execute {
            val js = probe(h, 2500)
            var hotspot = false
            if (js != null && !wlanAsked) {
                val r = request(h, "GET", "/api/wlan", null, 2000)
                if (r != null && r.first == 200) hotspot = try { JSONObject(String(r.second, Charsets.UTF_8)).optString("status") == "hotspot" } catch (e: Exception) { false }
            }
            ui.post {
                if (js == null) {
                    statusText.text = "$h antwortet nicht."
                } else {
                    applyState(js)
                    loadList()
                    if (hotspot && wlanView.visibility != View.VISIBLE) askWlanSetup()
                }
                startPolling()
            }
        }
    }

    private fun startPolling() {
        if (polling) return
        polling = true
        ui.postDelayed(pollTask, 1500)
    }

    private val pollTask = object : Runnable {
        override fun run() {
            val h = host
            if (h != null && !searching) {
                io.execute {
                    val js = probe(h, 1500)
                    ui.post {
                        if (js != null) {
                            applyState(js)
                            if (js.optInt("lid", 0) != listId) loadList()
                        } else {
                            statusText.text = "$h antwortet nicht – neu verbinden oder suchen."
                        }
                    }
                }
            }
            ui.post { updateMusicInfo() }
            ui.postDelayed(this, 2000)
        }
    }

    // ---------------------------------------------------------------- Firmware-Update (Zip der Pi-Software hochladen)

    private lateinit var fwInfo: TextView
    private lateinit var fwBtn: Button
    private lateinit var fwBar: ProgressBar
    private lateinit var fwMsg: TextView
    private var cubeVer = ""
    private var fwBusy = false
    private var fwLostSince = 0L

    private fun buildFwCard(): View {
        fwInfo = label("Firmware auf CubePi75: …", 13f, dim)
        fwBtn = button("Firmware-Datei wählen und installieren …") { pickFirmware() }
        fwBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
            progressTintList = ColorStateList.valueOf(warn)
            visibility = View.GONE
        }
        fwMsg = label("", 14f, warn).apply { visibility = View.GONE }
        ghStatus = label("", 13f, dim)
        val ghBtn = button("Auf GitHub nach Updates suchen") { checkGithub(true) }
        val c = card(
            label("Firmware von CubePi75", 16f, textCol, true),
            fwInfo,
            label("Zip-Datei der Pi-Software (z. B. pitest.zip) wählen. CubePi75 baut sie selbst und zeigt den Fortschritt als Prozentzahl. Bei einem Fehler bleibt die alte Version.", 12f, dim),
            fwBtn
        )
        c.addView(fwBar, LinearLayout.LayoutParams(MATCH, dp(8)).apply { topMargin = dp(10) })
        c.addView(fwMsg, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
        c.addView(label("Neue Versionen von Firmware und App liegen auf GitHub ($ghRepo). Die App sucht beim Start selbst danach; das Handy braucht dafür Internet.", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(12) })
        c.addView(ghBtn, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
        c.addView(ghStatus, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
        return c
    }

    private fun pickFirmware() {
        if (host == null) { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        if (fwBusy) return
        val i = Intent(Intent.ACTION_GET_CONTENT).apply {
            type = "*/*"
            putExtra(Intent.EXTRA_MIME_TYPES, arrayOf("application/zip", "application/x-zip-compressed", "application/octet-stream"))
            addCategory(Intent.CATEGORY_OPENABLE)
        }
        @Suppress("DEPRECATION")
        startActivityForResult(Intent.createChooser(i, "Firmware (Zip) wählen"), 15)
    }

    private fun confirmFirmware(u: Uri) {
        val name = displayName(u)
        AlertDialog.Builder(this)
            .setTitle("Firmware installieren?")
            .setMessage("„$name“ auf CubePi75 laden und installieren. CubePi75 baut die Software und startet danach neu (ein paar Minuten, je nach Änderung). Bei einem Fehler bleibt die alte Version.")
            .setPositiveButton("Installieren") { _, _ -> uploadFirmware(u) }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    private fun fwShow(msg: String, color: Int, pct: Int) {
        fwMsg.visibility = View.VISIBLE
        fwMsg.setTextColor(color)
        fwMsg.text = msg
        fwBar.visibility = View.VISIBLE
        fwBar.progressTintList = ColorStateList.valueOf(color)
        fwBar.progress = pct
    }

    private fun uploadFirmware(u: Uri) {
        val h = host ?: return
        fwBusy = true
        fwBtn.isEnabled = false
        fwShow("Datei lesen …", warn, 0)
        io.execute {
            var data: ByteArray? = null
            try {
                contentResolver.openInputStream(u)?.use { data = it.readBytes() }
            } catch (e: Exception) { }
            val bytes = data
            if (bytes == null) {
                ui.post { fwFinish(false, "Datei nicht lesbar oder unpassende Größe (erlaubt: 1 KB bis 24 MB)") }
                return@execute
            }
            pushFirmware(h, bytes)
        }
    }

    /** Läuft im Hintergrund-Thread: Zip an CubePi75 schicken und den Fortschritt verfolgen. */
    private fun pushFirmware(h: String, bytes: ByteArray) {
        run {
            if (bytes.size < 1024 || bytes.size > 24 * 1024 * 1024) {
                ui.post { fwFinish(false, "Datei nicht lesbar oder unpassende Größe (erlaubt: 1 KB bis 24 MB)") }
                return
            }
            var err: String? = null
            try {
                bindToWifi()
                val c = URL("http://$h/api/fw/up").openConnection() as HttpURLConnection
                try {
                    c.requestMethod = "POST"
                    c.connectTimeout = 4000
                    c.readTimeout = 30000
                    c.doOutput = true
                    c.setRequestProperty("Content-Type", "application/octet-stream")
                    c.setFixedLengthStreamingMode(bytes.size)
                    var off = 0
                    var lastPct = -1
                    c.outputStream.use { os ->
                        while (off < bytes.size) {
                            val n = minOf(16384, bytes.size - off)
                            os.write(bytes, off, n)
                            off += n
                            val p = 100 * off / bytes.size
                            if (p != lastPct) { lastPct = p; ui.post { fwShow("Hochladen $p %", warn, p / 10) } }
                        }
                    }
                    val code = c.responseCode
                    val stream = if (code in 200..299) c.inputStream else c.errorStream
                    val txt = if (stream != null) String(stream.use { it.readBytes() }, Charsets.UTF_8) else ""
                    val js = try { JSONObject(txt) } catch (e: Exception) { null }
                    if (code !in 200..299 || js == null || !js.optBoolean("ok", false)) {
                        err = js?.optString("error")?.takeIf { it.isNotEmpty() } ?: (if (code == 404) "Die Pi-Software kennt noch kein Firmware-Update (einmal von Hand aktualisieren)" else "Fehler $code")
                    }
                } finally {
                    c.disconnect()
                }
            } catch (e: Exception) {
                err = "Upload fehlgeschlagen (Verbindung weg?)"
            }
            val errF = err
            ui.post {
                if (errF != null) fwFinish(false, errF)
                else {
                    fwLostSince = 0
                    fwShow("Gestartet …", warn, 10)
                    ui.postDelayed({ fwPoll(System.currentTimeMillis()) }, 1200)
                }
            }
        }
    }

    // ---------------------------------------------------------------- Updates von GitHub (Firmware-Zip und App-APK als Release-Dateien)

    private val ghRepo = "TwizyDriver/CubePi75"
    private var ghFwVer = ""       // neueste Firmware-Version auf GitHub ("" = keine gefunden)
    private var ghFwUrl = ""
    private var ghApkVer = ""      // neueste App-Version auf GitHub
    private var ghApkUrl = ""
    private var ghChecked = 0L     // Zeitpunkt der letzten erfolgreichen Abfrage
    private var ghBusy = false

    /** "1.17" -> 1017; alles, was nicht wie HAUPT.NEBEN aussieht, zählt als 0. */
    private fun verNum(v: String): Int {
        val m = Regex("""(\d+)\.(\d+)""").find(v) ?: return 0
        return m.groupValues[1].toInt() * 1000 + m.groupValues[2].toInt()
    }

    private fun ownVersion(): String = try { packageManager.getPackageInfo(packageName, 0).versionName ?: "" } catch (e: Exception) { "" }

    /**
     * Fragt die GitHub-Releases ab: Firmware-Datei heißt CubePi75-Firmware-X.Y.zip, die App CubePi75-X.Y.apk.
     * Von mehreren Releases zählt je Dateityp die höchste Version. manual = Ergebnis dem Nutzer anzeigen (sonst nur bei neuer Version).
     */
    private fun checkGithub(manual: Boolean) {
        if (ghBusy) return
        if (!manual && System.currentTimeMillis() - ghChecked < 30 * 60 * 1000) return
        ghBusy = true
        if (manual) ghStatus.text = "Suche auf GitHub …"
        io.execute {
            var fwV = ""; var fwU = ""; var apkV = ""; var apkU = ""
            var err: String? = null
            try {
                bindToWifi()
                val c = URL("https://api.github.com/repos/$ghRepo/releases?per_page=20").openConnection() as HttpURLConnection
                try {
                    c.connectTimeout = 8000
                    c.readTimeout = 15000
                    c.setRequestProperty("Accept", "application/vnd.github+json")
                    c.setRequestProperty("User-Agent", "CubePi75-App")
                    val code = c.responseCode
                    if (code != 200) {
                        err = if (code == 403 || code == 429) "GitHub: zu viele Anfragen, später nochmal versuchen" else "GitHub antwortet mit Fehler $code"
                    } else {
                        val arr = JSONArray(String(c.inputStream.use { it.readBytes() }, Charsets.UTF_8))
                        for (i in 0 until arr.length()) {
                            val rel = arr.getJSONObject(i)
                            if (rel.optBoolean("draft") || rel.optBoolean("prerelease")) continue
                            val assets = rel.optJSONArray("assets") ?: continue
                            for (k in 0 until assets.length()) {
                                val a = assets.getJSONObject(k)
                                val name = a.optString("name")
                                val url = a.optString("browser_download_url")
                                if (!url.startsWith("https://github.com/$ghRepo/releases/download/")) continue
                                val fm = Regex("""^CubePi75-Firmware-(\d+\.\d+)\.zip$""").find(name)
                                if (fm != null && verNum(fm.groupValues[1]) > verNum(fwV)) { fwV = fm.groupValues[1]; fwU = url }
                                val am = Regex("""^CubePi75.*?(\d+\.\d+)\.apk$""", RegexOption.IGNORE_CASE).find(name)
                                if (am != null && verNum(am.groupValues[1]) > verNum(apkV)) { apkV = am.groupValues[1]; apkU = url }
                            }
                        }
                    }
                } finally {
                    c.disconnect()
                }
            } catch (e: Exception) {
                err = "GitHub nicht erreichbar (Handy ohne Internet?)"
            }
            val errF = err
            ui.post {
                ghBusy = false
                if (errF == null) {
                    ghChecked = System.currentTimeMillis()
                    ghFwVer = fwV; ghFwUrl = fwU; ghApkVer = apkV; ghApkUrl = apkU
                }
                renderUpdates()
                if (manual) {
                    ghStatus.text = when {
                        errF != null -> errF
                        fwV.isEmpty() && apkV.isEmpty() -> "Auf GitHub gibt es noch keine veröffentlichte Firmware oder App."
                        else -> buildString {
                            append(if (fwV.isEmpty()) "Firmware: nichts gefunden" else if (cubeVer.isEmpty()) "Firmware auf GitHub: $fwV (CubePi75 nicht verbunden)" else if (verNum(fwV) > verNum(cubeVer)) "Firmware $fwV ist neu (installiert: $cubeVer)" else "Firmware ist aktuell ($cubeVer)")
                            append("\n")
                            append(if (apkV.isEmpty()) "App: nichts gefunden" else if (verNum(apkV) > verNum(ownVersion())) "App $apkV ist neu (installiert: ${ownVersion()})" else "App ist aktuell (${ownVersion()})")
                        }
                    }
                }
            }
        }
    }

    /** Zeigt oben auf der Hauptseite, was auf GitHub neuer ist als das Installierte. */
    private fun renderUpdates() {
        if (!this::updCard.isInitialized) return
        updCard.removeAllViews()
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }
        var any = false
        if (ghFwVer.isNotEmpty() && cubeVer.isNotEmpty() && verNum(ghFwVer) > verNum(cubeVer)) {
            any = true
            updCard.addView(label("Neue Firmware $ghFwVer", 16f, textCol, true), lp(0))
            updCard.addView(label("Auf GitHub liegt Version $ghFwVer, CubePi75 hat $cubeVer.", 13f, dim), lp(2))
            updCard.addView(button("Auf CubePi75 installieren") { confirmGhFirmware() }.apply { background = rounded(accent, 12) }, lp(8))
        }
        if (ghApkVer.isNotEmpty() && verNum(ghApkVer) > verNum(ownVersion())) {
            any = true
            updCard.addView(label("Neue App-Version $ghApkVer", 16f, textCol, true), lp(if (updCard.childCount > 0) 14 else 0))
            updCard.addView(label("Installiert ist ${ownVersion()}. Die Datei wird im Browser geladen und dann von Android installiert.", 13f, dim), lp(2))
            updCard.addView(button("App herunterladen") {
                try { startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(ghApkUrl))) }
                catch (e: Exception) { Toast.makeText(this, "Kein Browser zum Öffnen gefunden", Toast.LENGTH_LONG).show() }
            }.apply { background = rounded(accent, 12) }, lp(8))
        }
        updCard.visibility = if (any) View.VISIBLE else View.GONE
    }

    /** Bluetooth-Schalter: Zustand vom Würfel holen (1 an, 0 aus, -1 kein Adapter). */
    private fun loadPadBluetooth() {
        val h = host ?: return
        io.execute {
            val js = try { JSONObject(httpGet(h, "/api/pad", 2000) ?: return@execute) } catch (e: Exception) { return@execute }
            if (!js.has("bt")) return@execute   // ältere Firmware
            val bt = js.optInt("bt", -1)
            val busy = js.optBoolean("busy", false)
            ui.post {
                if (System.currentTimeMillis() < padBtUntil && busy) return@post
                padBtGuard = true
                padBtSwitch.isChecked = bt == 1
                padBtSwitch.isEnabled = bt >= 0 && !busy
                padBtSwitch.text = when (bt) { 1 -> "Bluetooth am Würfel: an"; 0 -> "Bluetooth am Würfel: aus"; else -> "Bluetooth: kein Adapter im Pi" }
                padBtGuard = false
            }
        }
    }

    private fun setPadBluetooth(on: Boolean) {
        padBtUntil = System.currentTimeMillis() + 8000
        padBtSwitch.isEnabled = false
        io.execute {
            val r = api("POST", "/api/pad?act=${if (on) "bt_on" else "bt_off"}")
            ui.post {
                if (r.first == null) Toast.makeText(this, r.second ?: "Fehler", Toast.LENGTH_LONG).show()
                ui.postDelayed({ loadPadBluetooth() }, 2500)
            }
        }
    }

    /** Die Kopplungsseite des Würfels (Seite /controller) im Browser des Handys öffnen. */
    private fun openPadPage() {
        val h = host
        if (h == null) { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        try { startActivity(Intent(Intent.ACTION_VIEW, Uri.parse("http://$h/controller"))) }
        catch (e: Exception) { Toast.makeText(this, "Kein Browser zum Öffnen gefunden", Toast.LENGTH_LONG).show() }
    }

    private fun confirmGhFirmware() {
        if (host == null) { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        if (fwBusy) return
        val v = ghFwVer
        val url = ghFwUrl
        AlertDialog.Builder(this)
            .setTitle("Firmware $v installieren?")
            .setMessage("Die App lädt CubePi75-Firmware-$v.zip von GitHub und schickt sie an CubePi75. CubePi75 prüft die Datei, baut die Software und startet danach neu (ein paar Minuten). Bei einem Fehler bleibt die alte Version. Das Handy braucht dafür Internet; im eigenen WLAN von CubePi75 (Hotspot) geht das nicht.")
            .setPositiveButton("Installieren") { _, _ -> installGhFirmware(url) }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    private fun installGhFirmware(url: String) {
        val h = host ?: return
        if (fwBusy || !url.startsWith("https://github.com/$ghRepo/releases/download/")) return
        fwBusy = true
        fwBtn.isEnabled = false
        showSettings(true)   // dort läuft die Fortschrittsanzeige
        fwShow("Von GitHub laden …", warn, 0)
        io.execute {
            var data: ByteArray? = null
            try {
                bindToWifi()
                val c = URL(url).openConnection() as HttpURLConnection
                try {
                    c.connectTimeout = 8000
                    c.readTimeout = 20000
                    c.instanceFollowRedirects = true
                    c.setRequestProperty("User-Agent", "CubePi75-App")
                    if (c.responseCode == 200) {
                        val total = c.contentLength
                        val out = java.io.ByteArrayOutputStream()
                        val buf = ByteArray(16384)
                        var lastPct = -1
                        c.inputStream.use { ins ->
                            while (true) {
                                val n = ins.read(buf)
                                if (n < 0) break
                                out.write(buf, 0, n)
                                if (out.size() > 24 * 1024 * 1024) throw java.io.IOException("zu groß")
                                if (total > 0) {
                                    val p = 100 * out.size() / total
                                    if (p != lastPct) { lastPct = p; ui.post { fwShow("Von GitHub laden $p %", warn, p / 20) } }
                                }
                            }
                        }
                        data = out.toByteArray()
                    }
                } finally {
                    c.disconnect()
                }
            } catch (e: Exception) { }
            val bytes = data
            if (bytes == null) {
                ui.post { fwFinish(false, "Download von GitHub fehlgeschlagen (Handy ohne Internet?)") }
                return@execute
            }
            pushFirmware(h, bytes)
        }
    }

    // ---------------------------------------------------------------- Herunterfahren / Neustart des Pi

    private lateinit var pwrOff: Button
    private lateinit var pwrReboot: Button
    private lateinit var pwrMsg: TextView
    private var pwrAct = ""
    private var pwrLostSince = 0L

    private fun buildPowerCard(): View {
        pwrOff = button("Herunterfahren") { confirmPower("shutdown") }
        pwrReboot = button("Neustart") { confirmPower("reboot") }
        pwrMsg = label("", 14f, warn).apply { visibility = View.GONE }
        return card(
            label("Pi herunterfahren", 16f, textCol, true),
            label("Vor dem Trennen der Stromversorgung sauber herunterfahren (schont die SD-Karte), oder den Pi neu starten.", 12f, dim),
            pwrOff,
            pwrReboot,
            pwrMsg
        )
    }

    private fun pwrShow(msg: String, color: Int) {
        pwrMsg.visibility = View.VISIBLE
        pwrMsg.setTextColor(color)
        pwrMsg.text = msg
    }

    private fun confirmPower(act: String) {
        if (host == null) { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        if (pwrAct.isNotEmpty() || fwBusy) return
        val shutdown = act == "shutdown"
        AlertDialog.Builder(this)
            .setTitle(if (shutdown) "Pi herunterfahren?" else "Pi neu starten?")
            .setMessage(if (shutdown) "CubePi75 fährt herunter. Den Strom erst nach etwa 20 Sekunden trennen. Zum Wiedereinschalten Strom aus und an." else "CubePi75 startet neu (dauert etwa eine halbe Minute).")
            .setPositiveButton(if (shutdown) "Herunterfahren" else "Neustart") { _, _ -> sendPower(act) }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    private fun sendPower(act: String) {
        val h = host ?: return
        pwrOff.isEnabled = false
        pwrReboot.isEnabled = false
        pwrShow("Sende Befehl …", warn)
        io.execute {
            val r = request(h, "POST", "/api/power", act.toByteArray(Charsets.UTF_8), 4000)
            var js: JSONObject? = null
            if (r != null) js = try { JSONObject(String(r.second, Charsets.UTF_8)) } catch (e: Exception) { null }
            val jr = js
            ui.post {
                if (jr != null && jr.optBoolean("ok")) {
                    pwrAct = act
                    pwrLostSince = 0L
                    pwrShow(if (act == "shutdown") "Fährt herunter …" else "Startet neu …", warn)
                    ui.postDelayed({ pwrPoll() }, 3000)
                } else {
                    pwrOff.isEnabled = true
                    pwrReboot.isEnabled = true
                    val why = when {
                        r == null -> "Keine Verbindung zum CubePi75"
                        r.first == 404 -> "Die Pi-Software kennt diesen Befehl noch nicht (Firmware 1.8 oder neuer einspielen)"
                        else -> jr?.optString("error")?.takeIf { it.isNotEmpty() } ?: "Fehler ${r.first}"
                    }
                    pwrShow(why, bad)
                }
            }
        }
    }

    private fun pwrPoll() {
        if (pwrAct.isEmpty()) return
        val h = host
        io.execute {
            val r = if (h != null) request(h, "GET", "/api/fw", null, 2500) else null
            val alive = r != null && r.first == 200
            ui.post {
                if (pwrAct.isEmpty()) return@post
                if (alive) {
                    if (pwrLostSince != 0L && pwrAct == "reboot") {
                        pwrAct = ""
                        pwrOff.isEnabled = true
                        pwrReboot.isEnabled = true
                        pwrShow("CubePi75 läuft wieder", good)
                        return@post
                    }
                } else {
                    if (pwrLostSince == 0L) pwrLostSince = System.currentTimeMillis()
                    if (pwrAct == "shutdown") {
                        pwrAct = ""
                        pwrShow("Heruntergefahren. Noch etwa 20 Sekunden warten, dann kann der Strom getrennt werden.", good)
                        return@post
                    }
                    if (System.currentTimeMillis() - pwrLostSince > 120000) {
                        pwrAct = ""
                        pwrOff.isEnabled = true
                        pwrReboot.isEnabled = true
                        pwrShow("CubePi75 meldet sich nicht mehr. Bitte Strom aus und an.", bad)
                        return@post
                    }
                }
                ui.postDelayed({ pwrPoll() }, 2000)
            }
        }
    }

    private fun fwFinish(ok: Boolean, msg: String) {
        fwBusy = false
        fwBtn.isEnabled = true
        fwShow(msg, if (ok) good else bad, if (ok) 100 else fwBar.progress)
    }

    /** Fortschritt abfragen (GET /api/fw), bis "done" oder "error"; beim Neustart ist der Würfel einige Sekunden nicht erreichbar. */
    private fun fwPoll(t0: Long) {
        if (!fwBusy) return
        val h = host
        io.execute {
            var js: JSONObject? = null
            if (h != null) {
                val r = request(h, "GET", "/api/fw", null, 2500)
                if (r != null && r.first == 200) js = try { JSONObject(String(r.second, Charsets.UTF_8)) } catch (e: Exception) { null }
            }
            val jf = js
            ui.post {
                if (!fwBusy) return@post
                if (jf == null) {
                    if (fwLostSince == 0L) fwLostSince = System.currentTimeMillis()
                    if (System.currentTimeMillis() - fwLostSince > 180000) {
                        fwFinish(false, "CubePi75 meldet sich nicht mehr. Bitte Strom aus und an, dann Version prüfen.")
                        return@post
                    }
                    fwShow("Neustart: CubePi75 startet neu …", warn, 96)
                    ui.postDelayed({ fwPoll(t0) }, 2000)
                    return@post
                }
                fwLostSince = 0
                val ph = jf.optString("phase")
                val pct = jf.optInt("pct", 0)
                val text = jf.optString("text")
                val ver = jf.optString("ver")
                val names = mapOf("upload" to "Hochladen", "check" to "Prüfen", "build" to "Bauen", "swap" to "Einsetzen", "restart" to "Neustart")
                when (ph) {
                    "done" -> {
                        cubeVer = ver
                        renderUpdates()
                        fwInfo.text = "Firmware auf CubePi75: Version $ver"
                        fwFinish(true, "Fertig: Version $ver läuft.")
                        connectTo(h ?: "")
                        return@post
                    }
                    "error" -> {
                        fwFinish(false, "Fehler: $text")
                        return@post
                    }
                    else -> fwShow("${names[ph] ?: ph}: $text ($pct %)", warn, pct)
                }
                ui.postDelayed({ fwPoll(t0) }, 1500)
            }
        }
    }


    // ---------------------------------------------------------------- WLAN einrichten (Ersteinrichtung im Hotspot-Betrieb)

    private class WlanNet(val ssid: String, val sig: Int, val sec: String)

    private lateinit var wlanView: View
    private lateinit var wlanStateText: TextView
    private lateinit var wlanInfoText: TextView
    private lateinit var wlanResultText: TextView
    private lateinit var wlanGuide: LinearLayout
    private lateinit var wlanNetsBox: LinearLayout
    private lateinit var wlanNote: TextView
    private lateinit var wlanScanBtn: Button
    private lateinit var wlanForm: LinearLayout
    private lateinit var wlanFormName: TextView
    private lateinit var wlanFormSec: TextView
    private lateinit var wlanSsidEdit: EditText
    private lateinit var wlanPwEdit: EditText
    private lateinit var wlanShowPw: CheckBox
    private lateinit var wlanHidBox: CheckBox
    private lateinit var wlanGo: Button
    private lateinit var wlanSavedBox: LinearLayout

    private val wlanNets = ArrayList<WlanNet>()
    private var wlanSel: WlanNet? = null     // gewähltes Netz aus der Liste
    private var wlanManual = false           // Netzname von Hand eingeben
    private var wlanStatus = ""              // suche | verbunden | hotspot
    private var wlanAsked = false            // Hinweis "WLAN einrichten?" nur einmal je App-Start
    private var wlanWaitReturn = false       // Auftrag gesendet: Würfel verlässt den Hotspot, Handy muss ins Heimnetz zurück
    private var wlanLastSearch = 0L
    private var wlanTicking = false
    private var phoneNets: List<WlanNet>? = null   // Ergebnis der Suche des Handys (null = noch nicht / nicht möglich)
    private var phoneScanning = false

    private fun showWlan(on: Boolean) {
        wlanView.visibility = if (on) View.VISIBLE else View.GONE
        if (on) {
            bindToWifi()
            wlanRefresh()
            wlanPhoneScan(false)
            if (!wlanTicking) {
                wlanTicking = true
                ui.postDelayed(wlanTick, 2000)
            }
        }
    }

    private val wlanTick = object : Runnable {
        override fun run() {
            if (wlanView.visibility != View.VISIBLE) { wlanTicking = false; return }
            wlanRefresh()
            ui.postDelayed(this, 2000)
        }
    }

    /** Zustand und Netzliste vom Würfel holen (GET /api/wlan). */
    private fun wlanRefresh() {
        val h = host
        io.execute {
            var js: JSONObject? = null
            if (h != null) {
                val r = request(h, "GET", "/api/wlan", null, 2500)
                if (r != null && r.first == 200) js = try { JSONObject(String(r.second, Charsets.UTF_8)) } catch (e: Exception) { null }
            }
            val jf = js
            ui.post {
                if (wlanView.visibility == View.VISIBLE) {
                    if (jf != null) applyWlan(jf) else wlanOffline()
                }
            }
        }
    }

    private fun wlanOffline() {
        wlanGuide.visibility = View.VISIBLE
        if (wlanWaitReturn) {
            wlanStateText.text = "CubePi75 wechselt ins Heim-WLAN …"
            wlanStateText.setTextColor(warn)
            wlanInfoText.text = "Verbinde dein Handy jetzt wieder mit deinem normalen WLAN. Die App sucht CubePi75 dann von selbst."
        } else {
            wlanStateText.text = "CubePi75 nicht erreichbar"
            wlanStateText.setTextColor(bad)
            wlanInfoText.text = "Verbinde das Handy mit dem Hotspot von CubePi75 (siehe unten) und komme dann hierher zurück."
        }
        // alle paar Sekunden neu suchen: nach dem Wechsel des Handy-WLANs ist der Würfel unter einer anderen Adresse erreichbar
        val now = System.currentTimeMillis()
        if (!searching && now - wlanLastSearch > 7000) {
            wlanLastSearch = now
            bindToWifi()
            search()
        }
    }

    private fun applyWlan(js: JSONObject) {
        val avail = js.optBoolean("available", false)
        val st = js.optString("status", "")
        val info = js.optString("info", "")
        wlanStatus = st
        wlanGuide.visibility = View.GONE
        when {
            !avail -> {
                wlanStateText.text = "Die WLAN-Verwaltung ist auf CubePi75 nicht eingerichtet."
                wlanStateText.setTextColor(bad)
                wlanInfoText.text = "Auf dem Pi install_net.sh ausführen (siehe README)."
            }
            st == "verbunden" -> {
                wlanStateText.text = "Im WLAN verbunden"
                wlanStateText.setTextColor(good)
                wlanInfoText.text = info
                if (wlanWaitReturn) {
                    wlanWaitReturn = false
                    wlanInfoText.text = "Fertig. CubePi75 ist jetzt im Heim-WLAN" + (if (info.isNotEmpty()) " ($info)" else "") + ". Er ist auch unter http://Cube75.local erreichbar."
                }
            }
            st == "hotspot" -> {
                wlanStateText.text = "Hotspot aktiv – noch kein WLAN"
                wlanStateText.setTextColor(warn)
                wlanInfoText.text = "Netz auswählen und Passwort eingeben."
            }
            else -> {
                wlanStateText.text = "Suche …"
                wlanStateText.setTextColor(dim)
                wlanInfoText.text = info
            }
        }
        // Ergebnis des letzten Auftrags: "verbinde X" | "ok …" | "fehler …"
        val res = js.optString("result", "")
        val k = res.substringBefore(' ')
        val t = res.substringAfter(' ', "")
        wlanResultText.text = when (k) {
            "verbinde" -> "Verbinde mit $t …"
            "ok" -> "✓ $t"
            "fehler" -> "✗ $t"
            else -> t
        }
        wlanResultText.setTextColor(when (k) { "ok" -> good; "fehler" -> bad; else -> warn })
        wlanResultText.visibility = if (res.isEmpty()) View.GONE else View.VISIBLE
        val pn = phoneNets
        wlanNote.text = when {
            pn != null -> "Die Netze hat dein Handy gesucht. CubePi75 bleibt dabei im Hotspot."
            st == "hotspot" -> "Die Liste stammt vom letzten Suchlauf von CubePi75. Ohne Standort-Erlaubnis schaltet „Neu suchen“ den Hotspot für etwa 10 Sekunden ab."
            else -> ""
        }
        wlanScanBtn.isEnabled = !phoneScanning && js.optBoolean("busy", false).not() && avail
        // Netze
        wlanNets.clear()
        if (pn != null) wlanNets.addAll(pn)
        val arr = if (pn == null) js.optJSONArray("nets") else null
        if (arr != null) for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            wlanNets.add(WlanNet(o.optString("ssid"), o.optInt("sig"), o.optString("sec")))
        }
        renderWlanNets()
        // gespeicherte Netze
        wlanSavedBox.removeAllViews()
        val sv = js.optJSONArray("saved")
        if (sv == null || sv.length() == 0) {
            wlanSavedBox.addView(label("keine", 13f, dim))
        } else for (i in 0 until sv.length()) {
            val nm = sv.optString(i)
            val rowV = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                addView(label(nm, 15f).apply { maxLines = 1; ellipsize = TextUtils.TruncateAt.END }, LinearLayout.LayoutParams(0, WRAP, 1f))
                addView(button("Vergessen") { wlanForget(nm) }, LinearLayout.LayoutParams(WRAP, WRAP))
            }
            wlanSavedBox.addView(rowV, LinearLayout.LayoutParams(MATCH, WRAP))
        }
    }

    private fun signalBars(sig: Int): String = when {
        sig >= 75 -> "▂▄▆█"
        sig >= 55 -> "▂▄▆"
        sig >= 35 -> "▂▄"
        else -> "▂"
    }

    private fun renderWlanNets() {
        wlanNetsBox.removeAllViews()
        if (wlanNets.isEmpty()) {
            wlanNetsBox.addView(label("Keine Netze gefunden. „Neu suchen“ drücken.", 14f, dim))
            return
        }
        for (n in wlanNets) {
            val rowV = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(dp(4), dp(12), dp(4), dp(12))
                isClickable = true
                setOnClickListener { wlanChoose(n) }
                addView(label(n.ssid, 16f).apply { maxLines = 1; ellipsize = TextUtils.TruncateAt.END }, LinearLayout.LayoutParams(0, WRAP, 1f))
                if (n.sec.isNotEmpty()) addView(label("🔒", 14f, dim), LinearLayout.LayoutParams(WRAP, WRAP).apply { rightMargin = dp(10) })
                addView(label(signalBars(n.sig), 14f, good), LinearLayout.LayoutParams(WRAP, WRAP))
            }
            wlanNetsBox.addView(rowV, LinearLayout.LayoutParams(MATCH, WRAP))
        }
    }

    private fun wlanChoose(n: WlanNet) {
        wlanSel = n
        wlanManual = false
        wlanForm.visibility = View.VISIBLE
        wlanFormName.text = n.ssid
        wlanFormSec.text = if (n.sec.isNotEmpty()) "gesichert (${n.sec})" else "offenes Netz"
        wlanSsidEdit.visibility = View.GONE
        wlanHidBox.visibility = View.GONE
        wlanPwEdit.visibility = if (n.sec.isNotEmpty()) View.VISIBLE else View.GONE
        wlanShowPw.visibility = wlanPwEdit.visibility
        wlanPwEdit.setText("")
        wlanShowPw.isChecked = false
        if (n.sec.isNotEmpty()) wlanPwEdit.requestFocus()
    }

    private fun wlanChooseManual() {
        wlanSel = null
        wlanManual = true
        wlanForm.visibility = View.VISIBLE
        wlanFormName.text = "Anderes Netz"
        wlanFormSec.text = "Netzname und Passwort eingeben"
        wlanSsidEdit.visibility = View.VISIBLE
        wlanSsidEdit.setText("")
        wlanHidBox.visibility = View.VISIBLE
        wlanHidBox.isChecked = false
        wlanPwEdit.visibility = View.VISIBLE
        wlanShowPw.visibility = View.VISIBLE
        wlanPwEdit.setText("")
        wlanShowPw.isChecked = false
        wlanSsidEdit.requestFocus()
    }

    private fun form(vararg kv: Pair<String, String>): ByteArray =
        kv.joinToString("&") { URLEncoder.encode(it.first, "UTF-8") + "=" + URLEncoder.encode(it.second, "UTF-8") }.toByteArray(Charsets.UTF_8)

    /** Auftrag an den Würfel (POST /api/wlan); onDone(ok, Fehlertext). */
    private fun wlanPost(body: ByteArray, onDone: (Boolean, String) -> Unit) {
        val h = host
        if (h == null) { onDone(false, "Nicht mit CubePi75 verbunden"); return }
        io.execute {
            val r = request(h, "POST", "/api/wlan", body, 6000)
            var ok = false
            var err = "CubePi75 antwortet nicht"
            if (r != null) {
                try {
                    val js = JSONObject(String(r.second, Charsets.UTF_8))
                    ok = js.optBoolean("ok", false)
                    err = js.optString("error", if (ok) "" else "Fehler ${r.first}")
                } catch (e: Exception) {
                    err = "Fehler ${r.first}"
                }
            }
            ui.post { onDone(ok, err) }
        }
    }

    private fun wlanConnect() {
        val ssid = if (wlanManual) wlanSsidEdit.text.toString().trim() else (wlanSel?.ssid ?: "")
        val needPw = wlanManual || (wlanSel?.sec ?: "").isNotEmpty()
        val pw = if (needPw) wlanPwEdit.text.toString() else ""
        if (ssid.isEmpty()) { Toast.makeText(this, "Bitte den Netznamen eingeben.", Toast.LENGTH_SHORT).show(); return }
        if (pw.isNotEmpty() && (pw.length < 8 || pw.length > 63)) {
            Toast.makeText(this, "Das Passwort muss 8 bis 63 Zeichen haben.", Toast.LENGTH_LONG).show()
            return
        }
        val hidden = wlanManual && wlanHidBox.isChecked
        wlanGo.isEnabled = false
        wlanPost(form("act" to "connect", "ssid" to ssid, "password" to pw, "hidden" to (if (hidden) "1" else "0"))) { ok, err ->
            wlanGo.isEnabled = true
            if (!ok) {
                Toast.makeText(this, err, Toast.LENGTH_LONG).show()
            } else {
                wlanForm.visibility = View.GONE
                wlanPwEdit.setText("")
                wlanSel = null
                if (wlanStatus == "hotspot") wlanWaitReturn = true   // der Hotspot geht aus, das Handy verliert die Verbindung
                wlanResultText.visibility = View.VISIBLE
                wlanResultText.setTextColor(warn)
                wlanResultText.text = "Auftrag gesendet: Verbinde mit $ssid …"
                AlertDialog.Builder(this)
                    .setTitle("CubePi75 verbindet sich")
                    .setMessage(
                        "CubePi75 verbindet sich jetzt mit „$ssid“.\n\n" +
                        "Bei Erfolg zeigt er das grüne WLAN-Symbol und der Hotspot ist aus. Verbinde dein Handy dann wieder mit deinem normalen WLAN – die App findet CubePi75 danach selbst.\n\n" +
                        "Bei einem Fehler (zum Beispiel falsches Passwort) ist der Hotspot nach etwa einer Minute wieder da."
                    )
                    .setPositiveButton("OK", null)
                    .show()
            }
        }
    }

    private fun hasLocPerm(): Boolean =
        checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED

    /** Suche mit dem WLAN-Empfänger des Handys: der Hotspot des Würfels bleibt dabei an. */
    @Suppress("DEPRECATION")
    private fun wlanPhoneScan(userAsked: Boolean) {
        if (phoneScanning) return
        if (!hasLocPerm()) {
            if (!wlanPermDenied && (userAsked || !wlanPermAsked)) {
                wlanPermAsked = true
                requestPermissions(arrayOf(Manifest.permission.ACCESS_FINE_LOCATION), 14)
            }
            return
        }
        val wm = applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
        phoneScanning = true
        wlanScanBtn.isEnabled = false
        wlanScanBtn.text = "Suche …"
        try { wm.startScan() } catch (e: Exception) { }   // Android drosselt das; dann gelten die letzten Ergebnisse
        ui.postDelayed({
            phoneScanning = false
            wlanScanBtn.text = "Neu suchen"
            val list = try { readPhoneNets(wm) } catch (e: SecurityException) { null }
            if (list == null) {
                phoneNets = null
            } else if (list.isEmpty()) {
                phoneNets = null
                if (userAsked) Toast.makeText(this, "Das Handy findet keine Netze. Ist der Standort (GPS) eingeschaltet?", Toast.LENGTH_LONG).show()
            } else {
                phoneNets = list
            }
            wlanRefresh()
        }, 3500)
    }

    private fun readPhoneNets(wm: WifiManager): List<WlanNet> {
        val best = HashMap<String, WlanNet>()
        @Suppress("DEPRECATION")
        val results: List<ScanResult> = wm.scanResults ?: emptyList()
        for (r in results) {
            @Suppress("DEPRECATION")
            val ssid = r.SSID ?: continue
            if (ssid.isEmpty() || ssid == "Cube75") continue          // versteckte Netze und der Hotspot von CubePi75 selbst
            if (r.frequency >= 5925) continue                          // 6 GHz kann der Pi 3B+ nicht
            val cap = r.capabilities ?: ""
            val enterprise = cap.contains("EAP") && !cap.contains("PSK") && !cap.contains("SAE")
            if (enterprise) continue                                   // Firmen-WLAN mit Benutzername wird nicht unterstützt
            val sec = when {
                cap.contains("SAE") -> "WPA3"
                cap.contains("PSK") -> "WPA2"
                cap.contains("WEP") -> "WEP"
                else -> ""
            }
            val sig = ((r.level + 100) * 2).coerceIn(0, 100)
            val old = best[ssid]
            if (old == null || old.sig < sig) best[ssid] = WlanNet(ssid, sig, sec)
        }
        return best.values.sortedByDescending { it.sig }
    }

    private var wlanPermAsked = false
    private var wlanPermDenied = false

    private fun wlanScan() {
        if (!wlanPermDenied) {          // normaler Weg: das Handy sucht (fragt bei Bedarf einmal nach der Standort-Erlaubnis)
            wlanPhoneScan(true)
            return
        }
        val go = {
            wlanPost(form("act" to "scan")) { ok, err ->
                if (!ok) Toast.makeText(this, err, Toast.LENGTH_LONG).show()
                wlanRefresh()
            }
        }
        if (wlanStatus == "hotspot") {
            AlertDialog.Builder(this)
                .setTitle("Neu suchen")
                .setMessage("Für die Suche wird der Hotspot kurz abgeschaltet (etwa 10 Sekunden). Das Handy verbindet sich danach meist von selbst wieder. Fortfahren?")
                .setPositiveButton("Suchen") { _, _ -> go() }
                .setNegativeButton("Abbrechen", null)
                .show()
        } else go()
    }

    private fun wlanForget(name: String) {
        AlertDialog.Builder(this)
            .setTitle("Netz vergessen")
            .setMessage("„$name“ vergessen?")
            .setPositiveButton("Vergessen") { _, _ ->
                wlanPost(form("act" to "forget", "name" to name)) { ok, err ->
                    if (!ok) Toast.makeText(this, err, Toast.LENGTH_LONG).show()
                    wlanRefresh()
                }
            }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    /** Einmalig je App-Start: Würfel ohne WLAN (Hotspot-Betrieb) erkannt, Einrichtung anbieten. */
    private fun askWlanSetup() {
        if (wlanAsked) return
        wlanAsked = true
        AlertDialog.Builder(this)
            .setTitle("CubePi75 hat noch kein WLAN")
            .setMessage("CubePi75 läuft im Hotspot-Betrieb. Soll das WLAN jetzt eingerichtet werden?")
            .setPositiveButton("WLAN einrichten") { _, _ -> showWlan(true) }
            .setNegativeButton("Später", null)
            .show()
    }

    private fun buildWlan(): View {
        wlanStateText = label("…", 17f, dim, true)
        wlanInfoText = label("", 13f, dim)
        wlanResultText = label("", 14f, warn).apply { visibility = View.GONE }
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }
        val stateCard = card(label("Zustand", 16f, textCol, true), wlanStateText, wlanInfoText, wlanResultText)

        // Anleitung für die Ersteinrichtung (nur sichtbar, solange der Würfel nicht erreichbar ist)
        wlanGuide = card(
            label("Ersteinrichtung", 16f, textCol, true),
            label(
                "1. CubePi75 einschalten. Hat er kein bekanntes WLAN, macht er nach ein bis zwei Minuten den Hotspot „Cube75“ auf.\n" +
                "2. Handy mit dem Hotspot „Cube75“ verbinden (das Passwort hast du bei der Installation festgelegt). Fragt Android, ob die Verbindung ohne Internet bleiben soll, mit „Ja“ antworten.\n" +
                "3. Zurück in diese App: Sie findet CubePi75 und zeigt die WLAN-Netze in Reichweite.",
                14f, dim
            )
        )
        wlanGuide.addView(button("WLAN-Einstellungen des Handys öffnen") {
            try { startActivity(Intent(Settings.ACTION_WIFI_SETTINGS)) } catch (e: Exception) { Toast.makeText(this, "Einstellungen lassen sich nicht öffnen", Toast.LENGTH_SHORT).show() }
        }, lp(8))
        wlanGuide.addView(button("CubePi75 jetzt suchen") { bindToWifi(); search() }, lp(6))

        wlanNetsBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        wlanNote = label("", 12f, dim)
        wlanScanBtn = button("Neu suchen") { wlanScan() }
        val netsCard = card(label("Netze in Reichweite", 16f, textCol, true), wlanNetsBox)
        netsCard.addView(wlanScanBtn, lp(8))
        netsCard.addView(wlanNote, lp(6))

        fun edit(hintText: String, pw: Boolean): EditText = EditText(this).apply {
            hint = hintText
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 15f
            setSingleLine(true)
            inputType = if (pw) InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            else InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            background = rounded(Color.rgb(36, 38, 54), 10)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        wlanFormName = label("", 17f, textCol, true)
        wlanFormSec = label("", 13f, dim)
        wlanSsidEdit = edit("Netzname", false).apply { visibility = View.GONE }
        wlanPwEdit = edit("Passwort", true)
        wlanShowPw = CheckBox(this).apply {
            text = "Passwort anzeigen"
            setTextColor(dim)
            setOnCheckedChangeListener { _, on ->
                val sel = wlanPwEdit.selectionEnd
                wlanPwEdit.inputType = if (on) InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
                else InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
                wlanPwEdit.setSelection(sel.coerceIn(0, wlanPwEdit.text.length))
            }
        }
        wlanHidBox = CheckBox(this).apply { text = "verstecktes Netz"; setTextColor(dim); visibility = View.GONE }
        wlanGo = button("Verbinden") { wlanConnect() }.apply { background = rounded(accent, 12) }
        wlanForm = card(wlanFormName, wlanFormSec, wlanSsidEdit, wlanPwEdit, wlanShowPw, wlanHidBox)
        wlanForm.addView(row(button("Abbrechen") { wlanForm.visibility = View.GONE; wlanSel = null }, wlanGo), lp(8))
        wlanForm.visibility = View.GONE

        val manualCard = card(label("Anderes Netz", 16f, textCol, true), button("Name selbst eingeben") { wlanChooseManual() })
        wlanSavedBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val savedCard = card(label("Gespeicherte Netze", 16f, textCol, true), wlanSavedBox)

        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(4), 0, dp(24))
            addView(stateCard)
            addView(wlanGuide)
            addView(netsCard)
            addView(wlanForm)
            addView(manualCard)
            addView(savedCard)
        }
        val back = TextView(this).apply {
            text = "‹"
            textSize = 34f
            setTextColor(textCol)
            gravity = Gravity.CENTER
            setPadding(dp(4), 0, dp(14), dp(4))
            contentDescription = "Zurück"
            isClickable = true
            setOnClickListener { showWlan(false) }
        }
        val top = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(back, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(label("WLAN einrichten", 20f, textCol, true), LinearLayout.LayoutParams(WRAP, WRAP))
        }
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            visibility = View.GONE
            isClickable = true
            addView(top, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(ScrollView(this@MainActivity).apply {
                isVerticalScrollBarEnabled = false
                addView(body, FrameLayout.LayoutParams(MATCH, WRAP))
            }, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }
    }

    // ---------------------------------------------------------------- Eigene Bilder (Galerie)

    private class ImgMeta(val id: String, val name: String, val w: Int, val h: Int, val n: Int, val mode: Int, val fit: Int, val fx: Int, val col: Int, val mv: Int = 0)

    private val imgList = ArrayList<ImgMeta>()
    private var imgCur = ""
    private var selImg = ""
    private var upMode = 0
    private var upFit = 0
    private var upFx = 0
    private var upMv = 0
    private var upCol = 0xFF8C00
    private var uploading = false
    private val thumbCache = HashMap<String, Bitmap>()

    private val modeNames = listOf("Rundum", "Um die Ecke", "Jede Seite", "Aufrecht")
    private val modeInfo = listOf(
        "Rundum: Das Bild läuft rundherum um den ganzen Cube.",
        "Um die Ecke: Das Bild wird um eine Ecke gewickelt (Blick auf die obere Ecke).",
        "Jede Seite: Das ganze Bild steht auf jeder Fläche.",
        "Aufrecht: Bleibt an der Schwerkraft ausgerichtet, egal wie der Cube gedreht wird (braucht den Lagesensor)."
    )
    private val fxNames = listOf("Original", "Invertiert", "Schwarzweiß", "Einfarbig")
    private val fxInfo = listOf(
        "Original: Farben wie im Bild.",
        "Invertiert: Alle Farben umgekehrt (Negativ), dunkle Reste werden ganz schwarz.",
        "Schwarzweiß: Das Bild in Graustufen.",
        "Einfarbig: Das Bild wird in der gewählten Farbe gezeigt, die Helligkeit bleibt."
    )
    private val mvNames = listOf("Keine", "Drehen", "Wippen", "Staub", "Explosion", "Wirbel", "Glitch", "Wellen", "Pulsieren", "Glanz", "Zufall")
    private val mvInfo = listOf(
        "Keine: Das Bild steht still.",
        "Drehen: Das Bild dreht sich langsam um die Hochachse des Cubes.",
        "Wippen: Das Bild wippt sanft hin und her.",
        "Staub: Das Bild bleibt kurz stehen, zerfällt zu Staub und baut sich wieder auf.",
        "Explosion: Das Bild zerplatzt nach außen und fliegt wieder zusammen.",
        "Wirbel: Das Bild löst sich in einem Wirbel auf und baut sich wieder auf.",
        "Glitch: Das Bild stört sich kurz mit Digitalfehlern und verschwindet im Rauschen.",
        "Wellen: Wellen laufen durch das Bild.",
        "Pulsieren: Das Bild pulsiert in der Helligkeit.",
        "Glanz: Ein Glanzlicht läuft über das Bild.",
        "Zufall: Die Effekte wechseln nach und nach von selbst."
    )
    private val palette = listOf(0xFF2020, 0xFF8C00, 0xFFE000, 0x20E040, 0x00E0E0, 0x2060FF, 0xB050FF, 0xFF40B0, 0xFFFFFF)
    private fun hex6(c: Int): String = String.format("%06x", c and 0xFFFFFF)
    private fun thumbKey(m: ImgMeta): String = "${m.id}:${m.fx}:${m.col}"
    private val fitNames = listOf("Füllen", "Einpassen")
    private val fitInfo = "Füllen schneidet zu, Einpassen zeigt das ganze Bild mit schwarzem Rand."

    private fun enc(s: String): String = URLEncoder.encode(s, "UTF-8").replace("+", "%20")

    /** Allgemeine Anfrage an den Würfel; Rückgabe (Statuscode, Antwort) oder null, wenn er nicht antwortet. */
    private fun request(h: String, method: String, path: String, body: ByteArray?, timeoutMs: Int): Pair<Int, ByteArray>? {
        return try {
            val c = URL("http://$h$path").openConnection() as HttpURLConnection
            try {
                c.requestMethod = method
                c.connectTimeout = 3000
                c.readTimeout = timeoutMs
                c.useCaches = false
                if (body != null) {
                    c.doOutput = true
                    c.setFixedLengthStreamingMode(body.size)
                    c.outputStream.use { it.write(body) }
                }
                val code = c.responseCode
                val stream = if (code in 200..299) c.inputStream else c.errorStream
                val data = if (stream != null) stream.use { it.readBytes() } else ByteArray(0)
                Pair(code, data)
            } finally {
                c.disconnect()
            }
        } catch (e: Exception) {
            null
        }
    }

    /** Bild-Schnittstelle: Rückgabe (Antwort als JSON, Fehlertext). Genau eines von beiden ist gesetzt. */
    private fun api(method: String, path: String, body: ByteArray? = null, timeoutMs: Int = 5000): Pair<JSONObject?, String?> {
        val h = host ?: return Pair(null, "Nicht verbunden")
        val r = request(h, method, path, body, timeoutMs) ?: return Pair(null, "CubePi75 antwortet nicht")
        val txt = String(r.second, Charsets.UTF_8)
        return try {
            val js = JSONObject(txt)
            if (r.first in 200..299 && !js.has("error")) Pair(js, null) else Pair(null, js.optString("error", "Fehler ${r.first}"))
        } catch (e: Exception) {
            Pair(null, when (r.first) {
                404 -> "Die Software auf CubePi75 kennt diese Funktion noch nicht (Pi aktualisieren)."
                413 -> "Datei zu groß."
                else -> "Fehler ${r.first}"
            })
        }
    }

    private fun loadImgs() {
        if (host == null) return
        io.execute {
            val r = api("GET", "/api/img/list")
            val js = r.first
            if (js != null) ui.post { applyImgList(js) }
        }
    }

    private fun applyImgList(js: JSONObject) {
        val arr = js.optJSONArray("imgs") ?: return
        imgList.clear()
        for (i in 0 until arr.length()) {
            val o = arr.getJSONObject(i)
            imgList.add(ImgMeta(o.optString("id"), o.optString("name"), o.optInt("w"), o.optInt("h"), o.optInt("n", 1), o.optInt("mode"), o.optInt("fit"),
                o.optInt("fx"), o.optString("col", "ffffff").toIntOrNull(16) ?: 0xFFFFFF, o.optInt("mv")))
        }
        imgCur = js.optString("cur", "")
        val keys = imgList.map { thumbKey(it) }.toSet()
        thumbCache.keys.retainAll(keys)
        if (imgList.none { it.id == selImg }) {
            selImg = if (imgList.any { it.id == imgCur }) imgCur else (imgList.firstOrNull()?.id ?: "")
        }
        imgSummary.text = if (imgList.isEmpty()) "Noch keine Bilder. Logo, Foto oder GIF auf CubePi75 bringen."
        else "${imgList.size} Bilder gespeichert" + (imgList.firstOrNull { it.id == imgCur }?.let { " · zuletzt gezeigt: ${it.name}" } ?: "")
        renderGallery()
    }

    private fun showGallery(on: Boolean) {
        galleryView.visibility = if (on) View.VISIBLE else View.GONE
        if (on) loadImgs()
    }

    private fun modeChips(cur: Int, onPick: (Int) -> Unit): View {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        for (r in 0..1) {
            box.addView(row(
                chip(modeNames[r * 2], cur == r * 2) { onPick(r * 2) },
                chip(modeNames[r * 2 + 1], cur == r * 2 + 1) { onPick(r * 2 + 1) }
            ), LinearLayout.LayoutParams(MATCH, WRAP))
        }
        return box
    }

    private fun fitChips(cur: Int, onPick: (Int) -> Unit): View =
        row(chip(fitNames[0], cur == 0) { onPick(0) }, chip(fitNames[1], cur == 1) { onPick(1) })

    private fun fxChips(cur: Int, onPick: (Int) -> Unit): View {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        for (r in 0..1) {
            box.addView(row(
                chip(fxNames[r * 2], cur == r * 2) { onPick(r * 2) },
                chip(fxNames[r * 2 + 1], cur == r * 2 + 1) { onPick(r * 2 + 1) }
            ), LinearLayout.LayoutParams(MATCH, WRAP))
        }
        return box
    }

    private fun mvChips(cur: Int, onPick: (Int) -> Unit): View {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        var i = 0
        while (i < mvNames.size) {
            val views = ArrayList<View>()
            for (k in i until minOf(i + 3, mvNames.size)) views.add(chip(mvNames[k], cur == k) { onPick(k) })
            while (views.size < 3) views.add(View(this))
            box.addView(row(*views.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
            i += 3
        }
        return box
    }

    private fun colorRow(cur: Int, onPick: (Int) -> Unit): View {
        val r = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        for (c in palette) {
            val dot = View(this).apply {
                background = oval(Color.rgb((c shr 16) and 255, (c shr 8) and 255, c and 255)).apply {
                    if ((cur and 0xFFFFFF) == c) setStroke(dp(3), Color.WHITE) else setStroke(dp(1), Color.rgb(60, 62, 80))
                }
                isClickable = true
                setOnClickListener { onPick(c) }
            }
            r.addView(dot, LinearLayout.LayoutParams(0, dp(34), 1f).apply { setMargins(dp(3), dp(4), dp(3), dp(4)) })
        }
        return r
    }

    private fun renderUpOptions() {
        upModeBox.removeAllViews()
        upModeBox.addView(modeChips(upMode) { upMode = it; renderUpOptions() }, LinearLayout.LayoutParams(MATCH, WRAP))
        upModeBox.addView(label(modeInfo[upMode.coerceIn(0, 3)], 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
        upFitBox.removeAllViews()
        upFitBox.addView(fitChips(upFit) { upFit = it; renderUpOptions() }, LinearLayout.LayoutParams(MATCH, WRAP))
        upFxBox.removeAllViews()
        upFxBox.addView(fxChips(upFx) { upFx = it; renderUpOptions() }, LinearLayout.LayoutParams(MATCH, WRAP))
        upFxBox.addView(label(fxInfo[upFx.coerceIn(0, 3)], 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
        if (upFx == 3) upFxBox.addView(colorRow(upCol) { upCol = it; renderUpOptions() }, LinearLayout.LayoutParams(MATCH, WRAP))
        upMvBox.removeAllViews()
        upMvBox.addView(mvChips(upMv) { upMv = it; renderUpOptions() }, LinearLayout.LayoutParams(MATCH, WRAP))
        upMvBox.addView(label(mvInfo[upMv.coerceIn(0, mvNames.size - 1)], 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
    }

    private fun loadThumb(key: String, id: String, iv: ImageView) {
        val h = host ?: return
        io.execute {
            val r = request(h, "GET", "/api/img/thumb?id=$id", null, 4000)
            if (r != null && r.first == 200) {
                val bmp = BitmapFactory.decodeByteArray(r.second, 0, r.second.size)
                if (bmp != null) ui.post { thumbCache[key] = bmp; iv.setImageBitmap(bmp) }
            }
        }
    }

    private fun imgTile(m: ImgMeta): View {
        val sel = m.id == selImg
        val iv = ImageView(this).apply {
            setBackgroundColor(Color.BLACK)
            scaleType = ImageView.ScaleType.FIT_CENTER
        }
        val key = thumbKey(m)
        val cached = thumbCache[key]
        if (cached != null) iv.setImageBitmap(cached) else loadThumb(key, m.id, iv)
        val nm = label(m.name, 12f, if (m.id == imgCur) Color.rgb(214, 170, 255) else textCol).apply {
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.END
            gravity = Gravity.CENTER_HORIZONTAL
        }
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(4), dp(4), dp(4), dp(4))
            background = rounded(Color.rgb(30, 32, 46), 12, accent, if (sel) 2 else 0)
            addView(iv, LinearLayout.LayoutParams(MATCH, dp(92)))
            addView(nm, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(3) })
            isClickable = true
            setOnClickListener { selImg = m.id; showImg(m.id); renderGallery() }
        }
    }

    private fun renderGallery() {
        galGrid.removeAllViews()
        if (imgList.isEmpty()) galGrid.addView(label("Noch keine Bilder.", 14f, dim))
        var i = 0
        while (i < imgList.size) {
            val r = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            for (k in 0..2) {
                val m = imgList.getOrNull(i + k)
                val lp = LinearLayout.LayoutParams(0, WRAP, 1f)
                lp.setMargins(dp(3), dp(3), dp(3), dp(3))
                r.addView(if (m != null) imgTile(m) else View(this), lp)
            }
            galGrid.addView(r, LinearLayout.LayoutParams(MATCH, WRAP))
            i += 3
        }
        renderUpOptions()
        renderSelImg()
    }

    private fun renderSelImg() {
        galSel.removeAllViews()
        val m = imgList.firstOrNull { it.id == selImg }
        galSel.visibility = if (m == null) View.GONE else View.VISIBLE
        if (m == null) return
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }
        galSel.addView(label(m.name, 17f, textCol, true), lp(0))
        galSel.addView(label("${m.w}×${m.h}" + (if (m.n > 1) " · ${m.n} Bilder (GIF)" else "") + (if (m.id == imgCur) " · läuft" else ""), 12f, dim), lp(0))
        galSel.addView(label("Darstellung", 12f, dim), lp(10))
        galSel.addView(modeChips(m.mode) { setImg(m.id, "mode=$it") }, lp(2))
        galSel.addView(label(modeInfo[m.mode.coerceIn(0, 3)], 12f, dim), lp(4))
        galSel.addView(label("Anpassung", 12f, dim), lp(10))
        galSel.addView(fitChips(m.fit) { setImg(m.id, "fit=$it") }, lp(2))
        galSel.addView(label(fitInfo, 12f, dim), lp(4))
        galSel.addView(label("Farbe", 12f, dim), lp(10))
        galSel.addView(fxChips(m.fx) { setImg(m.id, "fx=$it&col=${hex6(m.col)}") }, lp(2))
        galSel.addView(label(fxInfo[m.fx.coerceIn(0, 3)], 12f, dim), lp(4))
        if (m.fx == 3) galSel.addView(colorRow(m.col) { setImg(m.id, "fx=3&col=${hex6(it)}") }, lp(2))
        galSel.addView(label("Bewegung", 12f, dim), lp(10))
        galSel.addView(mvChips(m.mv) { setImg(m.id, "mv=$it") }, lp(2))
        galSel.addView(label(mvInfo[m.mv.coerceIn(0, mvNames.size - 1)], 12f, dim), lp(4))
        galSel.addView(row(
            button("Zeigen") { showImg(m.id) },
            button("Umbenennen") { renameDialog(m) },
            button("Löschen") { deleteDialog(m) }
        ), lp(12))
    }

    private fun galToast(msg: String) { Toast.makeText(this, msg, Toast.LENGTH_LONG).show() }

    private fun showImg(id: String) {
        io.execute {
            val r = api("GET", "/api/img/show?id=$id")
            val js = r.first
            if (js != null) ui.post { applyImgList(js) } else ui.post { galToast(r.second ?: "Fehler") }
        }
    }

    private fun setImg(id: String, query: String) {
        io.execute {
            val r = api("POST", "/api/img/set?id=$id&$query")
            val js = r.first
            if (js != null) ui.post { applyImgList(js) } else ui.post { galToast(r.second ?: "Fehler") }
        }
    }

    private fun renameDialog(m: ImgMeta) {
        val e = EditText(this).apply {
            setText(m.name)
            setSingleLine(true)
            filters = arrayOf(InputFilter.LengthFilter(31))
            setSelection(text.length)
        }
        AlertDialog.Builder(this)
            .setTitle("Name des Bildes")
            .setView(e)
            .setPositiveButton("OK") { _, _ ->
                val n = e.text.toString().trim()
                if (n.isNotEmpty()) setImg(m.id, "name=${enc(n)}")
            }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    private fun deleteDialog(m: ImgMeta) {
        AlertDialog.Builder(this)
            .setTitle("Bild löschen?")
            .setMessage("„${m.name}“ wird von CubePi75 gelöscht.")
            .setPositiveButton("Löschen") { _, _ ->
                io.execute {
                    val r = api("POST", "/api/img/del?id=${m.id}")
                    val js = r.first
                    if (js != null) ui.post { applyImgList(js) } else ui.post { galToast(r.second ?: "Fehler") }
                }
            }
            .setNegativeButton("Abbrechen", null)
            .show()
    }

    private fun pickImages() {
        if (host == null) { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        if (uploading) return
        val i = Intent(Intent.ACTION_GET_CONTENT).apply {
            type = "image/*"
            addCategory(Intent.CATEGORY_OPENABLE)
            putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
        }
        @Suppress("DEPRECATION")
        startActivityForResult(Intent.createChooser(i, "Bild oder GIF wählen"), 13)
    }

    private fun displayName(u: Uri): String {
        try {
            contentResolver.query(u, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                if (c.moveToFirst()) {
                    val n = c.getString(0)
                    if (!n.isNullOrBlank()) return n
                }
            }
        } catch (_: Exception) {
        }
        return "Bild"
    }

    /** Foto lesen, nach EXIF drehen, auf höchstens 256 Pixel verkleinern, Transparenz auf Schwarz. */
    private fun decodeScaled(bytes: ByteArray): Bitmap? {
        val o = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, o)
        if (o.outWidth <= 0 || o.outHeight <= 0) return null
        var sample = 1
        while (maxOf(o.outWidth, o.outHeight) / (sample * 2) >= 256) sample *= 2
        val o2 = BitmapFactory.Options().apply { inSampleSize = sample }
        val src = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, o2) ?: return null
        val rot = Matrix()
        try {
            val ori = ExifInterface(ByteArrayInputStream(bytes)).getAttributeInt(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL)
            when (ori) {
                ExifInterface.ORIENTATION_ROTATE_90 -> rot.postRotate(90f)
                ExifInterface.ORIENTATION_ROTATE_180 -> rot.postRotate(180f)
                ExifInterface.ORIENTATION_ROTATE_270 -> rot.postRotate(270f)
                ExifInterface.ORIENTATION_FLIP_HORIZONTAL -> rot.postScale(-1f, 1f)
                ExifInterface.ORIENTATION_FLIP_VERTICAL -> rot.postScale(1f, -1f)
                ExifInterface.ORIENTATION_TRANSPOSE -> { rot.postRotate(90f); rot.postScale(-1f, 1f) }
                ExifInterface.ORIENTATION_TRANSVERSE -> { rot.postRotate(270f); rot.postScale(-1f, 1f) }
                else -> {}
            }
        } catch (_: Exception) {
        }
        val b = if (rot.isIdentity) src else Bitmap.createBitmap(src, 0, 0, src.width, src.height, rot, true)
        val k = minOf(1f, 256f / maxOf(b.width, b.height))
        val w = maxOf(1, Math.round(b.width * k))
        val h = maxOf(1, Math.round(b.height * k))
        val out = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val cv = Canvas(out)
        cv.drawColor(Color.BLACK)
        cv.drawBitmap(b, null, Rect(0, 0, w, h), Paint(Paint.FILTER_BITMAP_FLAG))
        return out
    }

    private fun uploadOne(u: Uri, name: String, mode: Int, fit: Int, fx: Int, col: Int, mv: Int): JSONObject {
        val stream = contentResolver.openInputStream(u) ?: throw Exception("Datei nicht lesbar")
        val bytes = stream.use { it.readBytes() }
        if (bytes.size > 40_000_000) throw Exception("Datei zu groß")
        val q = "name=${enc(name)}&mode=$mode&fit=$fit&fx=$fx&mv=$mv&col=${hex6(col)}"
        val body: ByteArray
        val path: String
        if (bytes.size > 6 && String(bytes, 0, 4, Charsets.ISO_8859_1) == "GIF8") {
            if (bytes.size > 12_000_000) throw Exception("GIF ist größer als 12 MB")
            body = bytes
            path = "/api/img/up?$q&kind=gif"
        } else {
            val bmp = decodeScaled(bytes) ?: throw Exception("Bild nicht lesbar")
            val w = bmp.width
            val h = bmp.height
            val px = IntArray(w * h)
            bmp.getPixels(px, 0, w, 0, 0, w, h)
            val out = ByteArray(w * h * 3)
            for (i in px.indices) {
                val p = px[i]
                out[i * 3] = ((p shr 16) and 255).toByte()
                out[i * 3 + 1] = ((p shr 8) and 255).toByte()
                out[i * 3 + 2] = (p and 255).toByte()
            }
            bmp.recycle()
            body = out
            path = "/api/img/up?$q&kind=rgb&w=$w&h=$h"
        }
        val r = api("POST", path, body, 60000)
        return r.first ?: throw Exception(r.second ?: "Fehler")
    }

    private fun uploadUris(uris: List<Uri>) {
        if (uploading) return
        uploading = true
        val mode = upMode
        val fit = upFit
        val fx = upFx
        val mv = upMv
        val col = upCol
        val typed = upNameEdit.text.toString().trim()
        io.execute {
            var done = 0
            val fails = ArrayList<String>()
            for ((i, u) in uris.withIndex()) {
                val fname = displayName(u)
                ui.post { galStatus.setTextColor(dim); galStatus.text = "Lade hoch ${i + 1} von ${uris.size}: $fname …" }
                val nm = if (uris.size == 1 && typed.isNotEmpty()) typed else fname.substringBeforeLast('.', fname)
                try {
                    val js = uploadOne(u, nm.ifBlank { "Bild" }, mode, fit, fx, col, mv)
                    done++
                    ui.post { selImg = js.optString("new", selImg); applyImgList(js) }
                } catch (e: Exception) {
                    fails.add("$fname: ${e.message}")
                }
            }
            ui.post {
                uploading = false
                if (done > 0) upNameEdit.setText("")
                galStatus.text = (if (done > 0) "$done hochgeladen. " else "") + fails.joinToString(" · ")
                galStatus.setTextColor(if (fails.isEmpty()) dim else bad)
            }
        }
    }

    private fun buildGallery(): View {
        galStatus = label("", 13f, dim)
        upNameEdit = EditText(this).apply {
            hint = "Name (leer = Dateiname)"
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 14f
            setSingleLine(true)
            filters = arrayOf(InputFilter.LengthFilter(31))
            background = rounded(Color.rgb(36, 38, 54), 10)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        upModeBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        upFitBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        upFxBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        upMvBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        galGrid = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        galSel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = rounded(panel, 16)
            setPadding(dp(14), dp(12), dp(14), dp(12))
            visibility = View.GONE
        }
        val addBtn = button("＋  Bild oder GIF hinzufügen") { pickImages() }.apply { background = rounded(accent, 12) }
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }
        val newCard = card(label("Neues Bild", 16f, textCol, true))
        newCard.addView(label("Darstellung für neue Bilder", 12f, dim), lp(8))
        newCard.addView(upModeBox, lp(2))
        newCard.addView(label("Anpassung", 12f, dim), lp(8))
        newCard.addView(upFitBox, lp(2))
        newCard.addView(label(fitInfo, 12f, dim), lp(4))
        newCard.addView(label("Farbe", 12f, dim), lp(8))
        newCard.addView(upFxBox, lp(2))
        newCard.addView(label("Bewegung", 12f, dim), lp(8))
        newCard.addView(upMvBox, lp(2))
        newCard.addView(upNameEdit, lp(10))
        newCard.addView(addBtn, lp(10))
        newCard.addView(galStatus, lp(6))

        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(4), 0, dp(24))
            addView(newCard)
            addView(label("Gespeicherte Bilder", 16f, textCol, true), LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(galGrid, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(10) })
            addView(galSel, LinearLayout.LayoutParams(MATCH, WRAP))
        }
        val back = TextView(this).apply {
            text = "‹"
            textSize = 34f
            setTextColor(textCol)
            gravity = Gravity.CENTER
            setPadding(dp(4), 0, dp(14), dp(4))
            contentDescription = "Zurück"
            isClickable = true
            setOnClickListener { showGallery(false) }
        }
        val top = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(back, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(label("Eigene Bilder", 20f, textCol, true), LinearLayout.LayoutParams(WRAP, WRAP))
        }
        renderUpOptions()
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            visibility = View.GONE
            isClickable = true
            addView(top, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(ScrollView(this@MainActivity).apply {
                isVerticalScrollBarEnabled = false
                addView(body, FrameLayout.LayoutParams(MATCH, WRAP))
            }, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }
    }

    // ---------------------------------------------------------------- Uhr und Wetter (Wetter aus dem Internet, Einstellungen auf dem CubePi75)

    private fun showLive(on: Boolean) {
        liveView.visibility = if (on) View.VISIBLE else View.GONE
        ui.removeCallbacks(livePoll)
        if (on) {
            loadLive()
            ui.postDelayed(livePoll, 6000)
        }
    }

    private val livePoll = object : Runnable {
        override fun run() {
            if (liveView.visibility == View.VISIBLE) {
                if (!liveTouch) loadLive()
                ui.postDelayed(this, 6000)
            }
        }
    }

    private fun liveMsg(t: String, bad: Boolean) {
        liveStatus.text = t
        liveStatus.setTextColor(if (bad) warn else dim)
    }

    private fun loadLive() {
        if (host == null) return
        io.execute {
            val r = api("GET", "/api/live")
            val js = r.first
            ui.post {
                if (js != null) applyLive(js)
                else liveMsg(r.second ?: "Fehler", true)
            }
        }
    }

    private fun liveSet(q: String) {
        io.execute {
            val r = api("POST", "/api/live/set?$q")
            val js = r.first
            ui.post { if (js != null) applyLive(js) else liveMsg(r.second ?: "Fehler", true) }
        }
    }

    private fun applyLive(js: JSONObject) {
        val w = js.optJSONObject("weather") ?: return
        val c = js.optJSONObject("clock") ?: return
        val hasPlace = w.optBoolean("has_place")
        val place = w.optString("place")
        livePlace.text = if (hasPlace) place else "nicht eingestellt"
        liveSummary.text = if (hasPlace) "Wetter für $place" else "Noch kein Ort eingestellt"
        val ok = w.optBoolean("ok")
        val errText = w.optString("error")
        if (ok) {
            val min = (w.optInt("age_s") / 60)
            liveInfo.text = "Aktuell: ${Math.round(w.optDouble("temp"))} °C, Tief/Hoch ${Math.round(w.optDouble("tmin"))}/${Math.round(w.optDouble("tmax"))} °C, " +
                "Regen ${w.optInt("rain_pct")} %, Wind ${Math.round(w.optDouble("wind_kmh"))} km/h ${w.optString("wind_dir")} (vor ${if (min < 1) "weniger als 1" else min.toString()} min abgerufen)"
            liveInfo.setTextColor(dim)
        } else if (!hasPlace) {
            liveInfo.text = "Noch kein Ort eingestellt: Name oder Postleitzahl eingeben und suchen."
            liveInfo.setTextColor(dim)
        } else if (errText.isNotEmpty()) {
            liveInfo.text = "Kein Wetter: $errText"
            liveInfo.setTextColor(warn)
        } else {
            liveInfo.text = "Wetter wird abgerufen …"
            liveInfo.setTextColor(dim)
        }
        // Wetterseiten
        liveOptBox.removeAllViews()
        val opts = ArrayList<View>()
        for ((k, t) in listOf("minmax" to "Tief/Hoch", "rain" to "Regen", "wind" to "Wind", "tomorrow" to "Morgen")) {
            val on = w.optInt(k) != 0
            opts.add(chip(t, on) { liveSet("$k=${if (on) 0 else 1}") })
        }
        liveOptBox.addView(row(*opts.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
        // Seiten der Uhr (Bits: 1 Uhrzeit, 2 Datum, 4 Temperatur; mindestens eine bleibt an)
        livePagesBox.removeAllViews()
        val pages = c.optInt("pages", 3)
        val pv = ArrayList<View>()
        for ((bit, t) in listOf(1 to "Uhrzeit", 2 to "Datum", 4 to "Temperatur")) {
            pv.add(chip(t, (pages and bit) != 0) {
                val n = pages xor bit
                if (n != 0) liveSet("pages=$n")
            })
        }
        livePagesBox.addView(row(*pv.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
        // Übergang
        liveFxBox.removeAllViews()
        val fxList = listOf(0 to "Überblenden", 3 to "Staub", 4 to "Explosion", 5 to "Wirbel", 6 to "Glitch", 10 to "Zufall")
        val curFx = c.optInt("fx", 3)
        var i = 0
        while (i < fxList.size) {
            val views = ArrayList<View>()
            for (k in i until minOf(i + 3, fxList.size)) views.add(chip(fxList[k].second, curFx == fxList[k].first) { liveSet("fx=${fxList[k].first}") })
            liveFxBox.addView(row(*views.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
            i += 3
        }
        // Regler (nicht verstellen, solange der Finger darauf ist)
        if (!liveTouch) {
            liveWp.progress = (w.optInt("wpage", 5) - 3).coerceIn(0, 27)
            liveRf.progress = (w.optInt("refresh", 15) / 5 - 1).coerceIn(0, 23)
            liveCp.progress = (c.optInt("cpage", 8) - 3).coerceIn(0, 57)
        }
        liveWpLabel.text = "${liveWp.progress + 3} s"
        liveRfLabel.text = "${(liveRf.progress + 1) * 5} min"
        liveCpLabel.text = "${liveCp.progress + 3} s"
    }

    private fun liveSearch() {
        val q = liveQuery.text.toString().trim()
        if (q.length < 2) { liveMsg("Bitte mindestens 2 Zeichen eingeben.", true); return }
        liveMsg("Suche …", false)
        liveResBox.removeAllViews()
        io.execute {
            val r = api("GET", "/api/live/search?q=${enc(q)}", null, 30000)
            val js = r.first
            ui.post {
                if (js == null) { liveMsg(r.second ?: "Suche fehlgeschlagen", true); return@post }
                val arr = js.optJSONArray("results")
                if (arr == null || arr.length() == 0) { liveMsg("Nichts gefunden. Anderen Namen oder die Postleitzahl probieren.", true); return@post }
                liveMsg("Ort antippen zum Übernehmen:", false)
                for (k in 0 until arr.length()) {
                    val o = arr.getJSONObject(k)
                    val name = o.optString("label")
                    val coords = String.format(java.util.Locale.US, "lat=%.5f&lon=%.5f", o.optDouble("lat"), o.optDouble("lon"))
                    liveResBox.addView(button(name) {
                        liveResBox.removeAllViews()
                        liveMsg("", false)
                        liveSet("place=${enc(name)}&$coords")
                    }, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
                }
            }
        }
    }

    private fun liveSeek(max: Int, lbl: () -> TextView, text: (Int) -> String, send: (Int) -> String): SeekBar =
        SeekBar(this).apply {
            this.max = max
            progressTintList = ColorStateList.valueOf(accent)
            thumbTintList = ColorStateList.valueOf(accent)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(s: SeekBar?, p: Int, fromUser: Boolean) { lbl().text = text(p) }
                override fun onStartTrackingTouch(s: SeekBar?) { liveTouch = true }
                override fun onStopTrackingTouch(s: SeekBar?) {
                    liveTouch = false
                    liveSet(send(progress))
                }
            })
        }

    private fun buildLive(): View {
        liveStatus = label("", 13f, dim)
        liveInfo = label("", 13f, dim)
        livePlace = label("", 13f, dim).apply { gravity = Gravity.END }
        liveQuery = EditText(this).apply {
            hint = "Ortsname oder PLZ"
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 14f
            setSingleLine(true)
            filters = arrayOf(InputFilter.LengthFilter(60))
            background = rounded(Color.rgb(36, 38, 54), 10)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        liveResBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        liveOptBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        livePagesBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        liveFxBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        liveWpLabel = label("", 13f, dim).apply { gravity = Gravity.END }
        liveRfLabel = label("", 13f, dim).apply { gravity = Gravity.END }
        liveCpLabel = label("", 13f, dim).apply { gravity = Gravity.END }
        liveWp = liveSeek(27, { liveWpLabel }, { "${it + 3} s" }, { "wpage=${it + 3}" })
        liveRf = liveSeek(23, { liveRfLabel }, { "${(it + 1) * 5} min" }, { "refresh=${(it + 1) * 5}" })
        liveCp = liveSeek(57, { liveCpLabel }, { "${it + 3} s" }, { "cpage=${it + 3}" })
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }
        fun lab(l: String, v: TextView) = row(label(l, 12f, dim), v)

        val weatherCard = card(label("Wetter", 16f, textCol, true))
        weatherCard.addView(label("Die Daten kommen aus dem Internet (Open-Meteo, ohne Anmeldung). CubePi75 braucht dafür WLAN mit Internet und schickt nur die Koordinaten des Orts.", 12f, dim), lp(4))
        weatherCard.addView(lab("Ort", livePlace), lp(10))
        weatherCard.addView(liveQuery, lp(4))
        weatherCard.addView(row(
            button("Suchen") { liveSearch() }.apply { background = rounded(accent, 12) },
            button("Ort löschen") { liveResBox.removeAllViews(); liveMsg("", false); liveSet("clear=1") }
        ), lp(6))
        weatherCard.addView(liveResBox, lp(2))
        weatherCard.addView(liveStatus, lp(4))
        weatherCard.addView(liveInfo, lp(4))
        weatherCard.addView(label("Wetterseiten (Temperatur immer)", 12f, dim), lp(10))
        weatherCard.addView(liveOptBox, lp(2))
        weatherCard.addView(lab("Sekunden pro Wetterseite", liveWpLabel), lp(8))
        weatherCard.addView(liveWp, lp(0))
        weatherCard.addView(lab("Wetter abrufen alle", liveRfLabel), lp(4))
        weatherCard.addView(liveRf, lp(0))
        weatherCard.addView(row(button("Wetter jetzt abrufen") {
            liveMsg("Wird abgerufen …", false)
            io.execute { api("POST", "/api/live/refresh"); ui.postDelayed({ loadLive() }, 4000) }
        }), lp(8))

        val clockCard = card(label("Uhr", 16f, textCol, true))
        clockCard.addView(label("Die Uhr wechselt zwischen diesen Seiten:", 12f, dim), lp(4))
        clockCard.addView(livePagesBox, lp(2))
        clockCard.addView(lab("Sekunden pro Uhrseite", liveCpLabel), lp(8))
        clockCard.addView(liveCp, lp(0))
        clockCard.addView(label("Übergang zwischen den Seiten", 12f, dim), lp(8))
        clockCard.addView(liveFxBox, lp(2))

        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(4), 0, dp(24))
            addView(weatherCard)
            addView(clockCard)
        }
        val back = TextView(this).apply {
            text = "‹"
            textSize = 34f
            setTextColor(textCol)
            gravity = Gravity.CENTER
            setPadding(dp(4), 0, dp(14), dp(4))
            contentDescription = "Zurück"
            isClickable = true
            setOnClickListener { showLive(false) }
        }
        val top = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(back, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(label("Uhr und Wetter", 20f, textCol, true), LinearLayout.LayoutParams(WRAP, WRAP))
        }
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            visibility = View.GONE
            isClickable = true
            addView(top, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(ScrollView(this@MainActivity).apply {
                isVerticalScrollBarEnabled = false
                addView(body, FrameLayout.LayoutParams(MATCH, WRAP))
            }, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }
    }


    // ---------------------------------------------------------------- Timer, Wecker und Sanduhr (Zustand und Einstellungen auf dem CubePi75)

    private fun pad2(n: Int): String = if (n < 10) "0$n" else n.toString()

    private fun fmtT(sec: Double): String {
        val s = Math.max(0, Math.ceil(sec - 1e-9).toInt())
        val h = s / 3600
        val m = (s / 60) % 60
        val ss = s % 60
        return if (h > 0) "$h:${pad2(m)}:${pad2(ss)}" else "${pad2(m)}:${pad2(ss)}"
    }

    private fun showAlarm(on: Boolean) {
        alarmView.visibility = if (on) View.VISIBLE else View.GONE
        if (on) { alSig = ""; loadAlarm(false) }
    }

    // Abfrage: alle 3 s auf der Startseite (Klingeln anzeigen), jede Sekunde auf der Timer-Seite
    private val alarmPoll = object : Runnable {
        override fun run() {
            if (host != null && !alTouch) loadAlarm(true)
            if (host != null && padCard.visibility == View.VISIBLE) loadPadBluetooth()
            ui.postDelayed(this, if (alarmView.visibility == View.VISIBLE) 1000L else 3000L)
        }
    }

    private fun alMsg(t: String, bad: Boolean) {
        alStatus.text = t
        alStatus.setTextColor(if (bad) warn else dim)
    }

    private fun loadAlarm(silent: Boolean) {
        if (host == null || alBusy) return
        alBusy = true
        io.execute {
            val r = api("GET", "/api/alarm")
            val js = r.first
            ui.post {
                alBusy = false
                if (js != null) applyAlarm(js)
                else if (!silent) alMsg(r.second ?: "Fehler", true)
            }
        }
    }

    private fun alarmApi(path: String) {
        io.execute {
            val r = api("POST", path)
            val js = r.first
            ui.post {
                if (js != null) { alMsg("", false); applyAlarm(js) } else alMsg(r.second ?: "Fehler", true)
            }
        }
    }

    private fun applyAlarm(js: JSONObject) {
        val t = js.optJSONObject("timer") ?: return
        val r = js.optJSONObject("ring") ?: return
        val arr = js.optJSONArray("alarms") ?: return
        val sand = js.optJSONObject("sand")
        alJson = js
        alarmCard.visibility = View.VISIBLE
        padCard.visibility = View.VISIBLE
        if (r.optBoolean("on")) {
            ringBar.visibility = View.VISIBLE
            ringText.text = if (r.optInt("kind") == 1) "Timer abgelaufen" else "Wecker ${pad2(r.optInt("h"))}:${pad2(r.optInt("m"))}"
        } else ringBar.visibility = View.GONE
        val active = t.optBoolean("active")
        val running = t.optBoolean("running")
        val snooze = js.optDouble("snooze", 0.0)
        val stat = when {
            active -> (if (running) "läuft " else "pausiert ") + fmtT(t.optDouble("left"))
            snooze > 0 -> "Schlummern: noch " + fmtT(snooze)
            else -> "kein Timer"
        }
        alTimerStat.text = stat
        var onCount = 0
        for (i in 0 until arr.length()) if (arr.getJSONObject(i).optInt("on") != 0) onCount++
        alarmSummary.text = (if (active) "Timer " + stat else "Kein Timer") + " · " + (if (onCount == 0) "kein Wecker aktiv" else "$onCount Wecker aktiv")
        alCtlRow.visibility = if (active) View.VISIBLE else View.GONE
        alPauseBtn.text = if (running) "Pause" else "Weiter"
        // Wecker und Sanduhr nur neu aufbauen, wenn sich etwas geändert hat (sonst gehen Fingertipps verloren)
        val plans = js.optJSONArray("plans")
        alPlanStat.text = if (js.optBoolean("blank")) "Der Würfel ist gerade durch den Zeitplan dunkel." else ""
        val sig = arr.toString() + (plans?.toString() ?: "") + (sand?.toString() ?: "")
        if (sig != alSig && !alTouch) {
            alSig = sig
            buildAlarmList(arr)
            if (plans != null) { buildPlanList(plans); buildNight(plans) }
            buildSandBox(sand)
        }
    }

    private fun buildAlarmList(arr: JSONArray) {
        alListBox.removeAllViews()
        val dayNames = listOf("Mo", "Di", "Mi", "Do", "Fr", "Sa", "So")
        var used = 0
        for (k in 0 until arr.length()) {
            val a = arr.getJSONObject(k)
            val i = a.optInt("i")
            val on = a.optInt("on") != 0
            val h = a.optInt("h")
            val m = a.optInt("m")
            val days = a.optInt("days")
            if (!(on || h != 7 || m != 0 || days != 0)) continue
            used++
            val box = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                background = rounded(Color.rgb(30, 32, 46), 12)
                setPadding(dp(8), dp(8), dp(8), dp(8))
            }
            val toggle = chip(if (on) "An" else "Aus", on) { alarmApi("/api/alarm/set?i=$i&on=${if (on) 0 else 1}") }
            val timeBtn = button("${pad2(h)}:${pad2(m)}") {
                TimePickerDialog(this, { _, hh, mm -> alarmApi("/api/alarm/set?i=$i&h=$hh&m=$mm") }, h, m, true).show()
            }.apply { textSize = 20f }
            val del = button("Löschen") { alarmApi("/api/alarm/clear?i=$i") }.apply { setTextColor(warn) }
            box.addView(row(toggle, timeBtn, del), LinearLayout.LayoutParams(MATCH, WRAP))
            val dayViews = ArrayList<View>()
            for (d in 0 until 7) {
                val sel = (days and (1 shl d)) != 0
                dayViews.add(chip(dayNames[d], sel) { alarmApi("/api/alarm/set?i=$i&days=${days xor (1 shl d)}") }.apply { setPadding(dp(2), dp(8), dp(2), dp(8)) })
            }
            box.addView(row(*dayViews.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
            box.addView(label(if (days != 0) "wiederholt an den markierten Tagen" else "einmalig (schaltet sich danach aus)", 12f, dim),
                LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
            alListBox.addView(box, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        }
        if (used == 0) alListBox.addView(label("Noch kein Wecker gestellt.", 13f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
    }

    private fun rot1(d: Int): Int = if (d == 0) 0 else (((d shl 1) and 127) or ((d shr 6) and 1))

    // Nachtruhe = Regel 6 (aus) und Regel 7 (an, mit Helligkeit und Animation am Morgen)
    private fun buildNight(arr: JSONArray) {
        var a: JSONObject? = null
        var b: JSONObject? = null
        for (k in 0 until arr.length()) {
            val p = arr.getJSONObject(k)
            if (p.optInt("i") == 6) a = p
            if (p.optInt("i") == 7) b = p
        }
        var used = false
        var on = false
        var h1 = 22; var m1 = 0; var h2 = 6; var m2 = 30; var days = 0; var bright = 0; var anim = ""
        if (a != null && b != null && (a.optInt("on") != 0 || b.optInt("on") != 0 || a.optInt("off") != 0 || a.optInt("h") != 22 || b.optInt("h") != 22 || b.optString("anim").isNotEmpty() || b.optInt("bright") != 0)) {
            used = true
            on = a.optInt("on") != 0 && b.optInt("on") != 0
            h1 = a.optInt("h"); m1 = a.optInt("m"); h2 = b.optInt("h"); m2 = b.optInt("m")
            days = a.optInt("days"); bright = b.optInt("bright"); anim = b.optString("anim")
        }
        fun save(o: Boolean, nh1: Int, nm1: Int, nh2: Int, nm2: Int, nd: Int, nb: Int, na: String) {
            val onv = if (o) 1 else 0
            alarmApi("/api/plan/set?i=6&on=$onv&h=$nh1&m=$nm1&days=$nd&mode=off")
            alarmApi("/api/plan/set?i=7&on=$onv&h=$nh2&m=$nm2&days=${rot1(nd)}&mode=on&bright=$nb&anim=" + URLEncoder.encode(na, "UTF-8"))
        }
        alNightBox.removeAllViews()
        val sentence = if (on) "Der Würfel ist von ${pad2(h1)}:${pad2(m1)} bis ${pad2(h2)}:${pad2(m2)} aus" + (if (days != 0) " (nur an den markierten Abenden)." else ".")
            else "Der Würfel läuft rund um die Uhr. Schalte die Nachtruhe ein, damit er nachts dunkel ist."
        alNightBox.addView(label(sentence, 15f, textCol), LinearLayout.LayoutParams(MATCH, WRAP))
        alNightBox.addView(chip(if (on) "Nachtruhe ist an" else "Nachtruhe ist aus", on) { save(!on, h1, m1, h2, m2, days, bright, anim) },
            LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        alNightBox.addView(label("Würfel ausschalten um", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(10) })
        alNightBox.addView(button("${pad2(h1)}:${pad2(m1)}") {
            TimePickerDialog(this, { _, hh, mm -> save(true, hh, mm, h2, m2, days, bright, anim) }, h1, m1, true).show()
        }.apply { textSize = 20f }, LinearLayout.LayoutParams(MATCH, WRAP))
        alNightBox.addView(label("Würfel wieder einschalten um", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(10) })
        alNightBox.addView(button("${pad2(h2)}:${pad2(m2)}") {
            TimePickerDialog(this, { _, hh, mm -> save(true, h1, m1, hh, mm, days, bright, anim) }, h2, m2, true).show()
        }.apply { textSize = 20f }, LinearLayout.LayoutParams(MATCH, WRAP))
        alNightBox.addView(label("An diesen Abenden (nichts gewählt = jeden Abend)", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(10) })
        val dayNames = listOf("Mo", "Di", "Mi", "Do", "Fr", "Sa", "So")
        val dayViews = ArrayList<View>()
        for (d in 0 until 7) {
            val sel = (days and (1 shl d)) != 0
            dayViews.add(chip(dayNames[d], sel) { save(true, h1, m1, h2, m2, days xor (1 shl d), bright, anim) }.apply { setPadding(dp(2), dp(8), dp(2), dp(8)) })
        }
        alNightBox.addView(row(*dayViews.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
        alNightBox.addView(label("Morgens beim Einschalten", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(10) })
        val brBtn = button(if (bright > 0) "Helligkeit $bright %" else "Helligkeit unverändert") {
            val opts = listOf(0 to "unverändert", 10 to "10 %", 25 to "25 %", 50 to "50 %", 75 to "75 %", 100 to "100 %")
            AlertDialog.Builder(this).setTitle("Helligkeit")
                .setItems(opts.map { it.second }.toTypedArray()) { _, which -> save(on || used, h1, m1, h2, m2, days, opts[which].first, anim) }.show()
        }
        val title = if (anim.isEmpty()) "Animation unverändert" else (entries.firstOrNull { it.raw == anim }?.title ?: anim)
        val anBtn = button(title) {
            val list = entries.filter { !it.hidden }
            val labels = ArrayList<String>()
            labels.add("unverändert")
            for (e in list) labels.add(e.title)
            AlertDialog.Builder(this).setTitle("Animation")
                .setItems(labels.toTypedArray()) { _, which ->
                    val raw = if (which == 0) "" else list[which - 1].raw
                    save(on || used, h1, m1, h2, m2, days, bright, raw)
                }.show()
        }
        alNightBox.addView(row(brBtn, anBtn), LinearLayout.LayoutParams(MATCH, WRAP))
    }

    private fun planUsed(p: JSONObject): Boolean =
        p.optInt("on") != 0 || p.optInt("h") != 22 || p.optInt("m") != 0 || p.optInt("days") != 0 || p.optInt("off") != 0 || p.optInt("bright") != 0 || p.optString("anim").isNotEmpty()

    private fun buildPlanList(arr: JSONArray) {
        alPlanBox.removeAllViews()
        val dayNames = listOf("Mo", "Di", "Mi", "Do", "Fr", "Sa", "So")
        var used = 0
        for (k in 0 until arr.length()) {
            val p = arr.getJSONObject(k)
            if (p.optInt("i") >= 6 || !planUsed(p)) continue
            used++
            val i = p.optInt("i")
            val on = p.optInt("on") != 0
            val h = p.optInt("h")
            val m = p.optInt("m")
            val days = p.optInt("days")
            val off = p.optInt("off") != 0
            val bright = p.optInt("bright")
            val anim = p.optString("anim")
            val box = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                background = rounded(Color.rgb(30, 32, 46), 12)
                setPadding(dp(8), dp(8), dp(8), dp(8))
            }
            val toggle = chip(if (on) "An" else "Aus", on) { alarmApi("/api/plan/set?i=$i&on=${if (on) 0 else 1}") }
            val timeBtn = button("${pad2(h)}:${pad2(m)}") {
                TimePickerDialog(this, { _, hh, mm -> alarmApi("/api/plan/set?i=$i&h=$hh&m=$mm") }, h, m, true).show()
            }.apply { textSize = 20f }
            val del = button("Löschen") { alarmApi("/api/plan/clear?i=$i") }.apply { setTextColor(warn) }
            box.addView(row(toggle, timeBtn, del), LinearLayout.LayoutParams(MATCH, WRAP))
            val dayViews = ArrayList<View>()
            for (d in 0 until 7) {
                val sel = (days and (1 shl d)) != 0
                dayViews.add(chip(dayNames[d], sel) { alarmApi("/api/plan/set?i=$i&days=${days xor (1 shl d)}") }.apply { setPadding(dp(2), dp(8), dp(2), dp(8)) })
            }
            box.addView(row(*dayViews.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
            box.addView(label(if (days != 0) "an den markierten Tagen" else "jeden Tag", 12f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(4) })
            box.addView(row(
                chip("Würfel aus", off) { alarmApi("/api/plan/set?i=$i&mode=off") },
                chip("Würfel an", !off) { alarmApi("/api/plan/set?i=$i&mode=on") }
            ), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
            if (!off) {
                val brBtn = button(if (bright > 0) "Helligkeit $bright %" else "Helligkeit unverändert") {
                    val opts = listOf(0 to "unverändert", 10 to "10 %", 25 to "25 %", 50 to "50 %", 75 to "75 %", 100 to "100 %")
                    AlertDialog.Builder(this).setTitle("Helligkeit")
                        .setItems(opts.map { it.second }.toTypedArray()) { _, which -> alarmApi("/api/plan/set?i=$i&bright=${opts[which].first}") }.show()
                }
                val title = if (anim.isEmpty()) "Animation unverändert" else (entries.firstOrNull { it.raw == anim }?.title ?: anim)
                val anBtn = button(title) {
                    val list = entries.filter { !it.hidden }
                    val labels = ArrayList<String>()
                    labels.add("unverändert")
                    for (e in list) labels.add(e.title)
                    AlertDialog.Builder(this).setTitle("Animation")
                        .setItems(labels.toTypedArray()) { _, which ->
                            val raw = if (which == 0) "" else list[which - 1].raw
                            alarmApi("/api/plan/set?i=$i&anim=" + URLEncoder.encode(raw, "UTF-8"))
                        }.show()
                }
                box.addView(row(brBtn, anBtn), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
            }
            alPlanBox.addView(box, LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(8) })
        }
        if (used == 0) alPlanBox.addView(label("Noch keine Regel. Beispiel: 22:00 Würfel aus, 06:30 Würfel an mit Digitaluhr.", 13f, dim), LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(6) })
    }

    private fun buildSandBox(sand: JSONObject?) {
        alSandBox.removeAllViews()
        val mode = sand?.optInt("mode", 0) ?: 0
        val modes = listOf(0 to "Bunt", 1 to "Schichten", 2 to "Einfarbig")
        val views = ArrayList<View>()
        for ((v, t) in modes) views.add(chip(t, mode == v) { alarmApi("/api/sand/set?mode=$v") })
        alSandBox.addView(row(*views.toTypedArray()), LinearLayout.LayoutParams(MATCH, WRAP))
        val dur = (sand?.optInt("dur", 60) ?: 60).coerceIn(5, 600)
        alSandDur.progress = (dur / 5 - 1).coerceIn(0, 118)
        alSandLabel.text = "${(alSandDur.progress + 1) * 5} s"
    }

    private fun alDuration(): Int = (alMin.text.toString().toIntOrNull() ?: 0).coerceAtLeast(0) * 60 + (alSec.text.toString().toIntOrNull() ?: 0).coerceAtLeast(0)

    private fun alStart(view: String) {
        val s = alDuration()
        if (s < 1) { alMsg("Bitte eine Dauer eingeben oder oben antippen.", true); return }
        alarmApi("/api/timer/start?s=$s&view=$view")
    }

    private fun buildAlarm(): View {
        alStatus = label("", 13f, dim)
        alTimerStat = label("", 13f, dim).apply { gravity = Gravity.END }
        fun numField(h: String) = EditText(this).apply {
            hint = h
            setHintTextColor(dim)
            setTextColor(textCol)
            textSize = 16f
            inputType = InputType.TYPE_CLASS_NUMBER
            filters = arrayOf(InputFilter.LengthFilter(4))
            setSingleLine(true)
            background = rounded(Color.rgb(36, 38, 54), 10)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        alMin = numField("Minuten")
        alSec = numField("Sekunden")
        alPauseBtn = button("Pause") {
            val running = alJson?.optJSONObject("timer")?.optBoolean("running") ?: false
            alarmApi(if (running) "/api/timer/pause" else "/api/timer/resume")
        }
        alCtlRow = row(alPauseBtn, button("+1 min") { alarmApi("/api/timer/add?s=60") }, button("Stopp") { alarmApi("/api/timer/stop") }.apply { setTextColor(warn) })
        alCtlRow.visibility = View.GONE
        alListBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        alSandBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        alPlanBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        alNightBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        alPlanStat = label("", 13f, dim)
        alSandLabel = label("", 13f, dim).apply { gravity = Gravity.END }
        alSandDur = SeekBar(this).apply {
            max = 118
            progressTintList = ColorStateList.valueOf(accent)
            thumbTintList = ColorStateList.valueOf(accent)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) { alSandLabel.text = "${(p + 1) * 5} s" }
                override fun onStartTrackingTouch(sb: SeekBar?) { alTouch = true }
                override fun onStopTrackingTouch(sb: SeekBar?) {
                    alTouch = false
                    alarmApi("/api/sand/set?dur=${(progress + 1) * 5}")
                }
            })
        }
        fun lp(top: Int) = LinearLayout.LayoutParams(MATCH, WRAP).apply { topMargin = dp(top) }

        val presets = listOf(60 to "1 min", 180 to "3 min", 300 to "5 min", 600 to "10 min", 900 to "15 min", 1800 to "30 min", 3600 to "1 h")
        val timerCard = card(label("Timer", 16f, textCol, true))
        timerCard.addView(alTimerStat, lp(2))
        var pi = 0
        while (pi < presets.size) {
            val views = ArrayList<View>()
            for (k in pi until minOf(pi + 4, presets.size)) views.add(chip(presets[k].second, false) { alarmApi("/api/timer/start?s=${presets[k].first}&view=sanduhr") })
            timerCard.addView(row(*views.toTypedArray()), lp(4))
            pi += 4
        }
        timerCard.addView(row(alMin, alSec), lp(8))
        timerCard.addView(row(
            button("Start als Sanduhr") { alStart("sanduhr") }.apply { background = rounded(accent, 12) },
            button("Start als Zahl") { alStart("zahl") }
        ), lp(6))
        timerCard.addView(alCtlRow, lp(6))
        timerCard.addView(alStatus, lp(4))

        val weckerCard = card(label("Wecker", 16f, textCol, true))
        weckerCard.addView(label("Klingelt, bis du quittierst (höchstens 5 Minuten). Ohne Wochentage klingelt er einmal.", 12f, dim), lp(4))
        weckerCard.addView(alListBox, lp(0))
        weckerCard.addView(row(button("Wecker hinzufügen") {
            val arr = alJson?.optJSONArray("alarms")
            var free = -1
            if (arr != null) for (k in 0 until arr.length()) {
                val a = arr.getJSONObject(k)
                if (free < 0 && !(a.optInt("on") != 0 || a.optInt("h") != 7 || a.optInt("m") != 0 || a.optInt("days") != 0)) free = a.optInt("i")
            }
            if (free < 0) alMsg("Alle 8 Wecker sind belegt.", true)
            else alarmApi("/api/alarm/set?i=$free&on=1&h=7&m=0&days=31")
        }), lp(8))

        val nightCard = card(label("Nachtruhe", 16f, textCol, true))
        nightCard.addView(alNightBox, lp(4))

        val planCard = card(label("Weitere Zeitregeln", 16f, textCol, true))
        planCard.addView(label("Für Sonderfälle (bis zu 6 Regeln). Ab der Uhrzeit (an den gewählten Tagen) macht der Würfel, was die Regel sagt: dunkel werden, oder anschalten mit Helligkeit und Animation. Die zuletzt begonnene Regel gilt, auch nach einem Neustart. Eine Bedienung per App schaltet ihn sofort wieder an.", 12f, dim), lp(4))
        planCard.addView(alPlanStat, lp(4))
        planCard.addView(alPlanBox, lp(0))
        planCard.addView(row(button("Regel hinzufügen") {
            val arr = alJson?.optJSONArray("plans")
            var free = -1
            if (arr != null) for (k in 0 until arr.length()) {
                val pl = arr.getJSONObject(k)
                if (free < 0 && pl.optInt("i") < 6 && !planUsed(pl)) free = pl.optInt("i")
            }
            if (free < 0) alMsg("Alle 6 Regeln sind belegt.", true)
            else alarmApi("/api/plan/set?i=$free&on=1&h=22&m=0&days=0&mode=off")
        }), lp(8))

        val sandCard = card(label("Sanduhr", 16f, textCol, true))
        sandCard.addView(label("So sieht der Sand aus. Läuft ein Timer als Sanduhr, rieselt er genau so lange.", 12f, dim), lp(4))
        sandCard.addView(alSandBox, lp(6))
        sandCard.addView(row(label("Dauer der Vorführung (ohne Timer)", 12f, dim), alSandLabel), lp(8))
        sandCard.addView(alSandDur, lp(0))

        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(4), 0, dp(24))
            addView(timerCard)
            addView(weckerCard)
            addView(nightCard)
            addView(planCard)
            addView(sandCard)
        }
        val back = TextView(this).apply {
            text = "‹"
            textSize = 34f
            setTextColor(textCol)
            gravity = Gravity.CENTER
            setPadding(dp(4), 0, dp(14), dp(4))
            contentDescription = "Zurück"
            isClickable = true
            setOnClickListener { showAlarm(false) }
        }
        val top = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(back, LinearLayout.LayoutParams(WRAP, WRAP))
            addView(label("Timer, Wecker, Nachtruhe", 20f, textCol, true), LinearLayout.LayoutParams(WRAP, WRAP))
        }
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(14), dp(10), dp(14), 0)
            visibility = View.GONE
            isClickable = true
            addView(top, LinearLayout.LayoutParams(MATCH, WRAP).apply { bottomMargin = dp(6) })
            addView(ScrollView(this@MainActivity).apply {
                isVerticalScrollBarEnabled = false
                addView(body, FrameLayout.LayoutParams(MATCH, WRAP))
            }, LinearLayout.LayoutParams(MATCH, 0, 1f))
        }
    }

    // ---------------------------------------------------------------- Zustand

    private fun loadList() {
        val h = host ?: return
        io.execute {
            val s = httpGet(h, "/api/list", 3000)
            if (s != null) {
                try {
                    val arr = JSONArray(s)
                    val n = ArrayList<String>()
                    for (i in 0 until arr.length()) n.add(arr.getString(i))
                    ui.post {
                        names.clear()
                        names.addAll(n)
                        onListLoaded()
                    }
                    // lid steht im Zustand; beim nächsten Abfragen wird sie übernommen
                    val st = probe(h, 1500)
                    if (st != null) ui.post { listId = st.optInt("lid", 0) }
                } catch (_: Exception) {
                }
            }
        }
    }

    private fun applyState(js: JSONObject) {
        guard = true
        try {
            curAnim = js.optInt("anim", -1)
            val cur = entries.getOrNull(curAnim)
            val name = cur?.title ?: names.getOrNull(curAnim) ?: "Nr. $curAnim"
            val fps = js.optDouble("fps", 0.0)
            val sb = StringBuilder("Verbunden: ${host}")
            if (fps > 0) sb.append("  ·  ${"%.0f".format(fps)} Bilder/s")
            sb.append("\nLäuft: $name")
            val st = js.optString("status", "")
            if (st.isNotEmpty() && st != "null") sb.append("\n$st")
            statusText.text = sb.toString()
            val ver = js.optString("ver", "")
            cubeVer = ver
            renderUpdates()
            if (this::fwInfo.isInitialized) fwInfo.text = if (ver.isEmpty()) "Firmware-Version: unbekannt (ältere Pi-Software ohne Update-Funktion)" else "Firmware auf CubePi75: Version $ver"
            nowName.text = if (curAnim >= 0) name else "–"
            nowSub.text = (cur?.cat ?: "") + (if (fps > 0) (if (cur != null) "  ·  " else "") + "${"%.0f".format(fps)} Bilder/s" else "")
            if (!seekTouching) seek.progress = js.optInt("bright", 255)
            autoSeconds = js.optInt("auto", 0)
            for ((sec, b) in autoButtons) {
                styleChip(b, sec == autoSeconds)
            }
            val imu = js.optInt("imu", -1)
            when (imu) {
                -1 -> { imuSwitch.visibility = View.GONE; imuInfo.text = "Kein Lagesensor aktiviert (pi_cube ohne --imu)." }
                2 -> { imuSwitch.visibility = View.GONE; imuInfo.text = "Lagesensor nicht gefunden." }
                else -> {
                    imuSwitch.visibility = View.VISIBLE
                    imuSwitch.isChecked = imu == 1 || imu == 3
                    imuInfo.text = if (imu == 3) "An, liefert aber keine Werte." else if (imu == 1) "An: Kippen und Schütteln wirken." else "Aus: CubePi75 steht in Ruhelage."
                }
            }
            serverAudio = js.optInt("au", -1)
            if (js.has("img") && js.optString("img", "") != imgCur && !uploading) loadImgs()
            if (curAnim != lastRendered) renderGrid()   // aktive Kachel hervorheben
        } finally {
            guard = false
        }
    }

    private var serverAudio = -1

    private fun updateMusicInfo() {
        guard = true
        try {
            val running = AudioService.running
            if (musicSwitch.isChecked != running && !musicStarting) musicSwitch.isChecked = running
            val err = AudioService.error
            musicInfo.text = when {
                err != null -> "Fehler: $err"
                serverAudio == -1 -> "CubePi75 nimmt keinen Ton an (pi_cube ohne --audio-udp 9876)."
                running -> "Sendet: ${AudioService.packets} Pakete – Pegel ${AudioService.peak * 100 / 32767} %" + (if (AudioService.silentPackets > 150) " – NUR STILLE (Quelle erlaubt keinen Mitschnitt?)" else "") + when (serverAudio) { 2 -> " – CubePi75 empfängt Ton" ; 1 -> " – CubePi75 wartet auf Ton"; else -> " – Empfang an CubePi75 aus" }
                else -> "Aus. Der Ton vom Handy geht an CubePi75. Nicht jede App erlaubt den Mitschnitt: YouTube und Instagram gehen, Spotify liefert nur Stille. Dann das Mikrofon wählen."
            }
            // Kurzfassung auf der Hauptseite: Pegelbalken und nur eine Meldung, wenn etwas nicht stimmt
            levelBar.visibility = if (running) View.VISIBLE else View.GONE
            levelBar.progress = AudioService.peak * 100 / 32767
            musicHint.text = when {
                err != null -> "Fehler: $err"
                serverAudio == -1 -> "CubePi75 nimmt keinen Ton an."
                running && AudioService.silentPackets > 150 ->
                    if (micBox.isChecked) "Nur Stille: Das Mikrofon liefert nichts. Berechtigung prüfen."
                    else "Nur Stille: Diese App erlaubt keinen Mitschnitt. In den Einstellungen das Mikrofon wählen."
                else -> ""
            }
            musicHint.visibility = if (musicHint.text.isEmpty()) View.GONE else View.VISIBLE
        } finally {
            guard = false
        }
    }

    private fun set(query: String) {
        val h = host ?: run { Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show(); return }
        io.execute {
            val s = httpGet(h, "/api/set?$query", 2500)
            if (s != null) {
                try {
                    val js = JSONObject(s)
                    ui.post { applyState(js) }
                } catch (_: Exception) {
                }
            } else {
                ui.post { statusText.text = "$h antwortet nicht." }
            }
        }
    }

    // ---------------------------------------------------------------- Musik

    private var musicStarting = false

    private fun startMusic() {
        if (host == null) {
            Toast.makeText(this, "CubePi75 nicht verbunden", Toast.LENGTH_SHORT).show()
            musicSwitch.isChecked = false
            return
        }
        musicStarting = true
        val need = ArrayList<String>()
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) need.add(Manifest.permission.RECORD_AUDIO)
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) need.add(Manifest.permission.POST_NOTIFICATIONS)
        if (need.isNotEmpty()) {
            requestPermissions(need.toTypedArray(), 11)
        } else {
            proceedMusic()
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 14) {
            if (hasLocPerm()) { wlanPermDenied = false; wlanPhoneScan(true) }
            else { wlanPermDenied = true; Toast.makeText(this, "Ohne Standort-Erlaubnis sucht CubePi75 selbst (Hotspot kurz aus).", Toast.LENGTH_LONG).show() }
            return
        }
        if (requestCode != 11) return
        val micOk = checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
        if (micOk) {
            proceedMusic()
        } else {
            Toast.makeText(this, "Ohne Mikrofon-Berechtigung kann Android keinen Ton abgreifen.", Toast.LENGTH_LONG).show()
            musicStarting = false
            guard = true; musicSwitch.isChecked = false; guard = false
        }
    }

    private fun proceedMusic() {
        if (micBox.isChecked) {
            launchService(null, 0)
        } else {
            val mpm = getSystemService(Context.MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
            @Suppress("DEPRECATION")
            startActivityForResult(mpm.createScreenCaptureIntent(), 12)
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == 15) {
            val u = if (resultCode == RESULT_OK) data?.data else null
            if (u != null) confirmFirmware(u)
            return
        }
        if (requestCode == 13) {
            if (resultCode == RESULT_OK && data != null) {
                val list = ArrayList<Uri>()
                val cd = data.clipData
                if (cd != null) {
                    for (k in 0 until cd.itemCount) list.add(cd.getItemAt(k).uri)
                } else {
                    data.data?.let { list.add(it) }
                }
                if (list.isNotEmpty()) uploadUris(list)
            }
            return
        }
        if (requestCode != 12) return
        if (resultCode == RESULT_OK && data != null) {
            launchService(data, resultCode)
        } else {
            musicStarting = false
            guard = true; musicSwitch.isChecked = false; guard = false
        }
    }

    private fun launchService(data: Intent?, code: Int) {
        val h = host ?: return
        val i = Intent(this, AudioService::class.java)
            .putExtra(AudioService.EXTRA_HOST, h)
            .putExtra(AudioService.EXTRA_PORT, 9876)
            .putExtra(AudioService.EXTRA_MIC, micBox.isChecked)
        if (data != null) {
            i.putExtra(AudioService.EXTRA_CODE, code)
            i.putExtra(AudioService.EXTRA_DATA, data)
        }
        AudioService.error = null
        startForegroundService(i)
        set("audio=1")   // Tonempfang am Würfel einschalten
        ui.postDelayed({ musicStarting = false }, 1500)
    }

    private fun stopMusic() {
        startService(Intent(this, AudioService::class.java).setAction(AudioService.ACTION_STOP))
        musicStarting = false
    }

    override fun onDestroy() {
        ui.removeCallbacks(pollTask)
        polling = false
        super.onDestroy()
    }
}
