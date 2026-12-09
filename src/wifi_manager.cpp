#include "wifi_manager.h"
#include "settings.h"
#include "imu.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <lvgl.h>

// ── Module state ──────────────────────────────────────────────────────────────
static WifiState     _state  = WS_AP_MODE;
static WebServer     _server(80);
static Preferences   _prefs;
static ColorCallback _colorCb = nullptr;

static String  _ssid, _pass;
static uint8_t _cr, _cg, _cb;   // current LED color (mirrors g_settings.led_r/g/b)

// Latest IMU sample (updated by wifi_manager_set_imu)
static float _ax=0,_ay=0,_az=0,_gx=0,_gy=0,_gz=0;
static float _roll=0,_pitch=0,_yaw=0;
static float _qw=1,_qx=0,_qy=0,_qz=0;
static bool  _shock = false;
static uint32_t _shock_latch_until = 0;

// ── HTML helpers ──────────────────────────────────────────────────────────────

static const char HTML_SETUP[] = R"html(
<!DOCTYPE html><html><head><meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>TDK Vibe Setup</title><style>
*{box-sizing:border-box}
body{font-family:sans-serif;background:#0d0d1a;color:#eee;display:flex;
  justify-content:center;align-items:center;min-height:100vh;margin:0}
.card{background:#16213e;padding:2em;border-radius:12px;width:320px}
h2{margin-top:0;color:#e94560}
label{display:block;margin:10px 0 3px;font-size:.9em;color:#aaa}
input{width:100%;padding:9px;background:#0f3460;color:#eee;
  border:1px solid #444;border-radius:6px;font-size:1em}
.btn{margin-top:1.2em;width:100%;padding:11px;background:#e94560;color:#fff;
  border:none;border-radius:6px;font-size:1em;cursor:pointer}
.hint{margin-top:1em;font-size:.8em;color:#555;text-align:center}
</style></head><body><div class="card">
<h2>TDK Vibe — WiFi Setup</h2>
<form method="POST" action="/save">
  <label>Network SSID</label>
  <input type="text" name="ssid" required autocomplete="off" placeholder="Your WiFi name">
  <label>Password</label>
  <input type="password" name="pass" autocomplete="off" placeholder="Leave blank if open">
  <button class="btn" type="submit">Connect &amp; Save</button>
</form>
<p class="hint">AP: )html" WIFI_AP_SSID R"html( (open)</p>
</div></body></html>
)html";

// ── Control page (STA mode, dynamic) ─────────────────────────────────────────
static String buildControlPage() {
    char hex_led[8], hex_bg[8], sthr_str[8];
    snprintf(hex_led,  sizeof(hex_led),  "#%02x%02x%02x", g_settings.led_r, g_settings.led_g, g_settings.led_b);
    snprintf(hex_bg,   sizeof(hex_bg),   "#%02x%02x%02x", g_settings.bg_r,  g_settings.bg_g,  g_settings.bg_b);
    snprintf(sthr_str, sizeof(sthr_str), "%.1f", g_settings.shock_threshold);
    String ip = WiFi.localIP().toString();

    // --- Static header, CSS and JS ----------------------------------------
    String page = R"html(<!DOCTYPE html><html><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TDK Vibe</title><style>
:root{--bg:#0a0a0f;--surface:#111118;--surface2:#1a1a24;--border:#2a2a3a;
  --accent:#7c6af7;--accent2:#4ecdc4;--danger:#ff4757;--text:#e8e8f0;
  --text2:#9090a8;--text3:#5a5a72}
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:'Segoe UI',system-ui,sans-serif;background:var(--bg);color:var(--text);
  display:flex;flex-direction:column;align-items:center;padding:1.2em;gap:1em;min-height:100vh}
.card{background:var(--surface);border:1px solid var(--border);padding:1.4em;
  border-radius:16px;width:100%;max-width:420px;box-shadow:0 4px 24px rgba(0,0,0,.4)}
h3{font-size:.8em;font-weight:600;text-transform:uppercase;letter-spacing:.1em;
  color:var(--accent);margin-bottom:1em;padding-bottom:.5em;border-bottom:1px solid var(--border)}
label{display:block;margin:10px 0 3px;font-size:.82em;color:var(--text2)}
input[type=text],input[type=password],input[type=number]{
  width:100%;padding:8px 10px;background:var(--surface2);color:var(--text);
  border:1px solid var(--border);border-radius:8px;font-size:.9em;outline:none}
input[type=text]:focus,input[type=password]:focus,input[type=number]:focus{
  border-color:var(--accent)}
input[type=color]{width:100%;height:40px;border:1px solid var(--border);
  border-radius:8px;cursor:pointer;background:var(--surface2);padding:2px}
input[type=range]{width:78%;vertical-align:middle;accent-color:var(--accent)}
.row{display:flex;align-items:center;gap:.6em}
.row span{color:var(--text2);min-width:2.5em;text-align:right;font-size:.85em;font-family:monospace}
.btn{margin-top:.8em;width:100%;padding:10px;background:var(--accent);color:#fff;
  border:none;border-radius:8px;font-size:.88em;font-weight:500;cursor:pointer;letter-spacing:.03em;
  transition:opacity .15s}
.btn:hover{opacity:.85}
.btn-grey{background:var(--surface2);color:var(--text2);border:1px solid var(--border)}
.btn-sm{margin-top:.5em;padding:6px 14px;width:auto;border-radius:6px;font-size:.8em}
.hint{font-size:.75em;color:var(--text3);margin:.2em 0}
.shock-badge{display:none;background:var(--danger);color:#fff;padding:4px 12px;
  border-radius:6px;font-size:.82em;font-weight:600;letter-spacing:.05em;
  margin:.4em 0;text-transform:uppercase}
.imu-group{margin-top:.6em}
.imu-title{font-size:.75em;color:var(--text3);margin:.3em 0;text-transform:uppercase;letter-spacing:.07em}
.bar-row{display:grid;grid-template-columns:26px 1fr 56px;gap:.5em;align-items:center;margin:.3em 0}
.bar-name{font-size:.75em;color:var(--text2);font-weight:600}
.bar-track{position:relative;height:10px;border-radius:5px;background:var(--surface2);overflow:hidden}
.bar-track::after{content:'';position:absolute;left:50%;top:0;bottom:0;width:1px;
  background:var(--border);opacity:1}
.bar-fill{position:absolute;top:0;bottom:0;border-radius:5px;opacity:.9}
.bar-val{font-size:.75em;color:var(--text2);text-align:right;font-family:monospace}
.scene{width:140px;height:140px;perspective:380px;margin:1em auto}
.cube{width:110px;height:110px;position:relative;transform-style:preserve-3d;
  margin:15px auto}
.face{position:absolute;width:110px;height:110px;
  border:1px solid rgba(255,255,255,.15);
  display:flex;align-items:center;justify-content:center;
  font-size:.72em;font-weight:700;color:rgba(255,255,255,.95);letter-spacing:.06em}
.f-fwd{background:rgba(124,106,247,.7);transform:rotateY(0deg) translateZ(55px)}
.f-bwd{background:rgba(78,205,196,.4);transform:rotateY(180deg) translateZ(55px)}
.f-rgt{background:rgba(255,71,87,.55);transform:rotateY(90deg) translateZ(55px)}
.f-lft{background:rgba(255,71,87,.25);transform:rotateY(-90deg) translateZ(55px)}
.f-top{background:rgba(124,106,247,.35);transform:rotateX(90deg) translateZ(55px)}
.f-bot{background:rgba(78,205,196,.2);transform:rotateX(-90deg) translateZ(55px)}
.rpy{text-align:center;font-family:monospace;font-size:.78em;color:var(--text3);margin-top:.4em;
  letter-spacing:.04em}
.rpy span{color:var(--text2)}
</style></head><body>
<script>
const BAR_COL={x:'#ff5a5a',y:'#5adc5a',z:'#5aa0ff'};
let shockEl,cubeEl;
let latestQ={w:1,x:0,y:0,z:0};
let qRef={w:1,x:0,y:0,z:0};

function quatConj(q){return{w:q.w,x:-q.x,y:-q.y,z:-q.z};}
function quatMul(a,b){return{
  w:a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z,
  x:a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
  y:a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
  z:a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w
};}
function quatToRpy(q){
  const sp=Math.max(-1,Math.min(1,2*(q.w*q.y-q.z*q.x)));
  return{
    roll: Math.atan2(2*(q.w*q.x+q.y*q.z),1-2*(q.x*q.x+q.y*q.y))*57.2958,
    pitch:Math.asin(sp)*57.2958,
    yaw:  Math.atan2(2*(q.w*q.z+q.x*q.y),1-2*(q.y*q.y+q.z*q.z))*57.2958
  };
}

function applyQuat(q){
  const r=quatMul(quatConj(qRef),q);
  const qw=r.w,qx=r.x,qy=r.y,qz=r.z;
  const x2=qx+qx,y2=qy+qy,z2=qz+qz;
  const xx=qx*x2,xy=qx*y2,xz=qx*z2,yy=qy*y2,yz=qy*z2,zz=qz*z2;
  const wx=qw*x2,wy=qw*y2,wz=qw*z2;
  cubeEl.style.transform='matrix3d('+
    (1-yy-zz)+','+(xy+wz)+','+(xz-wy)+',0,'+
    (xy-wz)+','+(1-xx-zz)+','+(yz+wx)+',0,'+
    (xz+wy)+','+(yz-wx)+','+(1-xx-yy)+',0,'+
    '0,0,0,1)';
  const rpy=quatToRpy(r);
  document.getElementById('rv').textContent=rpy.roll.toFixed(1);
  document.getElementById('pv').textContent=rpy.pitch.toFixed(1);
  document.getElementById('yv').textContent=rpy.yaw.toFixed(1);
}

function rafLoop(){
  requestAnimationFrame(rafLoop);
  try{ if(cubeEl) applyQuat(latestQ); }catch(e){}
}

function setSignedBar(id,v,lim,col,dec){
  const fill=document.getElementById(id);
  const txt=document.getElementById(id+'v');
  const n=Math.max(-1,Math.min(1,v/lim));
  if(n>=0){
    fill.style.left='50%';
    fill.style.width=(n*50)+'%';
  }else{
    fill.style.left=(50+n*50)+'%';
    fill.style.width=(-n*50)+'%';
  }
  fill.style.background=col;
  txt.textContent=(v>=0?'+':'')+v.toFixed(dec);
}

window.addEventListener('load',()=>{
  shockEl=document.getElementById('shockbadge');
  cubeEl=document.getElementById('cube');
  requestAnimationFrame(rafLoop);

  // Fast poll: quat only (100ms = 10Hz)
  async function pollQuat(){
    try{
      const r=await fetch('/api/quat');
      const d=await r.json();
      latestQ=d;
    }catch(e){}
  }
  // Slow poll: full IMU bars + shock (500ms = 2Hz)
  async function pollImu(){
    try{
      const r=await fetch('/api/imu');
      const d=await r.json();
      setSignedBar('ax',d.ax||0,2.0,BAR_COL.x,3);
      setSignedBar('ay',d.ay||0,2.0,BAR_COL.y,3);
      setSignedBar('az',d.az||0,2.0,BAR_COL.z,3);
      setSignedBar('gx',d.gx||0,100.0,BAR_COL.x,1);
      setSignedBar('gy',d.gy||0,100.0,BAR_COL.y,1);
      setSignedBar('gz',d.gz||0,100.0,BAR_COL.z,1);
      shockEl.style.display=d.shock?'block':'none';
    }catch(e){}
  }
  pollQuat(); pollImu();
  setInterval(pollQuat,100);
  setInterval(pollImu,500);
});

function resetAhrs(){
  qRef={w:latestQ.w,x:latestQ.x,y:latestQ.y,z:latestQ.z};
}
</script>
)html";

    // Card 1: Live IMU bars
    page += "<div class='card'><h3>Live IMU - ";
    page += ip;
    page += R"html( / tdkvibe.local</h3>
<div id='shockbadge' class='shock-badge'>SHOCK DETECTED</div>
<div class='imu-group'>
  <p class='imu-title'>Accelerometer (g)</p>
  <div class='bar-row'><span class='bar-name'>AX</span><div class='bar-track'><div id='ax' class='bar-fill'></div></div><span id='axv' class='bar-val'>+0.000</span></div>
  <div class='bar-row'><span class='bar-name'>AY</span><div class='bar-track'><div id='ay' class='bar-fill'></div></div><span id='ayv' class='bar-val'>+0.000</span></div>
  <div class='bar-row'><span class='bar-name'>AZ</span><div class='bar-track'><div id='az' class='bar-fill'></div></div><span id='azv' class='bar-val'>+0.000</span></div>
</div>
<div class='imu-group'>
  <p class='imu-title'>Gyroscope (dps)</p>
  <div class='bar-row'><span class='bar-name'>GX</span><div class='bar-track'><div id='gx' class='bar-fill'></div></div><span id='gxv' class='bar-val'>+0.0</span></div>
  <div class='bar-row'><span class='bar-name'>GY</span><div class='bar-track'><div id='gy' class='bar-fill'></div></div><span id='gyv' class='bar-val'>+0.0</span></div>
  <div class='bar-row'><span class='bar-name'>GZ</span><div class='bar-track'><div id='gz' class='bar-fill'></div></div><span id='gzv' class='bar-val'>+0.0</span></div>
</div>
</div>)html";

    // Card 2: 3D Orientation
    page += R"html(<div class='card'><h3>Orientation</h3>
<div class='scene'><div class='cube' id='cube'>
  <div class='face f-fwd'>Y&#8722;</div><div class='face f-bwd'>Y+</div>
  <div class='face f-rgt'>X+</div><div class='face f-lft'>X&#8722;</div>
  <div class='face f-top'>Z+</div><div class='face f-bot'>Z&#8722;</div>
</div></div>
<div class='rpy'>R <span id='rv'>0.0</span>&#176;&nbsp;&nbsp;P <span id='pv'>0.0</span>&#176;&nbsp;&nbsp;Y <span id='yv'>0.0</span>&#176;</div>
<button class='btn btn-grey btn-sm' onclick='resetAhrs()'>Reset Position</button>
</div>)html";

    // Card 3: Settings
    page += "<div class='card'><h3>Settings</h3>"
            "<form method='POST' action='/settings'>"

            "<label>Backlight (0-100)</label>"
            "<div class='row'>"
            "<input type='range' name='bl' min='0' max='100' value='";
    page += String(g_settings.backlight);
    page += "' oninput='this.nextElementSibling.textContent=this.value'>"
            "<span>"; page += String(g_settings.backlight); page += "</span></div>"

            "<label>LED Color</label>"
            "<input type='color' name='ledcolor' value='"; page += hex_led; page += "'>"

            "<label>Background Color</label>"
            "<input type='color' name='bgcolor' value='"; page += hex_bg; page += "'>"

            "<label>Shock Threshold (g)</label>"
            "<div class='row'>"
            "<input type='range' name='sthr' min='0.5' max='5.0' step='0.1' value='";
    page += sthr_str;
    page += "' oninput='this.nextElementSibling.textContent=parseFloat(this.value).toFixed(1)'>"
            "<span>"; page += sthr_str; page += "</span></div>"

            "<label>UTC Offset (h)</label>"
            "<input type='number' name='tz' min='-12' max='12' value='";
    page += String((int)g_settings.utc_offset_h);
    page += "'>"
            "<button class='btn' type='submit'>Save Settings</button>"
            "</form></div>";

    // Card 4: Network
    page += "<div class='card'><h3>Network</h3>"
            "<form method='POST' action='/reset'>"
            "<button class='btn btn-grey' type='submit'>"
            "Reset WiFi &amp; All Settings</button>"
            "</form></div>";

    page += "</body></html>";
    return page;
}

// ── WiFi helpers ──────────────────────────────────────────────────────────────
static void startAP() {
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(WIFI_AP_SSID);
    _state = WS_AP_MODE;
    Serial.printf("[WiFi] AP started — SSID: %s  IP: %s\n",
                  WIFI_AP_SSID, WiFi.softAPIP().toString().c_str());
}

static bool tryConnect(const String &ssid, const String &pass) {
    Serial.printf("[WiFi] Connecting to '%s'...\n", ssid.c_str());
    _state = WS_CONNECTING;
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    unsigned long t = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t < WIFI_CONNECT_TIMEOUT_MS) {
        lv_timer_handler();
        delay(300);
    }
    return WiFi.status() == WL_CONNECTED;
}

// ── Route handlers ────────────────────────────────────────────────────────────
static void handleSetup()   { _server.send(200, "text/html", HTML_SETUP); }
static void handleControl() { _server.send(200, "text/html", buildControlPage()); }

static void handleApiImu() {
  bool shock_active = _shock || (millis() < _shock_latch_until);
  char buf[180];
  snprintf(buf, sizeof(buf),
    "{\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,"
    "\"gx\":%.1f,\"gy\":%.1f,\"gz\":%.1f,\"shock\":%s}",
    _ax, _ay, _az, _gx, _gy, _gz,
    shock_active ? "true" : "false");
  _server.send(200, "application/json", buf);
}

static void handleApiQuat() {
  char buf[52];
  snprintf(buf, sizeof(buf),
    "{\"w\":%.4f,\"x\":%.4f,\"y\":%.4f,\"z\":%.4f}",
    _qw,_qx,_qy,_qz);
  _server.send(200, "application/json", buf);
}

static void handleResetAhrs() {
  imu_reset_ahrs();
  _server.send(200, "text/plain", "OK");
}

static void handleSave() {
    if (!_server.hasArg("ssid") || _server.arg("ssid").isEmpty()) {
        _server.send(400, "text/plain", "SSID required"); return;
    }
    _ssid = _server.arg("ssid");
    _pass = _server.arg("pass");
    _prefs.begin("wifi", false);
    _prefs.putString("ssid", _ssid);
    _prefs.putString("pass", _pass);
    _prefs.end();
    _server.send(200, "text/html",
        "<html><body style='font-family:sans-serif;background:#0d0d1a;color:#eee;"
        "text-align:center;padding-top:4em'><h2 style='color:#e94560'>Saved!</h2>"
        "<p>Connecting to <b>" + _ssid + "</b>…</p></body></html>");
    delay(1500);
    ESP.restart();
}

static void handleColor() {
    if (!_server.hasArg("color")) { _server.send(400, "text/plain", "Missing"); return; }
    String hex = _server.arg("color");
    if (hex.startsWith("#")) hex = hex.substring(1);
    long val = strtol(hex.c_str(), nullptr, 16);
    _cr = g_settings.led_r = (val >> 16) & 0xFF;
    _cg = g_settings.led_g = (val >>  8) & 0xFF;
    _cb = g_settings.led_b = (val >>  0) & 0xFF;
    if (_colorCb) _colorCb(_cr, _cg, _cb);
    settings_save();
    _server.sendHeader("Location", "/"); _server.send(303);
}

static void handleSettings() {
    if (_server.hasArg("bl"))
        g_settings.backlight = (uint8_t)constrain(_server.arg("bl").toInt(), 0, 100);

    if (_server.hasArg("ledcolor")) {
        String hex = _server.arg("ledcolor");
        if (hex.startsWith("#")) hex = hex.substring(1);
        long v = strtol(hex.c_str(), nullptr, 16);
        _cr = g_settings.led_r = (v >> 16) & 0xFF;
        _cg = g_settings.led_g = (v >>  8) & 0xFF;
        _cb = g_settings.led_b = (v >>  0) & 0xFF;
        if (_colorCb) _colorCb(_cr, _cg, _cb);
    }
    if (_server.hasArg("bgcolor")) {
        String hex = _server.arg("bgcolor");
        if (hex.startsWith("#")) hex = hex.substring(1);
        long v = strtol(hex.c_str(), nullptr, 16);
        g_settings.bg_r = (v >> 16) & 0xFF;
        g_settings.bg_g = (v >>  8) & 0xFF;
        g_settings.bg_b = (v >>  0) & 0xFF;
    }
    if (_server.hasArg("sthr"))
        g_settings.shock_threshold = constrain(_server.arg("sthr").toFloat(), 0.5f, 5.0f);
    if (_server.hasArg("tz"))
        g_settings.utc_offset_h = (int8_t)constrain(_server.arg("tz").toInt(), -12, 12);
    if (_server.hasArg("apikey"))
        strncpy(g_settings.weather_api_key, _server.arg("apikey").c_str(),
                sizeof(g_settings.weather_api_key) - 1);

    settings_save();
    g_settings_dirty = true;
    _server.sendHeader("Location", "/"); _server.send(303);
}

static void handleReset() {
    _prefs.begin("wifi", false); _prefs.clear(); _prefs.end();
    settings_reset();
    _server.send(200, "text/html",
        "<html><body style='font-family:sans-serif;background:#0d0d1a;color:#eee;"
        "text-align:center;padding-top:4em'><h2 style='color:#e94560'>Reset</h2>"
        "<p>Restarting in AP mode…</p></body></html>");
    delay(1500);
    ESP.restart();
}

// ── Server setup ──────────────────────────────────────────────────────────────
static void setupServerAP() {
    _server.on("/",     HTTP_GET,  handleSetup);
    _server.on("/save", HTTP_POST, handleSave);
    _server.onNotFound(handleSetup);
    _server.begin();
}

static void setupServerSTA() {
    _server.on("/",           HTTP_GET,  handleControl);
    _server.on("/api/imu",    HTTP_GET,  handleApiImu);
    _server.on("/api/quat",   HTTP_GET,  handleApiQuat);
    _server.on("/reset_ahrs", HTTP_POST, handleResetAhrs);
    _server.on("/color",      HTTP_POST, handleColor);
    _server.on("/settings",   HTTP_POST, handleSettings);
    _server.on("/reset",      HTTP_POST, handleReset);
    _server.onNotFound([]{ _server.sendHeader("Location", "/"); _server.send(303); });
    _server.begin();
}

// ── Public API ────────────────────────────────────────────────────────────────
void wifi_manager_factory_reset() {
    _prefs.begin("wifi", false); _prefs.clear(); _prefs.end();
    settings_reset();
    Serial.println("[WiFi] Factory reset — restarting");
    ESP.restart();
}

void wifi_manager_init(ColorCallback cb) {
    _colorCb = cb;
    // Initialise LED color from loaded settings
    _cr = g_settings.led_r;
    _cg = g_settings.led_g;
    _cb = g_settings.led_b;

    _prefs.begin("wifi", true);
    _ssid = _prefs.getString("ssid", "");
    _pass = _prefs.getString("pass", "");
    _prefs.end();

    if (_ssid.length() > 0) {
        Serial.printf("[WiFi] Saved credentials for '%s'\n", _ssid.c_str());
        if (tryConnect(_ssid, _pass)) {
            _state = WS_CONNECTED;
            Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
            MDNS.begin("tdkvibe");
            Serial.println("[WiFi] mDNS: http://tdkvibe.local");
            configTime((long)g_settings.utc_offset_h * 3600L, 0,
                       "pool.ntp.org", "time.nist.gov");
            Serial.println("[WiFi] NTP started");
            setupServerSTA();
            return;
        }
        Serial.println("[WiFi] Connection failed — starting AP");
    } else {
        Serial.println("[WiFi] No credentials — starting AP");
    }
    startAP();
    setupServerAP();
}

void wifi_manager_loop() { _server.handleClient(); }

void wifi_manager_set_imu(float ax, float ay, float az,
                           float gx, float gy, float gz,
                           bool shock) {
    _ax = ax; _ay = ay; _az = az;
    _gx = gx; _gy = gy; _gz = gz;
  if (shock) {
    _shock = true;
    _shock_latch_until = millis() + 1500;
  } else if (millis() >= _shock_latch_until) {
    _shock = false;
  }
}

void wifi_manager_set_rpy(float roll, float pitch, float yaw) {
    _roll = roll; _pitch = pitch; _yaw = yaw;
}

void wifi_manager_set_quat(float qw, float qx, float qy, float qz) {
    _qw = qw; _qx = qx; _qy = qy; _qz = qz;
}

void wifi_manager_print_status() {
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", _cr, _cg, _cb);
    if (_state == WS_AP_MODE)
        Serial.printf("[Status] AP  SSID=%s  IP=%s  LED=%s\n",
                      WIFI_AP_SSID, WiFi.softAPIP().toString().c_str(), hex);
    else
        Serial.printf("[Status] STA SSID=%s  IP=%s  LED=%s\n",
                      _ssid.c_str(), WiFi.localIP().toString().c_str(), hex);
}

WifiState wifi_manager_state() { return _state; }
String    wifi_manager_ssid()  { return _state == WS_AP_MODE ? String(WIFI_AP_SSID) : _ssid; }
String    wifi_manager_ip()    { return _state == WS_AP_MODE
                                        ? WiFi.softAPIP().toString()
                                        : WiFi.localIP().toString(); }
uint8_t   wifi_manager_r()     { return _cr; }
uint8_t   wifi_manager_g()     { return _cg; }
uint8_t   wifi_manager_b()     { return _cb; }
