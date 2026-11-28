# Simulador de Avião 3D com ESP32, OLED 0.96" I2C e GY-87

Simulador de voo 3D em wireframe com HUD de aviação em tempo real, controlado pela inclinação física do módulo **GY-87 (10-DOF IMU)** e exibido no **display OLED 0.96" 128×64 I2C**. Não requer nenhuma biblioteca externa além do núcleo padrão do Arduino para ESP32 (`Wire.h`).

---

## Hardware Identificado nas Fotos

1. **Display (`display.jpeg`)**: OLED 0.96" 128×64 I2C (4 pinos: `GND`, `VCC`, `SCL`, `SDA`, driver SSD1306 — ou variante SH1106 ajustável em `config.h`).
2. **Sensor (`sensor.jpeg`)**: Módulo **GY-87 (10-DOF)** com:
   - **MPU6050** (`0x68`): acelerômetro + giroscópio 3 eixos.
   - **HMC5883L** (`0x1E`) ou **QMC5883L** (`0x0D`): magnetômetro 3 eixos (detectado automaticamente após ativar o *I2C Bypass* do MPU6050).
   - **BMP180** (`0x77`): barômetro e termômetro.
3. **Microcontrolador**: ESP32 DevKit (utilizando o barramento I2C hardware padrão e o botão onboard `BOOT` no `GPIO 0`).

---

## Diagrama de Ligações (Pinagem)

> **ATENÇÃO — Tensão do GY-87 no ESP32:**
> A placa GY-87 possui regulador LDO (`4A2D` = 3.3V) e conversor de nível I2C cujos resistores de pull-up (`222`) são puxados para `VCC_IN`.
> No ESP32 (que **não tolera 5V nos pinos GPIO**), ligue **`VCC_IN` do GY-87 no pino `3V3` do ESP32** e deixe o pino `3.3V` do GY-87 **desconectado**. Nunca ligue `5V` em `VCC_IN` quando conectado diretamente ao ESP32.

```text
  ESP32 DevKit               Display OLED (display.jpeg)
  ────────────               ───────────────────────────
  3V3  ────────────────────► VCC
  GND  ────────────────────► GND
  GPIO 22 (SCL) ───────────► SCL
  GPIO 21 (SDA) ───────────► SDA

  ESP32 DevKit               Sensor GY-87 (sensor.jpeg)
  ────────────               ──────────────────────────
  3V3  ────────────────────► VCC_IN   (NÃO usar 5V!)
  GND  ────────────────────► GND
  GPIO 22 (SCL) ───────────► SCL
  GPIO 21 (SDA) ───────────► SDA
  (não ligar)                3.3V, FSYNC, INTA, DRDY
```

| Sinal | Pino ESP32 | Pino OLED | Pino GY-87 |
| :--- | :--- | :--- | :--- |
| Alimentação 3.3V | `3V3` | `VCC` | `VCC_IN` |
| Terra | `GND` | `GND` | `GND` |
| Clock I2C | `GPIO 22` | `SCL` | `SCL` |
| Dados I2C | `GPIO 21` | `SDA` | `SDA` |

### Orientação Padrão do GY-87

Segurando o GY-87 com os componentes para cima e a fileira de pinos voltada para você (como na foto `sensor.jpeg`, onde `+X` aponta para cima e `+Y` para a esquerda):
- **Inclinar o nariz do sensor para baixo / cima** → controla **Pitch** (subir / mergulhar).
- **Inclinar para esquerda / direita** → controla **Roll** (curva coordenada automática!).
- Se preferir outra posição de montagem, ajuste `GY87_SWAP_PITCH_ROLL`, `GY87_INVERT_PITCH`, `GY87_INVERT_ROLL` ou `GY87_INVERT_YAW` em [esp32_flight_sim/config.h](esp32_flight_sim/config.h).

---

## Como Compilar e Gravar

### Opção 1: Arduino IDE
1. Instale o suporte de placas **esp32** (Espressif Systems) pelo Gerenciador de Placas.
2. Abra o arquivo `esp32_flight_sim/esp32_flight_sim.ino`.
3. Selecione a placa **ESP32 Dev Module** e a porta serial correspondente.
4. Clique em **Carregar (Upload)**. Nenhuma biblioteca extra precisa ser instalada.

### Opção 2: PlatformIO
Na raiz do repositório:
```bash
pio run -t upload
pio device monitor -b 115200
```

---

## Controles e Modos de Câmera

- **Botão `BOOT` (`GPIO 0`) do ESP32**:
  - **Clique curto**: alterna entre os 3 modos de visualização:
    1. **`3P` (Chase Camera — 3ª Pessoa)**: avião 3D manobrando sobre grade de terreno, pista, montanhas e anéis-alvo (`+100` pontos por anel atravessado).
    2. **`1P` (Cockpit HUD — 1ª Pessoa)**: horizonte artificial giratório, escada de arfagem, escalas de velocidade/altitude e fita de bússola.
    3. **`GY-87 3D` (Inspetor de Atitude)**: modelo 3D rodando 1:1 com a atitude do sensor + telemetria ao vivo (`R`, `P`, `Y`, temperatura `°C`, pressão `hPa` e status de cada chip).
  - **Segurar por 1,5 segundos**: zera o nível atual do sensor (*Tare*) na posição em que você estiver segurando confortavelmente.

- **Monitor Serial (115200 baud)**:
  - `m` — troca o modo de câmera
  - `t` — zera o nível atual (*Tare*)
  - `c` — recalibra o giroscópio completo (mantenha o sensor parado)
  - `r` — reinicia o simulador e a pontuação
  - `+` / `-` — aumenta / diminui potência do motor
  - `w` / `s` / `a` / `d` — controle manual pelo teclado para testes sem mover o sensor (`g` retorna o controle ao GY-87)

---

## Solução de Problemas

- **Display com 2 colunas deslocadas ou faixa de ruído na lateral**: alguns OLEDs genéricos usam controlador **SH1106** em vez de SSD1306. Em [esp32_flight_sim/config.h](esp32_flight_sim/config.h), altere `#define OLED_DRIVER_SH1106 0` para `1`.
- **Imagem de ponta-cabeça**: altere `#define OLED_FLIP_180 0` para `1` em `config.h`.
- **Sensor não detectado / travamentos no I2C com cabos longos**: reduza `I2C_CLOCK_HZ` de `400000` para `100000` em `config.h`. Se o MPU6050 não responder na inicialização, o simulador entra automaticamente em **Modo Demo** para validar o display.
