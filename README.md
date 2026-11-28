# Instrumentação Aberta e Física Experimental com Tecnologias

Repositório de desenvolvimento de sistemas embarcados, aquisição automática de dados e interfaces interativas para o **Ensino de Física Experimental** e a **Divulgação Científica**, utilizando microcontroladores (**Arduino**, **ESP32**, etc.), sensores de baixo custo/industriais, displays locais e ferramentas computacionais abertas.

> **Instituição:** Universidade Estadual de Santa Cruz (UESC — Ilhéus/BA)  
> **Autor:** Enzo Fernandes Sarmento  
> **Orientador:** Prof. Dr. Adriano Marcus Stuchi  
> **Articulação Ensino–Extensão:** Laboratórios didáticos de graduação da UESC, **Parque do Conhecimento da UESC (PARCON/UESC)** e **Projeto Caminhão com Ciência**.

---

## 🎯 O que é este Projeto e Para que Serve?

Embora o trabalho de iniciação à docência apresentado no resumo de referência tenha como recorte inicial uma aplicação no estudo dos **gases ideais** no Laboratório de Física Experimental II da UESC, a proposta estruturante deste repositório é **ampla e modular**: construir uma **plataforma aberta de experimentação científica com microcontroladores (Arduino, ESP32 e afins)** aplicável a **qualquer área da Física** — Termodinâmica, Mecânica, Óptica, Ondulatória, Eletromagnetismo e Instrumentação.

O projeto nasce para responder a dois desafios complementares:

1. **Superar equipamentos didáticos proprietários ("caixas-pretas")** — Sistemas comerciais fechados têm alto custo de aquisição e manutenção e ocultam do estudante o funcionamento físico do transdutor e da conversão analógico-digital. Aqui, todo o circuito, firmware e software de análise são abertos e reprodutíveis.
2. **Conectar a Divulgação Científica ao Aprofundamento Acadêmico** — A mesma montagem experimental serve tanto para despertar a curiosidade de visitantes e estudantes da educação básica em exposições itinerantes quanto para permitir coletas quantitativas rigorosas, gráficos em tempo real e modelagem matemática no ensino médio e superior.

---

## 📚 Fundamentação Teórica e Pedagógica

A concepção didática e técnica deste repositório apoia-se diretamente nos documentos e artigos reunidos na pasta [`docs/`](docs/):

- **Física em Tempo Real (FTR) e Aprendizagem Ativa** (*Rocha & Guadagnini, 2014*): inspirada na metodologia *Real-Time Physics* (Sokoloff, Laws & Thornton), a aquisição automática de dados permite que os estudantes façam previsões em grupo, observem tabelas e gráficos em tempo real durante a execução do fenômeno e confrontem hipóteses com evidências empíricas.
- **Ensino de Ciências por Investigação (ENCI) e SEIs** (*Stuchi & Paz, 2021*; *Carvalho, 2010, 2014*): os dispositivos eletrônicos ampliam o alcance de demonstrações investigativas tradicionais (como a dilatação do ar ou transformações gasosas), viabilizando a transição da linguagem coloquial para a formulação matemática e a análise crítica das limitações dos modelos teóricos ideais frente a dados reais e simulações computacionais (como o PhET).
- **Extensão Universitária, Mediação Semiótica e TICs/IoT na Escola** (*Stuchi, 2024*): alinhado aos 21 anos de trajetória do **PARCON/UESC** e do **Projeto Caminhão com Ciência**, o projeto articula a teoria sociointeracionista de Vigotski (mediação semiótica em espaços de educação informal) aos **Três Momentos Pedagógicos** freireanos (*problematização inicial*, *organização do conhecimento* e *aplicação do conhecimento*), incorporando TICs, smartphones e Internet das Coisas (IoT) em oficinas escolares e formação continuada de professores.

---

## 🏗️ Arquitetura Modular dos Experimentos

Cada experimento segue uma arquitetura dual que permite transitar entre a demonstração rápida em campo e a análise quantitativa em laboratório ou sala de aula:

```mermaid
flowchart LR
    S["Sensores e Transdutores (Pressão, Temperatura, IMU, Luz, Distância)"] --> M["Microcontrolador (Arduino / ESP32)"]
    M --> D["Display Embarcado (LCD 16x2 / OLED I2C)"]
    M --> W["Ponto de Acesso Wi-Fi (Painel React + CSV)"]
    M --> U["Comunicação Serial USB (Coletor Python / Planilhas)"]
    D --> E["Observação Fenomenológica Imediata (Exposições e Oficinas PARCON)"]
    W --> A["Análise Quantitativa em Tempo Real (Gráficos e Modelagem Matemática)"]
    U --> A
```

- **Camada de Demonstração Imediata:** leitura direta em display LCD ou OLED (ou em telas de smartphones conectados ao Wi-Fi próprio do ESP32, sem depender de internet nas escolas).
- **Camada de Investigação Quantitativa:** exportação padronizada em **CSV (UTF-8)** pelo navegador ou captura via **porta serial** (Python/planilhas eletrônicas) para construção de curvas, regressões e discussões conceituais.

---

## 🧪 Catálogo de Experimentos

Todos os projetos ficam organizados sob [`experimentos/`](experimentos/):

| Experimento | Área / Tema | Tecnologias e Sensores | Interfaces Disponíveis | Documentação |
| :--- | :--- | :--- | :--- | :--- |
| **Sensor de Pressão (Boyle-Mariotte)** | Termodinâmica / Gases Ideais | ESP32, Transdutor 30 PSI (0,5–4,5 V), LCD 16x2 I2C, React, Python | LCD I2C, Wi-Fi HTTP/CSV, Serial + Dashboard Matplotlib | [README](experimentos/sensor-pressao-boyle-mariotte/README.md) |
| **Sensor BMP280** | Termodinâmica / Dilatação do Ar e Barometria | ESP32, BMP280 (Temperatura e Pressão I2C), LCD 16x2 I2C, React | LCD I2C, Wi-Fi HTTP/CSV, Serial CSV | [README](experimentos/sensor-bmp280/README.md) |
| **Bancada Multissensores** | Óptica, Ondulatória e Cinemática | ESP32, BH1750 (Lux), HC-SR04 (Distância), MPU6050 (Acel./Giro.), React + Recharts | Wi-Fi WebSocket em tempo real + CSV individual/completo | [README](experimentos/bancada-multissensores/README.md) |
| **Simulador de Voo 3D GY-87** | Cinemática Rotacional, Fusão Sensorial e Barometria | ESP32, GY-87 (MPU6050 + HMC/QMC5883L + BMP180), OLED 0,96" I2C, C++ | Display OLED (3 modos + telemetria), Serial, Testes C++ offline | [README](experimentos/simulador-voo-gy87/README.md) |

---

## 📁 Estrutura Padronizada do Repositório

```text
projeto-ensino/
├── .gitignore
├── README.md
├── docs/
│   ├── resumo-projeto-ensino.pdf
│   └── artigos-referencia/
│       ├── rocha-guadagnini-2014-sensor-pressao-manometrica-ftr.pdf
│       ├── stuchi-2024-parque-do-conhecimento-uesc.pdf
│       └── stuchi-paz-2021-dilatacao-do-ar-arduino-bmp280.pdf
└── experimentos/
    ├── bancada-multissensores/
    │   ├── README.md
    │   ├── firmware/
    │   │   └── bancada-multissensores/
    │   │       ├── bancada-multissensores.ino
    │   │       └── pagina_web.h
    │   └── painel-web/
    ├── sensor-bmp280/
    │   ├── README.md
    │   ├── firmware/
    │   │   └── sensor-bmp280/
    │   │       ├── sensor-bmp280.ino
    │   │       └── pagina_web.h
    │   └── painel-web/
    ├── sensor-pressao-boyle-mariotte/
    │   ├── README.md
    │   ├── coletor-serial/
    │   │   ├── main.py
    │   │   ├── requirements.txt
    │   │   └── sensor_pressao/
    │   ├── firmware/
    │   │   └── sensor-pressao-boyle-mariotte/
    │   │       ├── sensor-pressao-boyle-mariotte.ino
    │   │       └── pagina_web.h
    │   └── painel-web/
    └── simulador-voo-gy87/
        ├── README.md
        ├── platformio.ini
        ├── assets/
        ├── firmware/
        │   └── simulador-voo-gy87/
        └── tools/
```

---

## 🛠️ Como Reproduzir e Contribuir com Novos Experimentos

### Padrão de Organização para Novos Módulos
Ao adicionar um novo experimento em `experimentos/<nome-em-kebab-case>/`:

1. **`firmware/<nome-em-kebab-case>/`**: coloque o arquivo `.ino` principal com o mesmo nome da pasta (requisito da Arduino IDE) e eventuais headers auxiliares (`pagina_web.h`, drivers, `config.h`).
2. **`painel-web/`** *(quando houver interface web no ESP32)*: utilize React + Vite + `vite-plugin-singlefile` com o script `scripts/embed-page.mjs`, de modo que o comando abaixo gere o HTML em arquivo único e atualize automaticamente `firmware/<nome>/pagina_web.h`:
   ```bash
   cd experimentos/<nome-do-experimento>/painel-web
   npm install
   npm run build:esp32
   ```
3. **`coletor-serial/`** *(quando houver coleta por USB/Serial)*: inclua `requirements.txt` e scripts CLI em Python.
4. **`README.md`**: documente objetivo didático, lista de componentes, pinagem (especialmente cuidados com níveis lógicos de `3,3 V` no ESP32), instruções de gravação/execução e formato dos dados exportados.

### Convenção de Commits Semânticos
Todas as alterações neste repositório seguem o padrão de **Commits Semânticos** (*Conventional Commits*):

- `feat:` nova funcionalidade, experimento ou suporte a novo sensor
- `fix:` correção de bug em firmware, painel web ou coletor Python
- `docs:` criação ou atualização de `README.md`, roteiros e artigos em `docs/`
- `refactor:` padronização de pastas, código ou arquitetura sem mudança de comportamento
- `chore:` ajustes de `.gitignore`, limpeza de artefatos e manutenção geral

---

## 📖 Acervo Documental e Referências (`docs/`)

- **Resumo do Projeto de Ensino (2026):**  
  SARMENTO, E. F.; STUCHI, A. M. *Práticas de ensino de física experimental com tecnologias: uma aplicação no estudo de gases ideais*. 3º Seminário do Programa de Iniciação à Docência — Universidade Estadual de Santa Cruz (UESC), Ilhéus/BA, 2026.  
  📄 [`docs/resumo-projeto-ensino.pdf`](docs/resumo-projeto-ensino.pdf)

- **Artigos do Orientador (Prof. Dr. Adriano Marcus Stuchi):**
  - STUCHI, A. M. *Parque do Conhecimento da UESC: 21 anos promovendo popularização da ciência e ensino de física*. **LUMEN ET VIRTUS**, v. 15, n. 39, p. 3752–3766, 2024. DOI: `10.56238/levv15n39-163`.  
    📄 [`docs/artigos-referencia/stuchi-2024-parque-do-conhecimento-uesc.pdf`](docs/artigos-referencia/stuchi-2024-parque-do-conhecimento-uesc.pdf)
  - STUCHI, A. M.; PAZ, W. L. da. *O experimento de dilatação do ar com Arduino: ampliando possibilidades de utilização na perspectiva do ensino de ciências por investigação*. **Revista do Professor de Física** (UnB), v. 5, n. 3, p. 53–63, 2021. DOI: `10.26512/rpf.v5i3.38436`.  
    📄 [`docs/artigos-referencia/stuchi-paz-2021-dilatacao-do-ar-arduino-bmp280.pdf`](docs/artigos-referencia/stuchi-paz-2021-dilatacao-do-ar-arduino-bmp280.pdf)

- **Referência de Instrumentação em Física em Tempo Real (FTR):**
  - ROCHA, F. S. da; GUADAGNINI, P. H. *Projeto de um sensor de pressão manométrica para ensino de física em tempo real*. **Caderno Brasileiro de Ensino de Física**, v. 31, n. 1, p. 124–148, abr. 2014. DOI: `10.5007/2175-7941.2014v31n1p124`.  
    📄 [`docs/artigos-referencia/rocha-guadagnini-2014-sensor-pressao-manometrica-ftr.pdf`](docs/artigos-referencia/rocha-guadagnini-2014-sensor-pressao-manometrica-ftr.pdf)
