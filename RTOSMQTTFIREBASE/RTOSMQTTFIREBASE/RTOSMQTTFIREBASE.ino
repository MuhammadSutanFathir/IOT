/* ESP32 RTOS-based IoT controller + MQTT (HiveMQ public broker)
    Sensors: Ultrasonic, Flame (digital), LDR (ADC), MQ7 (ADC), PIR (digital), DHT11
    Actuators: Relay Buzzer, Relay Fan, LED direct, Servo, LCD (I2C)
    Architecture: FreeRTOS tasks + mutex for shared state
    MQTT Broker: broker.hivemq.com:1883
    Topics (publish):
      kelompok6/ultrasonic
      kelompok6/flame
      kelompok6/mq7
      kelompok6/ldr
      kelompok6/pir
      kelompok6/dht/temp
      kelompok6/dht/hum
      kelompok6/relay/fan
      kelompok6/relay/lamp
      kelompok6/sensors   (JSON combined snapshot)
*/
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include "DHT.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include <WiFi.h>
#include <PubSubClient.h>

// =============================
// PIN AKTUATOR (sama seperti yang kamu berikan)
// =============================
#define PIN_RELAY_BUZZER 23
#define PIN_RELAY_KIPAS  19
#define PIN_LED_DIRECT   33
#define PIN_SERVO        13

// =============================
// PIN SENSOR (sama seperti yang kamu berikan)
// =============================
#define PIN_TRIG   14
#define PIN_ECHO   12
#define PIN_FLAME  27
#define PIN_LDR    35
#define PIN_MQ7    32
#define PIN_PIR    25

#define PIN_DHT    26
#define DHTTYPE    DHT11

// =============================
// FIREBASE CONFIG
// =============================
#define API_KEY "AIzaSyAphAPE4waCiJM7-GDgpGyDgn2XSThV2jE"
#define FIREBASE_PROJECT_ID "smarthome-176f9"
#define USER_EMAIL "nabillapasha66@gmail.com"
#define USER_PASSWORD "bile12345"

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;


// =============================
// OBJEK PERIPHERAL
// =============================
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo myServo;
DHT dht(PIN_DHT, DHTTYPE);

// =============================
// SHARED DATA STRUCTURES (Dihapus SystemConfig_t & ControllerLastState)
// =============================
typedef struct {
    long ultrasonic_cm;
    int flame;       // digitalRead (active low in reading code)
    int ldr_raw;     // analogRead
    int mq7_raw;     // analogRead
    int pir;         // digitalRead
    float temp_c;
    float humidity;
    bool dhtOK;
} SensorData_t;

typedef struct {
    bool flameActive;
    bool coHigh;
    bool pirDetected;
    bool ultrasonicNear;
    bool ldrDark;
    bool tempHigh;
    TickType_t buzzerUntil;
    TickType_t buzzerPulseUntil;
    int servoPos;
    char lcdLine0[17];
    char lcdLine1[17];
} ActuatorCmd_t;

// Dihapus: SystemConfig_t
// Dihapus: ControllerLastState

static SensorData_t g_sensors;
static ActuatorCmd_t g_cmds;
// Dihapus: static SystemConfig_t g_config;
// Dihapus: ControllerLastState lastState;
SemaphoreHandle_t xStateMutex = NULL;

// =============================
// MQTT CONFIG
// =============================
const char* WIFI_SSID = "OMARIAH";
const char* WIFI_PASSWORD = "DHIMASOCTO21";

const char* mqtt_server = "mqtt-dashboard.com";
const int mqtt_port = 1883;

WiFiClient espClient;
PubSubClient mqttClient(espClient);

const char* TOPIC_ULTRA = "kelompok6/ultrasonic";
const char* TOPIC_FLAME = "kelompok6/flame";
const char* TOPIC_MQ7   = "kelompok6/mq7";
const char* TOPIC_LDR   = "kelompok6/ldr";
const char* TOPIC_PIR   = "kelompok6/pir";
const char* TOPIC_DHT_T = "kelompok6/dht/temp";
const char* TOPIC_DHT_H = "kelompok6/dht/hum";
const char* TOPIC_RELAY_FAN = "kelompok6/relay/fan";
const char* TOPIC_RELAY_LAMP = "kelompok6/relay/lamp";
const char* TOPIC_SENSORS = "kelompok6/sensors";

// Dihapus: Topik langganan control SUB_FAN, SUB_LAMP, SUB_SENSOR_PREFIX

// =============================
// UTILITY: NON-FLICKER LCD (thread-safe via task using copy)
// =============================
String lcdLine1Cur = "";
String lcdLine2Cur = "";

void setLCDLocal(int row, const char *text) {
    if (row == 0) {
        if (String(text) != lcdLine1Cur) {
            lcdLine1Cur = String(text);
            lcd.setCursor(0, 0);
            lcd.print("                ");
            lcd.setCursor(0, 0);
            lcd.print(text);
        }
    } else {
        if (String(text) != lcdLine2Cur) {
            lcdLine2Cur = String(text);
            lcd.setCursor(0, 1);
            lcd.print("                ");
            lcd.setCursor(0, 1);
            lcd.print(text);
        }
    }
}

// =============================
// ULTRASONIC HELPER
// =============================
long readUltrasonicCM_once() {
    digitalWrite(PIN_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);

    long dur = pulseIn(PIN_ECHO, HIGH, 30000); // 30ms timeout
    if (dur == 0) return -1;
    return dur / 58;
}

// =============================
// TASKS (SensorTask, LogicTask, ActuatorTask, DisplayTask, SerialTask)
// =============================

// SensorTask: read all sensors periodically and write to g_sensors
void SensorTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(200); // 200ms sensor read
    for (;;) {
        SensorData_t local;
        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            local = g_sensors;
            // Dihapus: SystemConfig_t cfg = g_config;
            xSemaphoreGive(xStateMutex);

            // Semua sensor sekarang selalu dibaca (tidak ada lagi cfg.enableXXX)
            long u = readUltrasonicCM_once();
            local.ultrasonic_cm = u;
            
            local.flame = !digitalRead(PIN_FLAME);
            local.ldr_raw = analogRead(PIN_LDR);
            local.mq7_raw = analogRead(PIN_MQ7);
            local.pir = digitalRead(PIN_PIR);

            float t = dht.readTemperature();
            float h = dht.readHumidity();
            local.temp_c = t;
            local.humidity = h;
            local.dhtOK = !(isnan(t) || isnan(h));
            
            // Dihapus: else { local.dhtOK = false; }

            if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                g_sensors = local;
                xSemaphoreGive(xStateMutex);
            }
        }
        vTaskDelay(xDelay);
    }
}

// LogicTask
void LogicTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(100);
    const int MQ7_THRESHOLD = 2000;
    const int LDR_THRESHOLD = 1000;
    const float TEMP_THRESHOLD = 35.0; // Ambil nilai yang sama dari ActuatorTask
    const TickType_t FLAME_BUZZER_MS = pdMS_TO_TICKS(10000);
    const TickType_t ULTRA_PULSE_MS = pdMS_TO_TICKS(120);

    for (;;) {
        SensorData_t s;
        // Dihapus: SystemConfig_t cfg;
        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s = g_sensors;
            // Dihapus: cfg = g_config;
            xSemaphoreGive(xStateMutex);
        } else {
            vTaskDelay(xDelay);
            continue;
        }

        ActuatorCmd_t cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.servoPos = 0;
        strcpy(cmd.lcdLine0, ""); strcpy(cmd.lcdLine1, "");

        TickType_t now = xTaskGetTickCount();

        // Logika Aktuator (Flame, CO, PIR, Ultrasonic, LDR, Temp)
        if (s.flame == HIGH) { // Logika api
            cmd.flameActive = true;
            cmd.buzzerUntil = now + FLAME_BUZZER_MS;
            strncpy(cmd.lcdLine0, "API TERDETEKSI", 16);
        }
        else if (s.mq7_raw > MQ7_THRESHOLD) { // Logika CO Tinggi
            cmd.coHigh = true;
            strncpy(cmd.lcdLine0, "CO TINGGI!!", 16);
        }
        else if (s.pir == 1) { // Logika PIR
            cmd.pirDetected = true;
            cmd.servoPos = 90;
            strncpy(cmd.lcdLine0, "Gerakan Terdeteksi", 16);
        } else {
            cmd.pirDetected = false;
            cmd.servoPos = 0;
            strncpy(cmd.lcdLine0, "Tidak Ada Gerakan", 16);
        }

        if (s.ultrasonic_cm > 0 && s.ultrasonic_cm < 10) { // Logika Ultrasonic
            cmd.ultrasonicNear = true;
            cmd.buzzerPulseUntil = now + ULTRA_PULSE_MS;
        } else {
            cmd.ultrasonicNear = false;
        }

        cmd.ldrDark = (s.ldr_raw < LDR_THRESHOLD); // Logika LDR
        
        if (s.dhtOK) { // Logika DHT
            char buf[17];
            snprintf(buf, sizeof(buf), "T:%.1f H:%.0f", s.temp_c, s.humidity);
            strncpy(cmd.lcdLine1, buf, 16);
            cmd.tempHigh = (s.temp_c > TEMP_THRESHOLD);
        } else {
            strncpy(cmd.lcdLine1, "DHT ERR", 16);
            cmd.tempHigh = false;
        }

        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            // Jaga agar buzzer yang lebih lama tetap berlaku
            if (g_cmds.buzzerUntil > cmd.buzzerUntil) cmd.buzzerUntil = g_cmds.buzzerUntil;
            if (g_cmds.buzzerPulseUntil > cmd.buzzerPulseUntil) cmd.buzzerPulseUntil = g_cmds.buzzerPulseUntil;
            g_cmds = cmd;
            xSemaphoreGive(xStateMutex);
        }

        vTaskDelay(xDelay);
    }
}

// ActuatorTask
void ActuatorTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(50);
    TickType_t now;
    for (;;) {
        ActuatorCmd_t localCmd;
        // Dihapus: SystemConfig_t cfg;
        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            localCmd = g_cmds;
            // Dihapus: cfg = g_config;
            xSemaphoreGive(xStateMutex);
        } else {
            vTaskDelay(xDelay);
            continue;
        }

        now = xTaskGetTickCount();

        // BUZZER LOGIC
        bool buzzerOn = false;
        if (localCmd.buzzerUntil > now) {
            buzzerOn = true;
        } else {
            if (localCmd.coHigh) {
                uint32_t t = (millis() % 600);
                if (t < 150) buzzerOn = true;
            } else {
                if (localCmd.buzzerPulseUntil > now) buzzerOn = true;
            }
        }
        digitalWrite(PIN_RELAY_BUZZER, buzzerOn ? LOW : HIGH);

        // FAN LOGIC (Hanya mode AUTO/sensor)
        bool fanOn = false;
        if (localCmd.flameActive) fanOn = true;
        if (localCmd.coHigh) fanOn = true;
        if (localCmd.tempHigh) fanOn = true;
        // Dihapus: if (!cfg.fanAuto) { fanOn = cfg.fanManualState; }
        digitalWrite(PIN_RELAY_KIPAS, fanOn ? LOW : HIGH); // active LOW

        // LAMP LOGIC (Hanya mode AUTO/sensor)
        bool ledState = localCmd.ldrDark ? HIGH : LOW;
        // Dihapus: if (!cfg.lampAuto) ledState = cfg.lampManualState ? HIGH : LOW;
        digitalWrite(PIN_LED_DIRECT, ledState);

        // SERVO LOGIC
        myServo.write(localCmd.servoPos);

        vTaskDelay(xDelay);
    }
}

// DisplayTask
void DisplayTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(150);
    ActuatorCmd_t localCmd;
    for (;;) {
        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            localCmd = g_cmds;
            xSemaphoreGive(xStateMutex);
        } else {
            vTaskDelay(xDelay);
            continue;
        }
        setLCDLocal(0, localCmd.lcdLine0);
        setLCDLocal(1, localCmd.lcdLine1);
        vTaskDelay(xDelay);
    }
}

// SerialTask: prints JSON output periodically
void SerialTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(500);
    SensorData_t s;
    // Dihapus: SystemConfig_t cfg;
    for (;;) {
        if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s = g_sensors;
            // Dihapus: cfg = g_config;
            xSemaphoreGive(xStateMutex);
        } else {
            vTaskDelay(xDelay);
            continue;
        }

        Serial.print("{\"ultrasonic_cm\":"); Serial.print(s.ultrasonic_cm);
        Serial.print(",\"flame\":");          Serial.print(s.flame);
        Serial.print(",\"ldr_raw\":");        Serial.print(s.ldr_raw);
        Serial.print(",\"mq7_raw\":");        Serial.print(s.mq7_raw);
        Serial.print(",\"pir\":");            Serial.print(s.pir);
        Serial.print(",\"temp_c\":");         Serial.print(s.temp_c);
        Serial.print(",\"humidity\":");       Serial.print(s.humidity);
        Serial.print(",\"dhtOK\":");          Serial.print(s.dhtOK ? "true" : "false");
        // Dihapus: lampMode/Manual dan fanMode/Manual
        Serial.println("}");
        vTaskDelay(xDelay);
    }
}

// Dihapus: SerialCommandTask

// =============================
// MQTT: helper functions
// =============================
void mqttPublishSensorSnapshot() {
    // grab snapshot
    SensorData_t s;
    ActuatorCmd_t a;
    if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s = g_sensors;
        a = g_cmds;
        xSemaphoreGive(xStateMutex);
    } else {
        return;
    }

    // individual publishes
    char buf[128];

    // Ultrasonic
    snprintf(buf, sizeof(buf), "%ld", s.ultrasonic_cm);
    mqttClient.publish(TOPIC_ULTRA, buf);

    // Flame
    snprintf(buf, sizeof(buf), "%d", s.flame);
    mqttClient.publish(TOPIC_FLAME, buf);

    // MQ7
    snprintf(buf, sizeof(buf), "%d", s.mq7_raw);
    mqttClient.publish(TOPIC_MQ7, buf);

    // LDR
    snprintf(buf, sizeof(buf), "%d", s.ldr_raw);
    mqttClient.publish(TOPIC_LDR, buf);

    // PIR
    snprintf(buf, sizeof(buf), "%d", s.pir);
    mqttClient.publish(TOPIC_PIR, buf);

    // DHT
    if (s.dhtOK) {
        snprintf(buf, sizeof(buf), "%.1f", s.temp_c);
        mqttClient.publish(TOPIC_DHT_T, buf);
        snprintf(buf, sizeof(buf), "%.1f", s.humidity);
        mqttClient.publish(TOPIC_DHT_H, buf);
    } else {
        mqttClient.publish(TOPIC_DHT_T, "NaN");
        mqttClient.publish(TOPIC_DHT_H, "NaN");
    }

    // Relay states (read actual pins)
    int fanPinState = digitalRead(PIN_RELAY_KIPAS);
    int lampPinState = digitalRead(PIN_LED_DIRECT);
    // Convert to "ON"/"OFF" logic used in ActuatorTask (active LOW for fan relay)
    bool fanOn = (fanPinState == LOW);
    bool lampOn = (lampPinState == HIGH);

    mqttClient.publish(TOPIC_RELAY_FAN, fanOn ? "ON" : "OFF");
    mqttClient.publish(TOPIC_RELAY_LAMP, lampOn ? "ON" : "OFF");

    // Combined JSON snapshot
    // {"ultrasonic":xx,"flame":0|1,"mq7":nn,"ldr":nn,"pir":0|1,"temp":x.x,"hum":x.x}
    char jsonBuf[256];
    if (s.dhtOK) {
        snprintf(jsonBuf, sizeof(jsonBuf),
            "{\"ultrasonic\":%ld,\"flame\":%d,\"mq7\":%d,\"ldr\":%d,\"pir\":%d,\"temp\":%.1f,\"hum\":%.1f}",
            s.ultrasonic_cm, s.flame, s.mq7_raw, s.ldr_raw, s.pir, s.temp_c, s.humidity);
    } else {
        snprintf(jsonBuf, sizeof(jsonBuf),
            "{\"ultrasonic\":%ld,\"flame\":%d,\"mq7\":%d,\"ldr\":%d,\"pir\":%d,\"temp\":null,\"hum\":null}",
            s.ultrasonic_cm, s.flame, s.mq7_raw, s.ldr_raw, s.pir);
    }
    mqttClient.publish(TOPIC_SENSORS, jsonBuf);
}

// MQTT callback - handle control messages
// Dihapus: Seluruh fungsi mqttCallback (tidak ada lagi kontrol MQTT)
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    // Fungsi ini kosong karena semua logika kontrol sudah dihapus
}


// MQTT reconnect
void mqttReconnect() {
    // Ensure WiFi connected first
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    while (!mqttClient.connected()) {
        Serial.print("Attempting MQTT connection...");
        String clientId = "ESP32Client-";
        clientId += String((uint32_t)esp_random(), HEX);
        if (mqttClient.connect(clientId.c_str())) {
            Serial.println("connected to MQTT broker");
            
        } else {
            Serial.print("failed, rc=");
            Serial.print(mqttClient.state());
            Serial.println(" try again in 2s");
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
}

// MQTT Task - keep connection + publish periodically
void MQTTTask(void *param) {
    (void)param;
    const TickType_t xDelay = pdMS_TO_TICKS(500); // client.loop frequent
    unsigned long lastPublish = 0;
    const unsigned long PUBLISH_INTERVAL = 2000; // publish every 2s

    mqttClient.setServer(mqtt_server, mqtt_port);
    mqttClient.setCallback(mqttCallback);

    // ensure WiFi
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // initial connect attempt
    mqttReconnect();

    for (;;) {
        if (!mqttClient.connected()) {
            mqttReconnect();
        }
        mqttClient.loop();

        unsigned long now = millis();
        if (now - lastPublish >= PUBLISH_INTERVAL) {
            lastPublish = now;
            mqttPublishSensorSnapshot();
        }

        vTaskDelay(xDelay);
    }
}
String formatTime(time_t rawTime) {
    struct tm *timeinfo = localtime(&rawTime);

    char buffer[25];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeinfo);
    return String(buffer);
}

void sendSensorData() {
    SensorData_t s;
    if (xSemaphoreTake(xStateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s = g_sensors;
        xSemaphoreGive(xStateMutex);
    }

    FirebaseJson json;
    json.set("fields/ultrasonic_cm/doubleValue", (double)s.ultrasonic_cm);
    json.set("fields/flame/integerValue", s.flame);
    json.set("fields/ldr_raw/integerValue", s.ldr_raw);
    json.set("fields/mq7_raw/integerValue", s.mq7_raw);
    json.set("fields/pir/integerValue", s.pir);
    json.set("fields/temp_c/doubleValue", s.dhtOK ? (double)s.temp_c : -1);
    json.set("fields/humidity/doubleValue", s.dhtOK ? (double)s.humidity : -1);

    time_t now = time(nullptr);
    String waktuString = formatTime(now);
    json.set("fields/timestamp/stringValue", waktuString);

    Firebase.Firestore.createDocument(&fbdo, FIREBASE_PROJECT_ID, "(default)",
        "sensors_data", json.raw());
}




void FirestoreTask(void *param) {
    const TickType_t delay = pdMS_TO_TICKS(20000); // setiap 20 detik
    for (;;) {
        if (Firebase.ready()) {
            sendSensorData();        // sensor     // lamp & fan
        }
        vTaskDelay(delay);
    }
}



// =============================
// SETUP (create tasks, init pins, wifi)
// =============================
void setup() {
    Serial.begin(115200);
    delay(10);

    // pins
    pinMode(PIN_RELAY_BUZZER, OUTPUT);
    digitalWrite(PIN_RELAY_BUZZER, HIGH); // BUZZER OFF (active LOW)

    pinMode(PIN_RELAY_KIPAS, OUTPUT);
    digitalWrite(PIN_RELAY_KIPAS, HIGH);  // FAN OFF (active LOW)

    pinMode(PIN_LED_DIRECT, OUTPUT);
    digitalWrite(PIN_LED_DIRECT, LOW);

    pinMode(PIN_TRIG, OUTPUT);
    pinMode(PIN_ECHO, INPUT);
    pinMode(PIN_FLAME, INPUT);
    pinMode(PIN_PIR, INPUT);

    myServo.attach(PIN_SERVO);
    myServo.write(0);

    dht.begin();
    Wire.begin(21, 22);
    lcd.init();
    lcd.backlight();

    // initialize shared state
    memset(&g_sensors, 0, sizeof(g_sensors));
    memset(&g_cmds, 0, sizeof(g_cmds));
    strncpy(g_cmds.lcdLine0, "System Ready", 16);
    strncpy(g_cmds.lcdLine1, "", 16);

    // Dihapus: default config g_config
    // Semua sensor sekarang dianggap aktif (true) dan mode kipas/lampu hanya "Auto"

    // create mutex
    xStateMutex = xSemaphoreCreateMutex();
    if (xStateMutex == NULL) {
        Serial.println("Mutex create failed!");
        while (1) { vTaskDelay(pdMS_TO_TICKS(1000)); }
    }

    // Connect to WiFi (blocking until connected)
    Serial.print("Connecting to WiFi ");
    Serial.print(WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print(".");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    Serial.println();
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());

    // Sync time GMT+7 (WIB)
    configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");

    // Tunggu hingga waktu valid
    Serial.print("Waiting for NTP time");
    while (time(nullptr) < 100000) {
        Serial.print(".");
        delay(500);
    }
    Serial.println("\nTime synchronized!");
    // =============================
    // FIREBASE INIT
    // =============================
    config.api_key = API_KEY;
    auth.user.email = USER_EMAIL;
    auth.user.password = USER_PASSWORD;
    config.token_status_callback = tokenStatusCallback;

    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);

    Serial.println("Firebase ready!");

    // Create tasks
    xTaskCreatePinnedToCore(SensorTask, "SensorTask", 4096, NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(LogicTask, "LogicTask", 4096, NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(ActuatorTask, "ActuatorTask", 4096, NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(DisplayTask, "DisplayTask", 4096, NULL, 1, NULL, 1);
    xTaskCreatePinnedToCore(SerialTask, "SerialTask", 4096, NULL, 1, NULL, 1);
    // Dihapus: SerialCommandTask
    // MQTT task
    xTaskCreatePinnedToCore(MQTTTask, "MQTTTask", 8192, NULL, 1, NULL, 1);
    xTaskCreatePinnedToCore(FirestoreTask, "FirestoreTask", 7000, NULL, 1, NULL, 1);
    // Dihapus: ControllerSyncTask


    // initial LCD write
    setLCDLocal(0, g_cmds.lcdLine0);
    setLCDLocal(1, g_cmds.lcdLine1);

    Serial.println("RTOS system started.");
    // Dihapus: daftar perintah serial
    Serial.println("MQTT: publishing to mqtt-dashboard.com on topics:");
    Serial.println(TOPIC_SENSORS);
}

// =============================
// MAIN LOOP (not used — tasks handle everything)
// =============================
void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}