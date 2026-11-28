/*
 * Experimento: Sensor BMP280 (Temperatura e Pressao Barometrica)
 * Plataforma:  ESP32 + Sensor BMP280 (I2C) + Display LCD 16x2 (I2C)
 *
 * Pinagem padrao (I2C):
 *   - SDA: GPIO 21
 *   - SCL: GPIO 22
 *   - Enderecos I2C: BMP280 em 0x76 ou 0x77 | LCD 16x2 em 0x27
 *
 * Rede Wi-Fi (Access Point):
 *   - SSID: sensor-bmp280 (rede aberta)
 *   - Painel Web: http://192.168.4.1
 *   - API JSON:   http://192.168.4.1/dados
 *
 * Saida Serial (115200 baud):
 *   - Formato CSV: temperatura_C,pressao_hPa
 */

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <LiquidCrystal_I2C.h>

#include "pagina_web.h"

const char* ssid = "sensor-bmp280";
const unsigned long intervaloLeituraMs = 2000;

WebServer server(80);
LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_BMP280 bmp;

float temperatura = 0.0f;
float pressao = 0.0f;
unsigned long tempoAnterior = 0;

void enviarPaginaHtml() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", pagina_html);
}

void enviarDadosJson() {
  char json[128];
  snprintf(
      json,
      sizeof(json),
      "{\"temperatura\":%.2f,\"pressao\":%.2f,\"tempoMs\":%lu}",
      temperatura,
      pressao,
      millis());
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}

void enviarNaoEncontrado() {
  server.send(404, "text/plain; charset=utf-8", "Rota nao encontrada");
}

void atualizarLeitura() {
  temperatura = bmp.readTemperature();
  pressao = bmp.readPressure() / 100.0f;

  char linha[17];
  snprintf(linha, sizeof(linha), "Temp: %5.2f C   ", temperatura);
  linha[16] = '\0';
  lcd.setCursor(0, 0);
  lcd.print(linha);

  snprintf(linha, sizeof(linha), "Pres:%7.2f hPa", pressao);
  linha[16] = '\0';
  lcd.setCursor(0, 1);
  lcd.print(linha);

  // Saida CSV para coleta via USB / Serial Plotter.
  Serial.print(temperatura, 2);
  Serial.print(",");
  Serial.println(pressao, 2);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Inicializando...");

  if (!bmp.begin(0x76) && !bmp.begin(0x77)) {
    Serial.println("Erro: sensor BMP280 nao encontrado (0x76/0x77)!");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Erro BMP280!");
    while (true) {
      delay(1000);
    }
  }

  bmp.setSampling(
      Adafruit_BMP280::MODE_NORMAL,
      Adafruit_BMP280::SAMPLING_X2,
      Adafruit_BMP280::SAMPLING_X16,
      Adafruit_BMP280::FILTER_X16,
      Adafruit_BMP280::STANDBY_MS_500);

  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid)) {
    Serial.println("Erro ao criar a rede Wi-Fi.");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Erro no Wi-Fi!");
    while (true) {
      delay(1000);
    }
  }

  server.on("/", HTTP_GET, enviarPaginaHtml);
  server.on("/dados", HTTP_GET, enviarDadosJson);
  server.onNotFound(enviarNaoEncontrado);
  server.begin();

  const IPAddress ip = WiFi.softAPIP();
  Serial.println("--- Rede Wi-Fi criada ---");
  Serial.print("Rede: ");
  Serial.println(ssid);
  Serial.print("Acesse: http://");
  Serial.println(ip);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Wi-Fi: BMP280");
  lcd.setCursor(0, 1);
  lcd.print(ip);
  delay(2500);
  lcd.clear();

  atualizarLeitura();
  tempoAnterior = millis();
}

void loop() {
  server.handleClient();

  const unsigned long tempoAtual = millis();
  if (tempoAtual - tempoAnterior >= intervaloLeituraMs) {
    tempoAnterior = tempoAtual;
    atualizarLeitura();
  }
}
