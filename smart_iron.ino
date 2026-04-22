/*
 * Smart Iron Controller - TECHFEST Edition
 * Features: Techfest.org inspired UI, Time-based temperature estimation, 
 * Relay on D5, Selection-first control flow.
 */

#include <WiFi.h>
#include <WebServer.h>

// --- HARDWARE CONFIGURATION ---
const int RELAY_PIN = 5;   // Moved to D5 as requested
const int BUZZER_PIN = 18; // Buzzer on GPIO 18
const int STATUS_LED = 2;  // Onboard LED

// --- WIFI CREDENTIALS ---
const char* ssid = "Smart_Iron";
const char* password = "12345678";

// --- FABRIC MODE DEFINITIONS ---
struct FabricMode {
    String name;
    int targetTemp;
    int initialHeatingTime; 
    int dutyOn;            
    int dutyOff;           
};

FabricMode modes[] = {
    {"NYLON", 80, 15, 3, 10},
    {"POLYESTER", 105, 20, 4, 10},
    {"SILK", 120, 25, 5, 10},
    {"WOOL", 150, 35, 6, 8},
    {"COTTON", 180, 45, 8, 6},
    {"LINEN", 215, 60, 10, 5}
};

// --- SYSTEM STATE ---
enum Phase { IDLE, HEATING, MAINTAINING };
Phase currentPhase = IDLE;
int currentModeIdx = 4; // Default to Cotton
bool ironOn = false;
bool emergencyStopped = false;

unsigned long phaseStartTime = 0;
unsigned long cycleStartTime = 0;
unsigned long autoShutoffStart = 0;
const unsigned long AUTO_SHUTOFF_LIMIT = 600000; 

int estimatedTemp = 25; 
int relayState = LOW;

WebServer server(80);

// --- TECHFEST INSPIRED DASHBOARD ---
const char INDEX_HTML[] PROGMEM = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>TECHFEST | SMART IRON</title>
    <style>
        @import url('https://fonts.googleapis.com/css2?family=Orbitron:wght@400;700&family=Rajdhani:wght@300;500;700&display=swap');
        
        :root {
            --primary: #00d2ff;
            --secondary: #0045ff;
            --bg: #050505;
            --card-bg: #0c0c0c;
            --danger: #ff0044;
            --success: #00ff88;
        }

        body {
            background-color: var(--bg);
            background-image: radial-gradient(circle at 50% 50%, #111 0%, #050505 100%);
            color: #fff;
            font-family: 'Rajdhani', sans-serif;
            margin: 0;
            display: flex;
            justify-content: center;
            align-items: center;
            min-height: 100vh;
            overflow-x: hidden;
        }

        .tf-container {
            width: 90%;
            max-width: 450px;
            padding: 20px;
            position: relative;
        }

        /* Techfest Style Borders */
        .tf-card {
            background: var(--card-bg);
            border: 1px solid #222;
            padding: 30px;
            border-radius: 0 30px 0 30px;
            position: relative;
            box-shadow: 0 0 50px rgba(0, 210, 255, 0.1);
        }

        .tf-card::before {
            content: '';
            position: absolute;
            top: -2px; left: -2px;
            width: 40px; height: 40px;
            border-top: 3px solid var(--primary);
            border-left: 3px solid var(--primary);
        }

        .tf-card::after {
            content: '';
            position: absolute;
            bottom: -2px; right: -2px;
            width: 40px; height: 40px;
            border-bottom: 3px solid var(--primary);
            border-right: 3px solid var(--primary);
        }

        .header {
            text-align: center;
            font-family: 'Orbitron', sans-serif;
            letter-spacing: 4px;
            margin-bottom: 30px;
        }

        .header h1 { font-size: 1.2rem; margin: 0; color: var(--primary); }
        .header p { font-size: 0.6rem; margin: 5px 0; opacity: 0.6; }

        /* Temperature Display */
        .temp-hex {
            text-align: center;
            margin: 20px 0;
            position: relative;
        }

        .temp-val {
            font-family: 'Orbitron', sans-serif;
            font-size: 4.5rem;
            color: #fff;
            text-shadow: 0 0 20px var(--primary);
        }

        .temp-unit { font-size: 1.2rem; color: var(--primary); }

        /* Power Toggle Button */
        .power-btn-container {
            display: flex;
            justify-content: center;
            margin: 30px 0;
        }

        .power-btn {
            width: 120px;
            height: 120px;
            border-radius: 50%;
            border: 4px solid #222;
            background: transparent;
            color: #444;
            cursor: pointer;
            display: flex;
            flex-direction: column;
            align-items: center;
            justify-content: center;
            transition: 0.4s;
            font-family: 'Orbitron', sans-serif;
            font-weight: bold;
            font-size: 0.8rem;
            letter-spacing: 2px;
        }

        .power-btn.active {
            border-color: var(--success);
            color: var(--success);
            box-shadow: 0 0 30px rgba(0, 255, 136, 0.3);
            background: rgba(0, 255, 136, 0.05);
        }

        /* Mode Selection */
        .mode-label { font-size: 0.7rem; color: var(--primary); letter-spacing: 2px; margin-bottom: 10px; display: block; }
        
        .mode-grid {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 10px;
            margin-bottom: 30px;
        }

        .mode-item {
            background: #111;
            border: 1px solid #222;
            padding: 12px;
            text-align: center;
            cursor: pointer;
            transition: 0.3s;
            font-size: 0.9rem;
            letter-spacing: 1px;
            border-radius: 4px;
        }

        .mode-item.selected {
            background: rgba(0, 210, 255, 0.2);
            color: var(--primary);
            border-color: var(--primary);
            box-shadow: 0 0 15px rgba(0, 210, 255, 0.2);
        }

        /* Stats bar */
        .stats {
            display: flex;
            justify-content: space-between;
            border-top: 1px solid #222;
            padding-top: 20px;
            font-size: 0.8rem;
            color: #888;
        }

        .stat-box span { display: block; color: #fff; font-weight: bold; font-size: 1rem; }

        .emergency-btn {
            width: 100%;
            background: transparent;
            border: 1px solid var(--danger);
            color: var(--danger);
            padding: 10px;
            margin-top: 20px;
            cursor: pointer;
            font-family: 'Orbitron', sans-serif;
            font-size: 0.7rem;
            letter-spacing: 2px;
            transition: 0.3s;
        }

        .emergency-btn:hover { background: var(--danger); color: #fff; }

        /* Animations */
        @keyframes pulse {
            0% { opacity: 1; text-shadow: 0 0 10px var(--primary); }
            50% { opacity: 0.5; text-shadow: 0 0 30px var(--primary); }
            100% { opacity: 1; text-shadow: 0 0 10px var(--primary); }
        }
        .heating { animation: pulse 1s infinite; color: var(--primary); }
    </style>
</head>
<body>
    <div class="tf-container">
        <div class="header">
            <h1>IRON_CORE v2.0</h1>
            <p>TECHFEST IOT INFRASTRUCTURE</p>
        </div>

        <div class="tf-card" id="mainCard">
            <div class="temp-hex">
                <div class="temp-val" id="temp">25<span class="temp-unit">°C</span></div>
                <div id="phase" style="font-size: 0.8rem; letter-spacing: 2px; color: #555;">SYSTEM_READY</div>
            </div>

            <div class="power-btn-container">
                <button id="toggleBtn" class="power-btn" onclick="togglePower()">
                    <span id="pwrText">START</span>
                </button>
            </div>

            <span class="mode-label">SELECT_FABRIC_PROTOCOL</span>
            <div class="mode-grid">
                <div class="mode-item" id="m0" onclick="selectMode('nylon', 0)">NYLON</div>
                <div class="mode-item" id="m1" onclick="selectMode('poly', 1)">POLYESTER</div>
                <div class="mode-item" id="m2" onclick="selectMode('silk', 2)">SILK</div>
                <div class="mode-item" id="m3" onclick="selectMode('wool', 3)">WOOL</div>
                <div class="mode-item selected" id="m4" onclick="selectMode('cotton', 4)">COTTON</div>
                <div class="mode-item" id="m5" onclick="selectMode('linen', 5)">LINEN</div>
            </div>

            <div class="stats">
                <div class="stat-box">TIMER<span id="timer">00:00</span></div>
                <div class="stat-box" style="text-align: right;">PROTOCOL<span id="activeMode">COTTON</span></div>
            </div>

            <button class="emergency-btn" onclick="emergency()">EMERGENCY_KILL</button>
        </div>
    </div>

    <script>
        let ironIsOn = false;

        async function selectMode(slug, idx) {
            if(ironIsOn) return; // Lock selection while iron is running
            await fetch('/mode/' + slug);
            const items = document.querySelectorAll('.mode-item');
            items.forEach(i => i.classList.remove('selected'));
            document.getElementById('m' + idx).classList.add('selected');
            document.getElementById('activeMode').innerText = document.getElementById('m' + idx).innerText;
        }

        async function togglePower() {
            const endpoint = ironIsOn ? '/off' : '/on';
            await fetch(endpoint);
        }

        async function emergency() {
            await fetch('/emergency');
        }

        async function update() {
            try {
                const res = await fetch('/status');
                const data = await res.json();
                
                document.getElementById('temp').innerHTML = data.estimatedTemp + '<span class="temp-unit">°C</span>';
                
                const pwrBtn = document.getElementById('toggleBtn');
                const pwrText = document.getElementById('pwrText');
                
                ironIsOn = data.ironState === 'ON';

                if(ironIsOn) {
                    pwrBtn.classList.add('active');
                    pwrText.innerText = 'STOP';
                    // Visual lock for modes
                    document.querySelectorAll('.mode-item').forEach(el => el.style.opacity = "0.3");
                } else {
                    pwrBtn.classList.remove('active');
                    pwrText.innerText = 'START';
                    document.querySelectorAll('.mode-item').forEach(el => el.style.opacity = "1");
                }

                document.getElementById('phase').innerText = data.phase.toUpperCase();
                if(data.phase === "Heating Phase") {
                    document.getElementById('phase').classList.add('heating');
                } else {
                    document.getElementById('phase').classList.remove('heating');
                }

                let m = Math.floor(data.remainingTime / 60);
                let s = data.remainingTime % 60;
                document.getElementById('timer').innerText = `${m.toString().padStart(2,'0')}:${s.toString().padStart(2,'0')}`;

                if(data.emergency) {
                    document.body.style.background = "#200";
                    document.getElementById('phase').innerText = "FATAL_ERROR_KILLSWITCH";
                    pwrBtn.style.borderColor = "red";
                }
            } catch(e) {}
        }

        setInterval(update, 1000);
    </script>
</body>
</html>
)=====";

// --- API HANDLERS ---

void handleStatus() {
    String stateStr = ironOn ? "ON" : "OFF";
    String phaseStr = "";
    if (emergencyStopped) phaseStr = "Emergency Locked";
    else if (!ironOn) phaseStr = "System Ready";
    else if (currentPhase == HEATING) phaseStr = "Heating Phase";
    else if (currentPhase == MAINTAINING) phaseStr = "Maintaining Temp";

    long remaining = 0;
    unsigned long now = millis();
    if (ironOn) {
        if (currentPhase == HEATING) {
            remaining = (modes[currentModeIdx].initialHeatingTime) - ((now - phaseStartTime) / 1000);
        } else {
            remaining = (AUTO_SHUTOFF_LIMIT - (now - autoShutoffStart)) / 1000;
        }
    }
    if (remaining < 0) remaining = 0;

    String json = "{";
    json += "\"ironState\":\"" + stateStr + "\",";
    json += "\"phase\":\"" + phaseStr + "\",";
    json += "\"remainingTime\":" + String(remaining) + ",";
    json += "\"estimatedTemp\":" + String(estimatedTemp) + ",";
    json += "\"emergency\":" + String(emergencyStopped ? "true" : "false");
    json += "}";
    server.send(200, "application/json", json);
}

void turnOn() {
    if (emergencyStopped || ironOn) return;
    ironOn = true;
    currentPhase = HEATING;
    phaseStartTime = millis();
    autoShutoffStart = millis();
    digitalWrite(STATUS_LED, HIGH);
    // Buzzer startup sound
    digitalWrite(BUZZER_PIN, HIGH); delay(150); digitalWrite(BUZZER_PIN, LOW);
}

void turnOff() {
    ironOn = false;
    currentPhase = IDLE;
    relayState = LOW;
    digitalWrite(STATUS_LED, LOW);
    digitalWrite(RELAY_PIN, LOW);
}

// --- SETUP ---

void setup() {
    Serial.begin(115200);
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    pinMode(STATUS_LED, OUTPUT);
    digitalWrite(RELAY_PIN, LOW); 

    WiFi.softAP(ssid, password);
    
    server.on("/", [](){ server.send(200, "text/html", INDEX_HTML); });
    server.on("/status", handleStatus);
    server.on("/on", [](){ turnOn(); server.send(200); });
    server.on("/off", [](){ turnOff(); server.send(200); });
    server.on("/emergency", [](){ emergencyStopped = true; turnOff(); server.send(200); });
    
    server.on("/mode/nylon", [](){ currentModeIdx = 0; server.send(200); });
    server.on("/mode/poly", [](){ currentModeIdx = 1; server.send(200); });
    server.on("/mode/silk", [](){ currentModeIdx = 2; server.send(200); });
    server.on("/mode/wool", [](){ currentModeIdx = 3; server.send(200); });
    server.on("/mode/cotton", [](){ currentModeIdx = 4; server.send(200); });
    server.on("/mode/linen", [](){ currentModeIdx = 5; server.send(200); });

    server.begin();
}

void loop() {
    server.handleClient();
    unsigned long now = millis();

    if (ironOn && !emergencyStopped) {
        // Auto shutoff logic
        if (now - autoShutoffStart > AUTO_SHUTOFF_LIMIT) { turnOff(); return; }

        FabricMode& m = modes[currentModeIdx];
        if (currentPhase == HEATING) {
            relayState = HIGH;
            float progress = (float)(now - phaseStartTime) / (m.initialHeatingTime * 1000.0);
            estimatedTemp = 25 + (int)(progress * (m.targetTemp - 25));
            
            if (now - phaseStartTime >= (m.initialHeatingTime * 1000)) {
                currentPhase = MAINTAINING;
                cycleStartTime = now;
                estimatedTemp = m.targetTemp;
                // Heating complete buzzer alert
                digitalWrite(BUZZER_PIN, HIGH); delay(200); digitalWrite(BUZZER_PIN, LOW);
            }
        } 
        else if (currentPhase == MAINTAINING) {
            unsigned long cycleElapsed = (now - cycleStartTime) % ((m.dutyOn + m.dutyOff) * 1000);
            if (cycleElapsed < (m.dutyOn * 1000)) {
                relayState = HIGH;
                if(estimatedTemp < m.targetTemp + 3) estimatedTemp++;
            } else {
                relayState = LOW;
                if(estimatedTemp > m.targetTemp - 3) estimatedTemp--;
            }
        }
    } else {
        relayState = LOW;
        // Gradual cooling estimation
        static unsigned long lastCool = 0;
        if (now - lastCool > 3000 && estimatedTemp > 25) { 
            estimatedTemp--; 
            lastCool = now; 
        }
    }

    digitalWrite(RELAY_PIN, relayState);
    delay(50);
}