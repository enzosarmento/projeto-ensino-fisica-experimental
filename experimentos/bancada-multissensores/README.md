# Bancada Multissensores (ESP32 + WebSocket + React)

Plataforma integrada de coleta em tempo real via **WebSocket** com múltiplos sensores (**BH1750**, **HC-SR04** e **MPU6050**) em **ESP32**, permitindo alternar entre visão geral e gráficos individuais por grandeza física e exportar os dados da sessão em CSV.

---

## 🎓 Visão Geral e Aplicação Didática

Projetada para oficinas investigativas e práticas multidisciplinares de Física Experimental (como estudos de **conforto luminoso**, **cinemática com sensor ultrassônico**, **aceleração gravitacional** e **movimentos rotacionais**), esta bancada concentra grandezas de diferentes áreas em um único painel web responsivo acessível via Wi-Fi local.

O firmware detecta automaticamente quais módulos I2C estão presentes na inicialização (`BH1750` e `MPU6050`), permitindo usar a bancada tanto completa quanto parcialmente montada.

---

## 📁 Estrutura do Módulo

```text
bancada-multissensores/
├── README.md
├── firmware/
│   └── bancada-multissensores/
│       ├── bancada-multissensores.ino  # Firmware ESP32: leitura multissensor + AsyncWebServer/WS
│       └── pagina_web.h                # Painel React compilado e incorporado ao firmware
└── painel-web/                         # Código-fonte React + Vite + Recharts
    ├── index.html
    ├── package.json
    ├── vite.config.js
    ├── scripts/
    │   └── embed-page.mjs              # Atualiza firmware/bancada-multissensores/pagina_web.h
    └── src/
```

---

## 🔌 Hardware e Esquema de Ligação

- **Microcontrolador:** ESP32 DevKit
- **Sensor de luminosidade:** **BH1750** (I2C `0x23`, amostragem a cada `2000 ms`)
- **Sensor inercial (6 eixos):** **MPU6050** (I2C `0x68`, ±8 g / ±500 °/s, amostragem a cada `100 ms`)
- **Sensor de distância ultrassônico:** **HC-SR04** (amostragem a cada `50 ms`)

| Sensor / Sinal | Pino ESP32 | Observação |
| :--- | :--- | :--- |
| Barramento I2C `SDA` (BH1750 + MPU6050) | `GPIO 21` | Alimentar módulos em `3,3 V` |
| Barramento I2C `SCL` (BH1750 + MPU6050) | `GPIO 22` | Alimentar módulos em `3,3 V` |
| HC-SR04 `TRIG` | `GPIO 19` | Saída digital do ESP32 |
| HC-SR04 `ECHO` | `GPIO 18` | **Atenção:** se o HC-SR04 for alimentado em `5 V`, use divisor resistivo (`1 kΩ + 2 kΩ`) no pino `ECHO` para limitar o retorno a `3,3 V` |

---

## 🚀 Como Compilar e Executar

### 1. Compilar o painel web (opcional, se alterar o React)
```bash
cd painel-web
npm install
npm run lint
npm run build:esp32
```

### 2. Gravar o firmware no ESP32
1. Na **Arduino IDE**, instale o suporte a placas **esp32** (Espressif Systems).
2. Instale as bibliotecas necessárias:
   - `ESPAsyncWebServer` e `AsyncTCP`
   - `BH1750`
   - `Adafruit MPU6050`
   - `Adafruit Unified Sensor`
3. Abra `firmware/bancada-multissensores/bancada-multissensores.ino`, selecione sua placa ESP32 e faça o upload.

### 3. Acessar o painel em tempo real
1. Conecte-se à rede Wi-Fi **`sensores-fisica-experimental`** (senha: **`teste123`**).
2. Abra **`http://192.168.4.1`** no navegador.

---

## 📊 Formato de Dados e Exportação CSV

- **WebSocket (`ws://192.168.4.1/ws`):** transmite pacotes JSON a cada `100 ms` contendo a lista `sensors` com `id`, `name`, `value`, `unit` e `color` para os canais ativos (`lux_1`, `dist_1`, `accel_x/y/z`, `gyro_x/y/z`).
- **Exportação CSV (UTF-8 com BOM):**
  - **Botão `Baixar CSV` por cartão:** gera `<id_do_sensor>_experimento.csv` com todas as amostras da sessão para aquela grandeza.
  - **Botão `Baixar CSV Completo`:** gera `historico_bancada_multissensores.csv` alinhando todas as grandezas ativas por instante de leitura.
