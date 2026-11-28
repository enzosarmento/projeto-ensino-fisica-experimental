/*
 * Experimento: Bancada Multissensores (Luminosidade, Distancia e IMU)
 * Plataforma:  ESP32 + BH1750 (I2C) + MPU6050 (I2C) + HC-SR04 (Ultrassonico)
 *
 * Pinagem padrao:
 *   - Barramento I2C (BH1750 em 0x23 e MPU6050 em 0x68):
 *       SDA -> GPIO 21 | SCL -> GPIO 22
 *   - Sensor Ultrassonico HC-SR04:
 *       TRIG -> GPIO 19 | ECHO -> GPIO 18
 *       ATENCAO: Se o HC-SR04 for alimentado em 5 V, use divisor resistivo
 *       no pino ECHO (ex.: 1 kOhm + 2 kOhm) para reduzir o retorno para 3,3 V.
 *
 * Rede Wi-Fi (Access Point) e WebSocket:
 *   - SSID:  sensores-fisica-experimental
 *   - Senha: teste123
 *   - Painel Web: http://192.168.4.1
 *   - WebSocket:  ws://192.168.4.1/ws
 */

#include <math.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <Wire.h>
#include <BH1750.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

#include "pagina_web.h"

const char* ssid = "sensores-fisica-experimental";
const char* password = "teste123";

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

#define TRIG_PIN 19
#define ECHO_PIN 18

BH1750 lightMeter;
Adafruit_MPU6050 mpu;

bool bh1750Ok = false;
bool mpuOk = false;

unsigned long ultimoEnvioWS = 0;
unsigned long ultimaLeituraSensores = 0;
unsigned long ultimaLeituraUS = 0;
unsigned long ultimaLeituraMPU = 0;

float distReal = 0.0f;
float luxReal = 0.0f;
float aX = 0.0f, aY = 0.0f, aZ = 0.0f;
float gX = 0.0f, gY = 0.0f, gZ = 0.0f;

void adicionarSensorJson(
    String& payload,
    bool& primeiro,
    const char* id,
    const char* nome,
    float valor,
    int casasDecimais,
    const char* unidade,
    const char* cor) {
  if (!primeiro) {
    payload += ",";
  }
  primeiro = false;
  payload += "{\"id\":\"";
  payload += id;
  payload += "\",\"name\":\"";
  payload += nome;
  payload += "\",\"value\":";
  payload += String(valor, casasDecimais);
  payload += ",\"unit\":\"";
  payload += unidade;
  payload += "\",\"color\":\"";
  payload += cor;
  payload += "\"}";
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23)) {
    bh1750Ok = true;
    Serial.println(F("BH1750 iniciado!"));
  } else {
    Serial.println(F("Aviso: BH1750 nao detectado no endereco 0x23."));
  }

  if (mpu.begin()) {
    mpuOk = true;
    Serial.println(F("MPU6050 iniciado!"));
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  } else {
    Serial.println(F("Aviso: MPU6050 nao detectado no endereco 0x68."));
  }

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT_PULLDOWN);

  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid, password)) {
    Serial.println(F("Erro ao criar a rede Wi-Fi."));
    while (true) {
      delay(1000);
    }
  }

  server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    AsyncWebServerResponse* response = request->beginResponse_P(
        200,
        "text/html; charset=utf-8",
        (const uint8_t*)pagina_html,
        sizeof(pagina_html) - 1);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.onNotFound([](AsyncWebServerRequest* request) {
    request->send(404, "text/plain; charset=utf-8", "Rota nao encontrada");
  });

  server.addHandler(&ws);
  server.begin();

  Serial.println("--- Servidor Web Iniciado ---");
  Serial.print("Conecte no Wi-Fi: ");
  Serial.println(ssid);
  Serial.print("Acesse o Dashboard no IP: http://");
  Serial.println(WiFi.softAPIP());
}

void loop() {
  ws.cleanupClients();

  const unsigned long agora = millis();

  // Leitura lenta: BH1750 (a cada 2000 ms)
  if (bh1750Ok && (agora - ultimaLeituraSensores >= 2000)) {
    luxReal = lightMeter.readLightLevel();
    ultimaLeituraSensores = agora;
  }

  // Leitura media: MPU6050 (a cada 100 ms)
  if (mpuOk && (agora - ultimaLeituraMPU >= 100)) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    // Filtra ruidos proximos de zero para melhor visualizacao no grafico
    aX = fabsf(a.acceleration.x) < 0.05f ? 0.0f : a.acceleration.x;
    aY = fabsf(a.acceleration.y) < 0.05f ? 0.0f : a.acceleration.y;
    aZ = a.acceleration.z;

    gX = g.gyro.x;
    gY = g.gyro.y;
    gZ = g.gyro.z;

    ultimaLeituraMPU = agora;
  }

  // Leitura rapida: HC-SR04 (a cada 50 ms)
  if (agora - ultimaLeituraUS >= 50) {
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    const long duration = pulseIn(ECHO_PIN, HIGH, 30000);
    if (duration == 0) {
      distReal = 0.0f;
    } else {
      const float calcDist = (duration * 0.0343f) / 2.0f;
      distReal = (calcDist >= 2.0f && calcDist <= 400.0f) ? calcDist : 0.0f;
    }
    ultimaLeituraUS = agora;
  }

  // Envio para o dashboard via WebSocket (a cada 100 ms)
  if (agora - ultimoEnvioWS >= 100) {
    String payload = "{\"sensors\":[";
    bool primeiro = true;

    if (bh1750Ok) {
      adicionarSensorJson(payload, primeiro, "lux_1", "Luminosidade", luxReal, 1, "lx", "#f39c12");
    }

    adicionarSensorJson(payload, primeiro, "dist_1", "Distância", distReal, 2, "cm", "#9b59b6");

    if (mpuOk) {
      adicionarSensorJson(payload, primeiro, "accel_x", "Acel. X", aX, 2, "m/s²", "#e74c3c");
      adicionarSensorJson(payload, primeiro, "accel_y", "Acel. Y", aY, 2, "m/s²", "#c0392b");
      adicionarSensorJson(payload, primeiro, "accel_z", "Acel. Z", aZ, 2, "m/s²", "#d35400");
      adicionarSensorJson(payload, primeiro, "gyro_x", "Giro. X", gX, 2, "rad/s", "#2980b9");
      adicionarSensorJson(payload, primeiro, "gyro_y", "Giro. Y", gY, 2, "rad/s", "#3498db");
      adicionarSensorJson(payload, primeiro, "gyro_z", "Giro. Z", gZ, 2, "rad/s", "#1abc9c");
    }

    payload += "]}";
    ws.textAll(payload);
    ultimoEnvioWS = agora;
  }
}
