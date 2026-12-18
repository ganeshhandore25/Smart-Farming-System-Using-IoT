#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <DHT.h>
#include <time.h>
#include <sys/time.h>


const char* WIFI_SSID = "Galaxy";
const char* WIFI_PASS = "galaxyyy";

const char* AP_SSID = "SmartFarm";
const char* AP_PASS = "farm12345";


#define PIN_DHT    4
#define PIN_SOIL   34
#define PIN_LDR    35
#define PIN_RELAY  26
#define TZ_STRING  "IST-5:30"
#define DHTTYPE    DHT11
#define RELAY_ACTIVE_LOW true


const int SOIL_DRY   = 3300, SOIL_WET   = 1300;
const int LDR_DARK   = 4095, LDR_BRIGHT = 300;


const unsigned long MAX_PUMP_MS = 5UL * 60 * 1000;
const unsigned long COOLDOWN_MS = 10UL * 60 * 1000;
const float PUMP_LPM = 1.5;


#define LCD_I2C false


#if LCD_I2C
  #include <Wire.h>
  #include <LiquidCrystal_I2C.h>
  LiquidCrystal_I2C* lcd = nullptr;
#else
  #include <LiquidCrystal.h>
  LiquidCrystal lcdObj(13, 14, 16, 17, 18, 19);
  LiquidCrystal* lcd = &lcdObj;
#endif


DHT dht(PIN_DHT, DHTTYPE);
WebServer server(80);
Preferences prefs;

float temp = NAN, hum = NAN;
int soil = 0, light = 0;
int soilRaw = 0, lightRaw = 0;
bool autoMode = true, pumpOn = false;
int lowTh = 35, highTh = 60;
unsigned long pumpStart = 0, lockUntil = 0, pumpMsToday = 0;
int lastDay = -1;
char reason[80] = "Starting";

char events[8][64];
int evHead = 0, evCount = 0;


int pct(int raw, int at0, int at100) {
  long v = (long)(raw - at0) * 100 / (at100 - at0);
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  return (int)v;
}

int readAvg(int pin) {
  long s = 0;
  for (int i = 0; i < 10; i++) { s += analogRead(pin); delay(2); }
  return s / 10;
}

bool hasTime() {
  struct tm t;
  return getLocalTime(&t, 0);
}

void timeStr(char* out, size_t n) {
  struct tm t;
  if (getLocalTime(&t, 0)) strftime(out, n, "%H:%M", &t);
  else snprintf(out, n, "+%lum", millis() / 60000);
}

void logEvent(const char* msg) {
  char ts[10];
  timeStr(ts, sizeof(ts));
  snprintf(events[evHead], 64, "%s  %s", ts, msg);
  Serial.println(events[evHead]);
  evHead = (evHead + 1) % 8;
  if (evCount < 8) evCount++;
}

void setPump(bool on, const char* why) {
  if (on == pumpOn) return;
  pumpOn = on;
  digitalWrite(PIN_RELAY, (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
  if (on) pumpStart = millis();
  else pumpMsToday += millis() - pumpStart;
  char m[64];
  snprintf(m, sizeof(m), "Pump %s: %s", on ? "on" : "off", why);
  logEvent(m);
}


void readSensors() {
  soilRaw  = readAvg(PIN_SOIL);
  lightRaw = readAvg(PIN_LDR);

  soil  = pct(soilRaw,  SOIL_DRY,    SOIL_WET);
  light = pct(lightRaw, LDR_DARK,    LDR_BRIGHT);

  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) { temp = t; hum = h; }


  Serial.printf("RAW soil=%d light=%d | soil=%d%% T=%.1f H=%.0f\n",
                soilRaw, lightRaw, soil, temp, hum);
}


void irrigate() {

  if (pumpOn && millis() - pumpStart > MAX_PUMP_MS) {
    setPump(false, "safety time limit");
    lockUntil = millis() + COOLDOWN_MS;
  }
  if (lockUntil && millis() >= lockUntil) lockUntil = 0;

  if (!autoMode) {
    strcpy(reason, pumpOn ? "Manual mode: pump running" : "Manual mode: pump stopped");
    return;
  }
  if (lockUntil) {
    strcpy(reason, "Resting after a long run so water can soak in");
    return;
  }
  if (!pumpOn && soil < lowTh) setPump(true, "soil dry");
  else if (pumpOn && soil >= highTh) setPump(false, "soil moist enough");

  if (pumpOn) snprintf(reason, sizeof(reason), "Watering until soil reaches %d%%", highTh);
  else snprintf(reason, sizeof(reason), "Waiting: starts when soil drops below %d%%", lowTh);
}

void resetDaily() {
  struct tm t;
  if (!getLocalTime(&t, 0)) return;
  if (lastDay != -1 && t.tm_mday != lastDay) {
    pumpMsToday = 0;
    if (pumpOn) pumpStart = millis();
  }
  lastDay = t.tm_mday;
}


const char webpage[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Farm</title>
<style>
:root{
  --bg:#edf2ec; --panel:#ffffff; --ink:#1b2a20; --muted:#617366; --line:#dbe4d8;
  --soil:#7b5134; --soil2:#5a3a24; --water:#2b86d1; --leaf:#3c9a52; --leaf2:#7cc46a;
  --warn:#d08410; --bad:#d0432f; --shadow:0 10px 30px rgba(30,60,40,.10);
  --sky1:#5fb3f0; --sky2:#cde9fb;
  color-scheme:light;
}
@media (prefers-color-scheme:dark){
  :root{
    --bg:#0c140f; --panel:#152019; --ink:#e4eee6; --muted:#93a698; --line:#25342a;
    --soil:#8a5c3c; --soil2:#5d3d27; --water:#58a9ec; --leaf:#5cc073; --leaf2:#9bdc84;
    --warn:#f0a83c; --bad:#ff6e5b; --shadow:0 10px 30px rgba(0,0,0,.35);
    color-scheme:dark;
  }
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);
  font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;line-height:1.4}
main{max-width:1060px;margin:0 auto;padding:18px 16px 40px}
h2{font-size:1.05rem;margin:0 0 14px;font-weight:700}
.card{background:var(--panel);border:1px solid var(--line);border-radius:24px;padding:22px;box-shadow:var(--shadow)}
.ok{color:var(--leaf)} .warn{color:var(--warn)} .bad{color:var(--bad)}
button:focus-visible,input:focus-visible{outline:3px solid var(--water);outline-offset:2px}


.hero{position:relative;overflow:hidden;border-radius:28px;min-height:250px;padding:26px 28px 90px;
  color:#fff;background:linear-gradient(180deg,var(--sky1),var(--sky2));box-shadow:var(--shadow);
  transition:background 2s}
.orb{position:absolute;width:70px;height:70px;border-radius:50%;transition:left 2s,top 2s}
.sun{background:radial-gradient(circle,#fff7c2 0 35%,#ffd65a 60%,rgba(255,214,90,0) 72%)}
.moon{background:radial-gradient(circle at 35% 35%,#fdfdf5 0 45%,#d9dccf 60%,rgba(217,220,207,0) 72%)}
.hills{position:absolute;left:0;right:0;bottom:0;width:100%;height:110px}
.herotop{position:relative;display:flex;justify-content:space-between;gap:18px;flex-wrap:wrap;
  text-shadow:0 1px 10px rgba(0,0,0,.35)}
.hero h1{font-size:2.6rem;font-weight:850;letter-spacing:-.03em;margin:0;line-height:1}
.hero .sub{margin:6px 0 0;font-size:.95rem;opacity:.95}
.clock{text-align:right}
.clock b{display:block;font-size:2.2rem;font-weight:800;line-height:1;font-variant-numeric:tabular-nums}
.clock span{font-size:.95rem;opacity:.95}
.summary{position:relative;margin-top:22px;display:inline-flex;align-items:center;gap:10px;
  padding:10px 16px;border-radius:16px;background:rgba(255,255,255,.22);backdrop-filter:blur(8px);
  -webkit-backdrop-filter:blur(8px);border:1px solid rgba(255,255,255,.35);font-weight:700;
  text-shadow:0 1px 6px rgba(0,0,0,.3)}
.dot{width:10px;height:10px;border-radius:50%;background:#cfd8d2;flex:none}
.live .dot{background:#5df08a;box-shadow:0 0 0 0 rgba(93,240,138,.6);animation:pulse 2s infinite}
.down .dot{background:#ff6e5b}
@keyframes pulse{100%{box-shadow:0 0 0 12px rgba(93,240,138,0)}}


.top{display:grid;grid-template-columns:1.35fr 1fr;gap:16px;margin-top:-56px;position:relative;padding:0 10px}
@media (max-width:780px){.top{grid-template-columns:1fr;padding:0;margin-top:16px}}


.soilwrap{display:flex;gap:26px;align-items:flex-end}
.bedbox{position:relative;width:130px;flex:none;padding-top:70px}
.plant{position:absolute;left:50%;top:0;width:90px;height:80px;transform:translateX(-50%)}
.plant .lf{transform-box:fill-box;transition:transform 1s}
.thirsty .lf1{transform:rotate(28deg);transform-origin:right bottom}
.thirsty .lf2{transform:rotate(-28deg);transform-origin:left bottom}
.thirsty .lf{fill:#b9a14a}
.bed{position:relative;height:210px;border-radius:16px;overflow:hidden;
  background:repeating-linear-gradient(172deg,var(--soil) 0 16px,var(--soil2) 16px 18px);
  box-shadow:inset 0 -12px 24px rgba(0,0,0,.25)}
.wet{position:absolute;left:0;right:0;bottom:0;height:0;
  background:linear-gradient(180deg,rgba(80,160,230,.55),rgba(43,134,209,.75));transition:height 1.2s ease}
.th{position:absolute;left:0;right:0;border-top:2px dashed rgba(255,255,255,.9)}
.th span{position:absolute;right:6px;top:-20px;font-size:.7rem;color:#fff;font-weight:800;
  background:rgba(0,0,0,.35);padding:1px 6px;border-radius:6px}
.drops{position:absolute;left:0;right:0;top:-6px;height:70px;pointer-events:none;opacity:0;transition:opacity .4s}
.watering .drops{opacity:1}
.drops i{position:absolute;top:0;width:6px;height:10px;border-radius:50% 50% 50% 50%/60% 60% 40% 40%;
  background:var(--water);animation:fall 1s linear infinite}
.drops i:nth-child(1){left:20%;animation-delay:0s}
.drops i:nth-child(2){left:45%;animation-delay:.35s}
.drops i:nth-child(3){left:70%;animation-delay:.7s}
@keyframes fall{0%{transform:translateY(0);opacity:0}20%{opacity:1}100%{transform:translateY(80px);opacity:0}}
.soilinfo{flex:1;padding-bottom:6px}
.label{color:var(--muted);font-weight:600;font-size:.9rem}
.big{font-size:5rem;font-weight:850;letter-spacing:-.05em;line-height:1;margin:6px 0;
  font-variant-numeric:tabular-nums;color:var(--water)}
.big small{font-size:1.5rem;color:var(--muted);font-weight:700;margin-left:2px}
.badge{display:inline-block;padding:6px 12px;border-radius:999px;font-weight:700;font-size:.9rem;
  background:var(--bg)}
.hint{color:var(--muted);font-size:.85rem;margin:12px 0 0;max-width:30ch}


.pump{display:flex;flex-direction:column;gap:14px}
.pumphead{display:flex;align-items:center;gap:14px}
.pumpicon{width:58px;height:58px;border-radius:18px;display:grid;place-items:center;flex:none;
  background:var(--bg);border:1px solid var(--line);transition:background .4s}
.pumpicon svg{width:30px;height:30px;fill:var(--muted);transition:fill .4s}
.pump.on .pumpicon{background:var(--water);border-color:var(--water)}
.pump.on .pumpicon svg{fill:#fff}
.pumphead b{display:block;font-size:1.5rem;line-height:1.1}
.pumphead span{color:var(--muted);font-size:.9rem}
.pipe{height:12px;border-radius:6px;background:var(--bg);border:1px solid var(--line);overflow:hidden}
.pipe i{display:block;height:100%;width:100%;opacity:0;transition:opacity .4s;
  background:repeating-linear-gradient(90deg,var(--water) 0 18px,rgba(43,134,209,.35) 18px 30px);
  background-size:60px 100%;animation:flow .8s linear infinite}
.pump.on .pipe i{opacity:1}
@keyframes flow{to{background-position:60px 0}}
.reason{margin:0;color:var(--muted);font-size:.92rem;min-height:2.6em}
.seg{display:grid;grid-template-columns:1fr 1fr;background:var(--bg);border:1px solid var(--line);
  border-radius:14px;padding:4px;gap:4px}
.seg button{background:none;color:var(--muted);border:none;padding:10px;border-radius:11px;font:inherit;
  font-weight:700;cursor:pointer;transition:background .2s,color .2s}
.seg button.sel{background:var(--panel);color:var(--ink);box-shadow:0 2px 8px rgba(0,0,0,.12)}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.btn{padding:13px;border:none;border-radius:14px;font:inherit;font-weight:800;cursor:pointer;color:#fff;
  transition:transform .1s,opacity .2s}
.btn:active{transform:scale(.97)}
.go{background:linear-gradient(135deg,#3a9be6,#2477c0)}
.stop{background:linear-gradient(135deg,#e8604c,#c23a28)}
.btn:disabled{opacity:.3;cursor:not-allowed}
.today{display:flex;gap:10px;border-top:1px solid var(--line);padding-top:14px;margin:0}
.today div{flex:1;background:var(--bg);border-radius:14px;padding:10px 12px}
.today span{display:block;font-size:.78rem;color:var(--muted)}
.today b{font-size:1.15rem}


.rings{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:14px;margin-top:16px}
.ring{display:flex;align-items:center;gap:14px;padding:16px 18px}
.ring svg{width:76px;height:76px;flex:none;transform:rotate(-90deg)}
.ring circle{fill:none;stroke-width:8}
.ring .trk{stroke:var(--bg)}
.ring .val{stroke-linecap:round;stroke-dasharray:213.6;stroke-dashoffset:213.6;transition:stroke-dashoffset 1s ease}
.ringtxt{position:relative}
.gwrap{position:relative;width:76px;height:76px;flex:none}
.gwrap b{position:absolute;inset:0;display:grid;place-items:center;font-size:1.1rem;font-weight:800;
  font-variant-numeric:tabular-nums}
.ring span{display:block;color:var(--muted);font-size:.82rem;font-weight:600}
.ring strong{display:block;font-size:1.05rem;margin:2px 0}
.ring em{font-style:normal;font-size:.82rem;font-weight:700}


.chart{margin-top:16px}
.chead{display:flex;justify-content:space-between;align-items:baseline;gap:8px;flex-wrap:wrap}
.chead .sub{color:var(--muted);font-size:.85rem}
canvas{width:100%;height:200px;display:block}
.bottom{display:grid;grid-template-columns:1fr 1fr;gap:16px;margin-top:16px}
@media (max-width:780px){.bottom{grid-template-columns:1fr}}
label{display:flex;justify-content:space-between;font-size:.92rem;font-weight:700;margin-top:12px}
label span{color:var(--water)}
input[type=range]{width:100%;accent-color:var(--water);margin:8px 0}
.save{background:var(--ink);color:var(--bg);margin-top:10px;width:100%}
.msg{font-size:.85rem;margin:8px 0 0;min-height:1.2em;font-weight:600}
ul{list-style:none;margin:0;padding:0;max-height:260px;overflow:auto}
li{display:flex;gap:12px;align-items:baseline;padding:9px 0;border-bottom:1px solid var(--line);font-size:.9rem}
li:last-child{border-bottom:none}
li time{color:var(--muted);font-variant-numeric:tabular-nums;min-width:48px}
li.empty{color:var(--muted)}
footer{display:flex;gap:10px;flex-wrap:wrap;margin-top:18px}
footer span{background:var(--panel);border:1px solid var(--line);border-radius:999px;padding:6px 14px;
  font-size:.85rem;color:var(--muted)}
footer b{color:var(--ink)}
@media (max-width:520px){
  .hero{padding:20px 20px 80px}.hero h1{font-size:2rem}.clock{text-align:left}
  .big{font-size:3.8rem}.bedbox{width:100px}
}
@media (prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
</style>
</head>
<body>
<main>
  <section class="hero" id="hero">
    <div class="orb sun" id="orb"></div>
    <svg class="hills" viewBox="0 0 1000 110" preserveAspectRatio="none" aria-hidden="true">
      <path d="M0 60 Q 180 10 360 50 T 720 40 T 1000 45 V110 H0Z" fill="#6fb85a" opacity=".85"/>
      <path d="M0 80 Q 250 40 500 75 T 1000 70 V110 H0Z" fill="#3f8f45"/>
    </svg>
    <div class="herotop">
      <div>
        <h1>Smart Farm</h1>
        <p class="sub">Field monitoring and smart irrigation</p>
      </div>
      <div class="clock"><b id="clock">--:--</b><span id="date">--</span></div>
    </div>
    <div class="summary" id="status"><span class="dot"></span><span id="stText">Connecting to controller…</span></div>
  </section>

  <section class="top">
    <div class="card">
      <h2>Soil moisture</h2>
      <div class="soilwrap">
        <div class="bedbox" id="bedbox">
          <svg class="plant" viewBox="0 0 90 80" aria-hidden="true">
            <path d="M45 80 V30" stroke="#3c9a52" stroke-width="4" stroke-linecap="round"/>
            <path class="lf lf1" d="M45 42 C 25 42 12 30 10 14 C 30 14 44 24 45 42Z" fill="#4fae5f"/>
            <path class="lf lf2" d="M45 34 C 62 34 78 22 80 6 C 60 6 46 16 45 34Z" fill="#7cc46a"/>
          </svg>
          <div class="drops"><i></i><i></i><i></i></div>
          <div class="bed">
            <div class="wet" id="wet"></div>
            <div class="th" id="hiLine"><span id="hiLbl">Stop</span></div>
            <div class="th" id="loLine"><span id="loLbl">Start</span></div>
          </div>
        </div>
        <div class="soilinfo">
          <div class="label">Water in soil</div>
          <div class="big"><span id="soil">--</span><small>%</small></div>
          <span class="badge" id="soilState">Reading sensor…</span>
          <p class="hint">The pump starts below the lower line and stops at the upper line.</p>
        </div>
      </div>
    </div>

    <div class="card pump" id="pumpCard">
      <div class="pumphead">
        <div class="pumpicon"><svg viewBox="0 0 24 24"><path d="M12 2c-4 5-7 8.6-7 12a7 7 0 0 0 14 0c0-3.4-3-7-7-12z"/></svg></div>
        <div><b id="pumpState">Pump off</b><span id="modeTxt">Automatic mode</span></div>
      </div>
      <div class="pipe"><i></i></div>
      <p class="reason" id="reason">--</p>
      <div class="seg">
        <button id="mAuto" onclick="setMode(1)">Automatic</button>
        <button id="mMan" onclick="setMode(0)">Manual</button>
      </div>
      <div class="btns">
        <button class="btn go" id="btnOn" onclick="pump(1)">Start pump</button>
        <button class="btn stop" id="btnOff" onclick="pump(0)">Stop pump</button>
      </div>
      <div class="today">
        <div><span>Watered today</span><b id="tDur">--</b></div>
        <div><span>Water used</span><b id="tWater">--</b></div>
      </div>
    </div>
  </section>

  <section class="rings">
    <div class="card ring"><div class="gwrap"><svg viewBox="0 0 80 80"><circle class="trk" cx="40" cy="40" r="34"/><circle class="val" id="gTemp" cx="40" cy="40" r="34" stroke="#ef6c3a"/></svg><b id="temp">--</b></div>
      <div><span>Temperature</span><strong id="tempU">°C</strong><em id="tempN">--</em></div></div>
    <div class="card ring"><div class="gwrap"><svg viewBox="0 0 80 80"><circle class="trk" cx="40" cy="40" r="34"/><circle class="val" id="gHum" cx="40" cy="40" r="34" stroke="#2b9fd6"/></svg><b id="hum">--</b></div>
      <div><span>Air humidity</span><strong>%</strong><em id="humN">--</em></div></div>
    <div class="card ring"><div class="gwrap"><svg viewBox="0 0 80 80"><circle class="trk" cx="40" cy="40" r="34"/><circle class="val" id="gLight" cx="40" cy="40" r="34" stroke="#f2b51c"/></svg><b id="light">--</b></div>
      <div><span>Sunlight</span><strong>%</strong><em id="lightN">--</em></div></div>
  </section>

  <section class="card chart">
    <div class="chead"><h2>Soil moisture, last 10 minutes</h2><span class="sub">Red line: pump starts. Green line: pump stops.</span></div>
    <canvas id="chart"></canvas>
  </section>

  <section class="bottom">
    <div class="card">
      <h2>Irrigation settings</h2>
      <label for="low">Start watering below <span id="lowV">--%</span></label>
      <input type="range" id="low" min="10" max="80" step="1" oninput="edit()">
      <label for="high">Stop watering at <span id="highV">--%</span></label>
      <input type="range" id="high" min="20" max="95" step="1" oninput="edit()">
      <button class="btn save" onclick="saveSettings()">Save settings</button>
      <p class="msg" id="msg"></p>
    </div>
    <div class="card">
      <h2>Pump activity</h2>
      <ul id="log"><li class="empty">No pump activity yet</li></ul>
    </div>
  </section>

  <footer>
    <span>Wi-Fi <b id="rssi">--</b></span>
    <span>Uptime <b id="up">--</b></span>
  </footer>
</main>

<script>
const $ = id => document.getElementById(id);
const MAX = 300;
const C = 213.6;
const hist = [];
let D = null, fails = 0, editing = false;
const css = v => getComputedStyle(document.documentElement).getPropertyValue(v).trim();
const esc = s => s.replace(/[&<>]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));


function sky(h){
  if (h < 5 || h >= 20) return ['#0f1f3d', '#2c4a7a', false];
  if (h < 7)  return ['#f4a77a', '#a9d3f2', true];
  if (h < 17) return ['#4ba8ec', '#c6e6fb', true];
  if (h < 19) return ['#ee8a5a', '#7c69b3', true];
  return ['#2a2f6a', '#c27a8c', false];
}
function tick(){
  const n = new Date(), h = n.getHours() + n.getMinutes() / 60;
  $('clock').textContent = n.toLocaleTimeString([], {hour:'2-digit', minute:'2-digit'});
  $('date').textContent = n.toLocaleDateString([], {weekday:'long', day:'numeric', month:'long', year:'numeric'});
  const [a, b, day] = sky(h), hero = $('hero'), orb = $('orb');
  hero.style.setProperty('--sky1', a); hero.style.setProperty('--sky2', b);
  orb.className = 'orb ' + (day ? 'sun' : 'moon');

  const p = day ? (h - 6) / 13 : ((h + 24 - 19) % 24) / 11;
  const t = Math.min(1, Math.max(0, p));
  orb.style.left = (8 + t * 80) + '%';
  orb.style.top = (70 - Math.sin(t * Math.PI) * 55) + 'px';
}
function setStatus(ok, t){ $('status').className = 'summary ' + (ok ? 'live' : 'down'); $('stText').textContent = t; }
function note(id, text, cls){ const e = $(id); e.textContent = text; e.className = cls || 'ok'; }
function ring(id, frac){ $(id).style.strokeDashoffset = C * (1 - Math.min(1, Math.max(0, frac))); }
function fmtDur(s){ return s < 60 ? s + ' s' : s < 3600 ? Math.round(s/60) + ' min' : (s/3600).toFixed(1) + ' h'; }
function fmtUp(s){ const h = Math.floor(s/3600), m = Math.floor(s%3600/60); return h ? h+'h '+m+'m' : m+'m'; }

async function api(path, record){
  try {
    const r = await fetch(path, {cache:'no-store'});
    const d = await r.json();
    fails = 0;
    render(d, record);
    return d;
  } catch(e) {
    if (++fails > 1) setStatus(false, 'Controller offline, check power and Wi-Fi');
  }
}

function headline(d){
  if (d.pump) return 'Watering the field now';
  if (d.soil < d.low) return 'Soil is dry';
  return 'Field is healthy';
}

let timeSent = false;
function render(d, record){
  if (d.timeOk === false && !timeSent) { timeSent = true; fetch('/settime?t=' + Math.floor(Date.now() / 1000)); }
  D = d;
  setStatus(true, headline(d));


  $('soil').textContent = d.soil;
  $('wet').style.height = d.soil + '%';
  $('loLine').style.bottom = d.low + '%';  $('loLbl').textContent = 'Start ' + d.low + '%';
  $('hiLine').style.bottom = d.high + '%'; $('hiLbl').textContent = 'Stop ' + d.high + '%';
  $('bedbox').classList.toggle('thirsty', d.soil < d.low);
  $('bedbox').classList.toggle('watering', d.pump);
  if (d.soil < d.low) note('soilState', 'Dry, needs water', 'badge bad');
  else if (d.soil >= d.high) note('soilState', 'Well watered', 'badge ok');
  else note('soilState', 'Good moisture', 'badge ok');


  $('pumpCard').classList.toggle('on', d.pump);
  $('pumpState').textContent = d.pump ? 'Pump running' : 'Pump off';
  $('modeTxt').textContent = d.auto ? 'Automatic mode' : 'Manual mode';
  $('reason').textContent = d.reason;
  $('mAuto').classList.toggle('sel', d.auto);
  $('mMan').classList.toggle('sel', !d.auto);
  $('btnOn').disabled = d.auto || d.pump;
  $('btnOff').disabled = d.auto || !d.pump;
  $('tDur').textContent = fmtDur(d.pumpSec);
  $('tWater').textContent = '≈ ' + d.water.toFixed(1) + ' L';


  if (d.temp === null) { $('temp').textContent = '--'; ring('gTemp', 0); note('tempN', 'Sensor error', 'bad'); }
  else {
    $('temp').textContent = d.temp.toFixed(1); ring('gTemp', d.temp / 50);
    d.temp > 35 ? note('tempN', 'Heat stress risk', 'bad') : d.temp < 10 ? note('tempN', 'Too cold', 'warn') : note('tempN', 'Normal');
  }
  if (d.hum === null) { $('hum').textContent = '--'; ring('gHum', 0); note('humN', 'Sensor error', 'bad'); }
  else {
    $('hum').textContent = d.hum.toFixed(0); ring('gHum', d.hum / 100);
    d.hum > 85 ? note('humN', 'Fungal disease risk', 'warn') : d.hum < 30 ? note('humN', 'Very dry air', 'warn') : note('humN', 'Normal');
  }
  $('light').textContent = d.light; ring('gLight', d.light / 100);
  d.light > 60 ? note('lightN', 'Bright sun') : d.light > 25 ? note('lightN', 'Cloudy or shade') : note('lightN', 'Dark', 'warn');


  if (!editing) { $('low').value = d.low; $('high').value = d.high; showSliders(); }


  $('log').innerHTML = d.log.length
    ? d.log.map(e => { const i = e.indexOf('  '); return '<li><time>' + esc(e.slice(0, i)) + '</time><span>' + esc(e.slice(i + 2)) + '</span></li>'; }).join('')
    : '<li class="empty">No pump activity yet</li>';


  $('rssi').textContent = d.rssi > -55 ? 'Strong' : d.rssi > -70 ? 'Good' : d.rssi > -80 ? 'Weak' : 'Poor';
  $('up').textContent = fmtUp(d.up);

  if (record) { hist.push(d.soil); if (hist.length > MAX) hist.shift(); draw(); }
}

function showSliders(){ $('lowV').textContent = $('low').value + '%'; $('highV').textContent = $('high').value + '%'; }
function edit(){ editing = true; showSliders(); $('msg').textContent = 'Unsaved changes'; $('msg').className = 'msg warn'; }
async function saveSettings(){
  const lo = +$('low').value, hi = +$('high').value;
  if (hi < lo + 10) { $('msg').textContent = 'Stop level must be at least 10% above the start level.'; $('msg').className = 'msg bad'; return; }
  editing = false;
  const d = await api('/settings?low=' + lo + '&high=' + hi);
  if (d) { $('msg').textContent = 'Settings saved'; $('msg').className = 'msg ok'; }
}
function setMode(a){ api('/mode?auto=' + a); }
function pump(on){ api('/pump?on=' + on); }

function draw(){
  const c = $('chart'), dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  c.width = w * dpr; c.height = h * dpr;
  const x = c.getContext('2d'); x.scale(dpr, dpr); x.clearRect(0, 0, w, h);
  const y = v => 10 + (h - 20) * (1 - v / 100);

  x.strokeStyle = css('--line'); x.lineWidth = 1;
  x.fillStyle = css('--muted'); x.font = '11px system-ui';
  [0, 25, 50, 75, 100].forEach(v => { x.beginPath(); x.moveTo(30, y(v)); x.lineTo(w, y(v)); x.stroke(); x.fillText(v + '%', 0, y(v) + 4); });
  if (D) {
    x.setLineDash([6, 5]); x.lineWidth = 1.5;
    x.strokeStyle = css('--bad');  x.beginPath(); x.moveTo(30, y(D.low));  x.lineTo(w, y(D.low));  x.stroke();
    x.strokeStyle = css('--leaf'); x.beginPath(); x.moveTo(30, y(D.high)); x.lineTo(w, y(D.high)); x.stroke();
    x.setLineDash([]);
  }
  if (hist.length < 2) return;
  const off = MAX - hist.length, px = i => 30 + (w - 30) * (i + off) / (MAX - 1);
  x.beginPath();
  hist.forEach((v, i) => i ? x.lineTo(px(i), y(v)) : x.moveTo(px(i), y(v)));
  x.strokeStyle = css('--water'); x.lineWidth = 3; x.lineJoin = 'round'; x.stroke();
  x.lineTo(px(hist.length - 1), h); x.lineTo(px(0), h); x.closePath();
  const g = x.createLinearGradient(0, 0, 0, h);
  g.addColorStop(0, 'rgba(43,134,209,.35)'); g.addColorStop(1, 'rgba(43,134,209,0)');
  x.fillStyle = g; x.fill();
  const lx = px(hist.length - 1), ly = y(hist[hist.length - 1]);
  x.beginPath(); x.arc(lx, ly, 5, 0, 7); x.fillStyle = css('--water'); x.fill();
  x.lineWidth = 2; x.strokeStyle = css('--panel'); x.stroke();
}

window.addEventListener('resize', draw);
tick(); setInterval(tick, 1000);
api('/data', true); setInterval(() => api('/data', true), 2000);
</script>
</body>
</html>
)rawliteral";


String num(float v, int dec) { return isnan(v) ? String("null") : String(v, dec); }

void sendData() {
  unsigned long ms = pumpMsToday + (pumpOn ? millis() - pumpStart : 0);
  String j;
  j.reserve(1200);
  j += "{\"soil\":";     j += soil;
  j += ",\"temp\":";     j += num(temp, 1);
  j += ",\"hum\":";      j += num(hum, 1);
  j += ",\"light\":";    j += light;
  j += ",\"pump\":";     j += pumpOn ? "true" : "false";
  j += ",\"auto\":";     j += autoMode ? "true" : "false";
  j += ",\"low\":";      j += lowTh;
  j += ",\"high\":";     j += highTh;
  j += ",\"reason\":\""; j += reason; j += "\"";
  j += ",\"pumpSec\":";  j += ms / 1000;
  j += ",\"water\":";    j += String(ms / 60000.0 * PUMP_LPM, 1);
  j += ",\"timeOk\":"; j += hasTime() ? "true" : "false";
  j += ",\"rssi\":";     j += WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -100;
  j += ",\"up\":";       j += millis() / 1000;
  j += ",\"log\":[";
  for (int i = 0; i < evCount; i++) {
    int idx = (evHead - 1 - i + 8) % 8;
    if (i) j += ",";
    j += "\""; j += events[idx]; j += "\"";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void handlePump() {
  if (!autoMode && server.hasArg("on")) {
    bool on = server.arg("on") == "1";
    setPump(on, "manual");
  }
  irrigate();
  sendData();
}

void handleMode() {
  if (server.hasArg("auto")) {
    autoMode = server.arg("auto") == "1";
    prefs.putBool("auto", autoMode);
    if (!autoMode) setPump(false, "switched to manual");
    logEvent(autoMode ? "Mode: automatic" : "Mode: manual");
  }
  irrigate();
  sendData();
}


void handleSetTime() {
  if (!hasTime() && server.hasArg("t")) {
    struct timeval tv;
    tv.tv_sec = (time_t)strtoul(server.arg("t").c_str(), NULL, 10);
    tv.tv_usec = 0;
    settimeofday(&tv, NULL);
    logEvent("Time set from phone");
  }
  server.send(200, "text/plain", "ok");
}

void handleSettings() {
  int lo = server.arg("low").toInt(), hi = server.arg("high").toInt();
  if (lo >= 10 && hi <= 95 && hi >= lo + 10) {
    lowTh = lo; highTh = hi;
    prefs.putInt("low", lowTh);
    prefs.putInt("high", highTh);
    char m[64];
    snprintf(m, sizeof(m), "Settings: start %d%%, stop %d%%", lowTh, highTh);
    logEvent(m);
  }
  irrigate();
  sendData();
}


uint8_t degreeChar[8] = {0x07, 0x05, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00};

void lcdBegin() {
#if LCD_I2C
  Wire.begin(21, 22);
  uint8_t addr = 0x27;
  Wire.beginTransmission(0x27);
  if (Wire.endTransmission() != 0) {
    Wire.beginTransmission(0x3F);
    if (Wire.endTransmission() == 0) addr = 0x3F;
    else Serial.println("LCD not found on I2C. Check SDA/SCL wiring.");
  }
  Serial.printf("LCD I2C address: 0x%02X\n", addr);
  lcd = new LiquidCrystal_I2C(addr, 16, 2);
  lcd->init();
  lcd->backlight();
#else
  lcd->begin(16, 2);
#endif
  lcd->createChar(1, degreeChar);
  lcd->clear();
}

void lcdLine(int row, const char* text) {
  static char last[2][17] = {"", ""};
  char b[17];
  snprintf(b, sizeof(b), "%-16s", text);
  if (strcmp(b, last[row]) == 0) return;
  strcpy(last[row], b);
  lcd->setCursor(0, row);
  lcd->print(b);
}

void lcdUpdate() {
  char a[24], b[32], t[12], m[12], left[24];


  snprintf(a, sizeof(a), "L:%d%% S:%d%%", light, soil);


  if (isnan(temp)) snprintf(t, sizeof(t), "--");
  else snprintf(t, sizeof(t), "%.0f", temp);
  if (isnan(hum)) snprintf(m, sizeof(m), "--");
  else snprintf(m, sizeof(m), "%.0f", hum);
  snprintf(left, sizeof(left), "T:%sC M:%s%%", t, m);
  snprintf(b, sizeof(b), "%-12s%s", left, pumpOn ? "PUMP" : (autoMode ? "AUTO" : "MANU"));

  lcdLine(0, a);
  lcdLine(1, b);
}


void setup() {
  Serial.begin(115200);

  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  dht.begin();
  setenv("TZ", TZ_STRING, 1);
  tzset();

  lcdBegin();
  lcdLine(0, "Smart Farm");
  lcdLine(1, "Starting...");

  prefs.begin("farm", false);
  lowTh    = prefs.getInt("low", 35);
  highTh   = prefs.getInt("high", 60);
  autoMode = prefs.getBool("auto", true);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to Wi-Fi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nConnected. Open http://");
    Serial.println(WiFi.localIP());
    configTime(19800, 0, "pool.ntp.org", "time.google.com");
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    Serial.print("\nNo Wi-Fi. Join hotspot \"SmartFarm\" and open http://");
    Serial.println(WiFi.softAPIP());
  }

  server.on("/", []() { server.send_P(200, "text/html", webpage); });
  server.on("/data", sendData);
  server.on("/pump", handlePump);
  server.on("/mode", handleMode);
  server.on("/settings", handleSettings);
  server.on("/settime", handleSetTime);
  server.begin();

  logEvent("System started");


  String ip = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  lcdLine(0, WiFi.getMode() == WIFI_AP ? "Join SmartFarm" : "Open dashboard:");
  lcdLine(1, ip.c_str());
  delay(3000);
}


void loop() {
  server.handleClient();

  static unsigned long lastRead = 0, lastWifi = 0, lastLcd = 0;

  if (millis() - lastRead >= 2000) {
    lastRead = millis();
    readSensors();
    irrigate();
    resetDaily();
  }

  if (millis() - lastLcd >= 200) {
    lastLcd = millis();
    lcdUpdate();
  }


  if (WiFi.getMode() == WIFI_STA && WiFi.status() != WL_CONNECTED && millis() - lastWifi > 10000) {
    lastWifi = millis();
    WiFi.reconnect();
  }
}
