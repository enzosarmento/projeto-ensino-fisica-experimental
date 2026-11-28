# Sensor BMP280 (ESP32 + React + LCD)

Módulo de aquisição em tempo real de **temperatura (°C)** e **pressão barométrica (hPa)** usando **ESP32**, sensor digital **BMP280** e display **LCD 16x2 I2C**, com painel web embarcado servido por rede Wi-Fi própria e saída serial em CSV.

---

## 🎓 Visão Geral e Aplicação Didática

Este experimento dá continuidade direta à proposta investigativa de **Stuchi & Paz (2021)** (*O experimento de dilatação do ar com Arduino*), modernizando a coleta de dados com **ESP32**, ponto de acesso Wi-Fi e exportação automática em CSV.

Aplicações em sala de aula e divulgação científica:
- **Estudo de gases ideais e dilatação do ar a volume/massa controlados:** inserção do sensor BMP280 em recipiente fechado (ex.: Kitasato com bexiga na abertura) para acompanhar curvas $P \times T$ durante o aquecimento, discutindo desvios entre dados reais e o modelo ideal (como comparações com simulações PhET).
- **Barometria e variações atmosféricas:** monitoramento contínuo de pressão e temperatura ambiente em experimentos de hidrostática dos gases ou oficinas do PARCON/UESC.

---

## 📁 Estrutura do Módulo

```text
sensor-bmp280/
├── README.md
├── firmware/
│   └── sensor-bmp280/
│       ├── sensor-bmp280.ino   # Firmware ESP32: leitura I2C, LCD, SoftAP, API /dados e Serial CSV
│       └── pagina_web.h        # Painel React compilado em arquivo único e incorporado ao firmware
└── painel-web/                 # Código-fonte React + Vite do painel web
    ├── index.html
    ├── package.json
    ├── vite.config.js
    ├── scripts/
    │   └── embed-page.mjs      # Atualiza firmware/sensor-bmp280/pagina_web.h após o build
    └── src/
```

---

## 🔌 Hardware e Esquema de Ligação

- **Microcontrolador:** ESP32 DevKit
- **Sensor:** Módulo **BMP280** (barramento I2C, detectado automaticamente em `0x76` ou `0x77`)
- **Display:** LCD 16x2 com adaptador I2C (endereço `0x27`)

| Sinal | Pino ESP32 | BMP280 | LCD 16x2 I2C |
| :--- | :--- | :--- | :--- |
| Alimentação | `3V3` (BMP280) / conforme módulo (LCD) | `VCC` (`3.3V`) | `VCC` |
| Terra | `GND` | `GND` | `GND` |
| Dados I2C (`SDA`) | `GPIO 21` | `SDA` | `SDA` |
| Clock I2C (`SCL`) | `GPIO 22` | `SCL` | `SCL` |

> **Atenção:** o sensor BMP280 opera em **3,3 V**. Caso o adaptador I2C do LCD possua resistores de *pull-up* ligados a 5 V, utilize um conversor de nível lógico bidirecional nas linhas `SDA`/`SCL`.

---

## 🚀 Como Compilar e Executar

### 1. Compilar o painel web (opcional, se alterar o React)
```bash
cd painel-web
npm install
npm run lint
npm run build:esp32
```
O script gera o pacote único em `dist/index.html` e atualiza automaticamente `firmware/sensor-bmp280/pagina_web.h`.

### 2. Gravar o firmware no ESP32
1. Na **Arduino IDE**, instale o pacote de placas **esp32** (Espressif Systems).
2. Instale pelo Gerenciador de Bibliotecas:
   - `Adafruit BMP280 Library`
   - `Adafruit Unified Sensor`
   - `LiquidCrystal_I2C`
3. Abra `firmware/sensor-bmp280/sensor-bmp280.ino`, selecione sua placa ESP32 e faça o upload.

### 3. Acessar o painel web
1. Conecte um computador ou smartphone à rede Wi-Fi aberta **`sensor-bmp280`**.
2. Acesse **`http://192.168.4.1`** no navegador.

---

## 📊 Formato de Dados e Exportação CSV

- **API HTTP:** `GET /dados` retorna JSON no formato:
  ```json
  {"temperatura":28.97,"pressao":1010.15,"tempoMs":12045}
  ```
- **Painel Web (CSV UTF-8 com BOM):**
  - Botão por gráfico: exporta `bmp280_temperatura.csv` (`Horario,Temperatura_C`) ou `bmp280_pressao.csv` (`Horario,Pressao_hPa`).
  - Botão **Baixar CSV Completo**: exporta `historico_bmp280.csv` (`Horario,Temperatura_C,Pressao_hPa`) pronto para construir gráficos $P \times T$ em planilhas eletrônicas ou Python.
- **Saída Serial (`115200` baud):** emite linhas CSV a cada 2 segundos no formato `temperatura_C,pressao_hPa`.
