#include "arduino_secrets.h"
#include "thingProperties.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <time.h>

// ===============================
// SENSORES
// ===============================
#define SDA_PIN 32
#define SCL_PIN 33
Adafruit_BME280 bme;
bool bmeOk = false;

// ===============================
// IDENTIFICACION
// ===============================
const String ESTACION = "ESP32-WOKWI-01";
const String ORIGEN = "fisico_bme280";

// ===============================
// THINGSPEAK
// ===============================
const String TS_URL = "https://api.thingspeak.com/update";
const String TS_KEY = "TU_WRITE_API_KEY";

// ===============================
// SUPABASE
// ===============================
const String SUPA_URL = "https://TU_PROYECTO.supabase.co/rest/v1/datos_sensor";
const String SUPA_KEY = "TU_PUBLISHABLE_KEY";

// ===============================
// FIREBASE
// ===============================
const char* FB_API_KEY = "TU_FIREBASE_WEB_API_KEY";
const String FB_URL = "https://TU_PROYECTO-default-rtdb.firebaseio.com";
String idToken = "";
unsigned long tokenTime = 0;

// ===============================
// TEMPORIZADOR
// ===============================
unsigned long ultimoEnvio = 0;
const unsigned long INTERVALO = 20000;
bool horaLista = false;

// ===============================
// CONFIGURACION
// ===============================
void setup() {
  Serial.begin(115200);
  delay(1500);

  Wire.begin(SDA_PIN, SCL_PIN);
  bmeOk = bme.begin(0x76, &Wire);
  if (!bmeOk) {
    bmeOk = bme.begin(0x77, &Wire);
  }
  Serial.println(bmeOk ? "BME280 detectado" : "No se encontro el BME280");

  // Conexion Wi-Fi explicita (espera maximo 20 segundos)
  Serial.println("Conectando a Wi-Fi...");
  WiFi.begin("Wokwi-GUEST", "");
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi conectado");
  } else {
    Serial.println("\nSin WiFi: se omiten los envios HTTP");
  }

  // Arduino Cloud
  initProperties();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();
}

// ===============================
// CICLO PRINCIPAL
// ===============================
void loop() {
  ArduinoCloud.update();

  // Hora por NTP una sola vez, cuando ya hay Wi-Fi
       if (WiFi.status() == WL_CONNECTED && !horaLista) {
      configTime(-5 * 3600, 0, "pool.ntp.org");
      struct tm t;
      if (getLocalTime(&t, 5000)) {
        horaLista = true;
      }
    }
      if (millis() - ultimoEnvio < INTERVALO) return;
  ultimoEnvio = millis();

  float t = bme.readTemperature();
  float h = bme.readHumidity();
  float p = bme.readPressure() / 100.0;   // Pa a hPa

  if (isnan(t) || isnan(h) || isnan(p)) {
    Serial.println("Error leyendo BME280");
    return;
  }

  // Variables de Arduino Cloud (se actualizan en el dashboard)
  temperatura = t;
  humedad = h;
  presion = p;

  String hora = obtenerHora();

  Serial.println("====================");
  Serial.print("Temperatura: "); Serial.println(t);
  Serial.print("Humedad: ");     Serial.println(h);
  Serial.print("Presion: ");     Serial.println(p);
  Serial.print("Hora: ");        Serial.println(hora);

  if (WiFi.status() == WL_CONNECTED) {
    enviarThingSpeak(t, h, p);
    enviarSupabase(t, h, p);
    if (idToken.length() == 0 || millis() - tokenTime > 50UL * 60UL * 1000UL) {
      obtenerToken();
    }
    if (idToken.length() > 0) {
      enviarFirebase(t, h, p, hora);
    }
  } else {
    Serial.println("WiFi desconectado");
  }
}

// ===============================
// HORA NTP
// ===============================
String obtenerHora() {
  struct tm t;
  if (!getLocalTime(&t, 2000)) return "sin_hora";
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &t);
  return String(buf);
}

// ===============================
// THINGSPEAK (3 campos)
// ===============================
void enviarThingSpeak(float t, float h, float p) {
  WiFiClientSecure client;
  client.setInsecure();   // solo para simulacion en Wokwi

  HTTPClient http;
  String url = TS_URL + "?api_key=" + TS_KEY +
               "&field1=" + String(t, 2) +
               "&field2=" + String(h, 2) +
               "&field3=" + String(p, 2);
  http.begin(client, url);
  int code = http.GET();
  Serial.print("ThingSpeak HTTP: ");
  Serial.println(code);
  http.end();
}

// ===============================
// SUPABASE (incluye presion)
// ===============================
void enviarSupabase(float t, float h, float p) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, SUPA_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", SUPA_KEY);
  http.addHeader("Prefer", "return=minimal");

  String json = "{\"id_sensor\":\"" + ESTACION +
                "\",\"temperatura\":" + String(t, 2) +
                ",\"humedad\":" + String(h, 2) +
                ",\"presion\":" + String(p, 2) + "}";

  int code = http.POST(json);
  Serial.print("Supabase HTTP: ");
  Serial.println(code);
  http.end();
}

// ===============================
// FIREBASE: LOGIN ANONIMO
// ===============================
bool obtenerToken() {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  String url = "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=" + String(FB_API_KEY);
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  int code = http.POST("{\"returnSecureToken\":true}");
  if (code != 200) {
    Serial.print("Error login anonimo: ");
    Serial.println(code);
    http.end();
    return false;
  }

  String body = http.getString();
  http.end();

    int i = body.indexOf("\"idToken\"");
  if (i < 0) {
    Serial.println("Respuesta de Firebase sin idToken");
    return false;
  }
  i = body.indexOf("\"", i + 9) + 1;
  int j = body.indexOf("\"", i);
  idToken = body.substring(i, j);
  tokenTime = millis();
  Serial.println("Sesion Firebase iniciada");
  return true;
}

// ===============================
// FIREBASE: ULTIMA + HISTORIAL
// ===============================
void enviarFirebase(float t, float h, float p, String hora) {
  String json = "{\"temperatura\":" + String(t, 2) +
                ",\"humedad\":" + String(h, 2) +
                ",\"presion\":" + String(p, 2) +
                ",\"fecha_hora\":\"" + hora + "\"" +
                ",\"origen\":\"" + ORIGEN + "\"}";

  String base = FB_URL + "/estaciones/" + ESTACION;
  enviarRTDB("PUT", base + "/ultima.json?auth=" + idToken, json);
  enviarRTDB("POST", base + "/historial.json?auth=" + idToken, json);
}

void enviarRTDB(const char* metodo, String url, String json) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  int code = (strcmp(metodo, "PUT") == 0) ? http.PUT(json) : http.POST(json);
  Serial.print(metodo);
  Serial.print(" Firebase HTTP: ");
  Serial.println(code);
  http.end();
}
