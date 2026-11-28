# Sensor de Pressão Boyle-Mariotte (ESP32 + React + Python)

Sistema modular de aquisição de dados de pressão manométrica para o estudo de **gases ideais e Lei de Boyle-Mariotte**, composto por firmware para **ESP32**, **display LCD 16x2 I2C**, **painel web React** servido via rede Wi-Fi própria e **coletor serial em Python** com gráfico em tempo real e gravação em CSV.

---

## 🎓 Visão Geral e Aplicação Didática

Desenvolvido para modernizar práticas do Laboratório de Física Experimental II da UESC e potencializar demonstrações no **PARCON/UESC** e **Caminhão com Ciência** (*Sarmento & Stuchi, 2026*), este experimento utiliza um transdutor de pressão industrial de aço inoxidável (`30 PSI`) acoplado a um aparelho de Boyle-Mariotte.

- **Divulgação científica:** leitura imediata em `PSI` e `BAR` no display LCD e no painel web acessível via smartphone, favorecendo a observação fenomenológica durante demonstrações.
- **Aprofundamento acadêmico:** exportação em CSV pelo navegador ou coleta via porta serial USB para análise quantitativa ($P \times V$, regressões e verificação da Lei de Boyle) em ambiente de Física em Tempo Real (*Rocha & Guadagnini, 2014*).

---

## 📁 Estrutura do Módulo

```text
sensor-pressao-boyle-mariotte/
├── README.md
├── firmware/
│   └── sensor-pressao-boyle-mariotte/
│       ├── sensor-pressao-boyle-mariotte.ino  # Firmware ESP32: ADC, LCD, SoftAP, API /dados e Serial CSV
│       └── pagina_web.h                       # Painel React compilado e incorporado ao firmware
├── painel-web/                                # Código-fonte do painel React + Vite
│   ├── index.html
│   ├── package.json
│   ├── vite.config.js
│   ├── scripts/
│   │   └── embed-page.mjs                     # Atualiza firmware/.../pagina_web.h após o build
│   └── src/
└── coletor-serial/                            # Coletor desktop opcional via porta serial USB
    ├── main.py                                # Ponto de entrada CLI (argparse)
    ├── requirements.txt                       # Dependências (pyserial, matplotlib)
    └── sensor_pressao/                        # Pacote modular Python
        ├── __init__.py
        ├── app.py
        ├── config.py
        ├── csv_logger.py
        ├── dashboard.py
        ├── models.py
        └── serial_client.py
```

---

## 🔌 Hardware e Esquema de Ligação

- **Microcontrolador:** ESP32 DevKit
- **Transdutor de pressão:** 30 PSI com saída analógica de `0,5 V` a `4,5 V`
- **Display:** LCD 16x2 I2C (endereço `0x3F`)

| Sinal | Pino ESP32 | Observação |
| :--- | :--- | :--- |
| Leitura do transdutor | `GPIO 34` (ADC1) | Usar **divisor resistivo**: `10 kΩ` entre saída do sensor e `GPIO 34`; `20 kΩ` entre `GPIO 34` e `GND` |
| Dados I2C (`SDA`) | `GPIO 21` | Conectar ao pino `SDA` do LCD I2C |
| Clock I2C (`SCL`) | `GPIO 22` | Conectar ao pino `SCL` do LCD I2C |
| Referência comum | `GND` | Unir os `GND`s da fonte, do transdutor e do ESP32 |

> **ATENÇÃO:** o ESP32 **não tolera 5 V** nos pinos GPIO. O divisor `10 kΩ / 20 kΩ` reduz `4,5 V` para cerca de `3,0 V`, dentro da faixa segura do ADC (`ADC_11db`). Nunca conecte uma saída de `5 V` diretamente ao `GPIO 34`. Caso o adaptador I2C do LCD possua *pull-ups* para `5 V`, utilize conversor de nível lógico nas linhas `SDA`/`SCL`.

---

## 🚀 Como Compilar e Executar

### 1. Painel React servido pelo ESP32
Para recompilar a interface web e atualizar `pagina_web.h`:
```bash
cd painel-web
npm install
npm run build:esp32
```

### 2. Gravação do firmware no ESP32
1. Na **Arduino IDE**, instale o suporte a placas **esp32** (Espressif Systems) e a biblioteca `LiquidCrystal_I2C`.
2. Abra `firmware/sensor-pressao-boyle-mariotte/sensor-pressao-boyle-mariotte.ino`.
3. Selecione sua placa ESP32 e carregue o código.
4. Conecte-se à rede Wi-Fi aberta **`sensor-pressao-boyle-mariotte`** e acesse **`http://192.168.4.1`**.

### 3. Coletor Python via Serial (opcional)
Instale as dependências em um ambiente virtual e execute a CLI a partir de `coletor-serial/`:

```bash
cd coletor-serial
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python main.py
```

#### Parâmetros da CLI (`main.py`)

| Parâmetro | Descrição | Padrão |
| :--- | :--- | :--- |
| `-p`, `--porta` | Porta serial do ESP32 (ex.: `/dev/ttyACM0`, `/dev/ttyUSB0`, `COM3`) | `/dev/ttyACM0` |
| `-b`, `--baud` | Taxa de comunicação (*baud rate*) | `9600` |
| `-o`, `--csv` | Caminho do arquivo CSV de histórico | `historico_pressao.csv` |
| `-m`, `--max-pontos` | Quantidade máxima de pontos no gráfico | `50` |
| `-i`, `--intervalo` | Intervalo de atualização gráfica (`ms`) | `300` |
| `--todas-leituras` | Registra todas as leituras (não apenas variações) | `False` |
| `--listar-portas` | Lista as portas seriais disponíveis e encerra | `False` |

Exemplos:
```bash
python main.py --listar-portas
python main.py --porta /dev/ttyUSB0 --baud 9600
python main.py --csv ensaio_01.csv --todas-leituras
```

---

## 📊 Formato de Dados e Exportação CSV

- **API HTTP:** `GET /dados` retorna JSON no formato:
  ```json
  {"tensao":1.832,"pressaoPsi":9.99,"pressaoBar":0.689,"tempoMs":15420}
  ```
- **Painel Web:** o botão **Baixar CSV** exporta `historico_pressao.csv` com colunas `Horario,Tensao_V,Pressao_PSI,Pressao_BAR` (mantidas na memória do navegador durante a sessão).
- **Saída Serial (`9600` baud):** linhas no formato `tensao_V,pressao_psi,pressao_bar` a cada `300 ms`, consumidas pelo coletor Python e compatíveis com gravadores de CSV externos.
