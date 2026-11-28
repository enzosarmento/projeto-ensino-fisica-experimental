import { useEffect, useState } from 'react';
import {
  Area,
  AreaChart,
  CartesianGrid,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from 'recharts';
import './App.css';

const maxPontosGrafico = 30;

function baixarArquivoCsv(nomeArquivo, cabecalho, linhasDados) {
  if (linhasDados.length === 0) {
    return;
  }

  const escapar = (valor) => `"${String(valor ?? '').replaceAll('"', '""')}"`;
  const linhas = [
    cabecalho.map(escapar).join(','),
    ...linhasDados.map((linha) => linha.map(escapar).join(',')),
  ];
  const blob = new Blob([`\uFEFF${linhas.join('\r\n')}`], {
    type: 'text/csv;charset=utf-8;',
  });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = nomeArquivo;
  document.body.appendChild(link);
  link.click();
  link.remove();
  URL.revokeObjectURL(url);
}

export default function App() {
  const [sensorData, setSensorData] = useState({});
  const [fullSensorData, setFullSensorData] = useState({});
  const [sensorMeta, setSensorMeta] = useState({});
  const [sessionRows, setSessionRows] = useState([]);
  const [online, setOnline] = useState(false);
  const [activeView, setActiveView] = useState('todos');

  useEffect(() => {
    let ativo = true;
    let ws = null;
    let reconnectTimer = null;

    const conectar = () => {
      if (!ativo) {
        return;
      }

      const wsHost = window.location.hostname || '192.168.4.1';
      ws = new WebSocket(`ws://${wsHost}/ws`);

      ws.onopen = () => {
        if (ativo) {
          setOnline(true);
        }
      };

      ws.onclose = () => {
        if (!ativo) {
          return;
        }
        setOnline(false);
        reconnectTimer = window.setTimeout(conectar, 2000);
      };

      ws.onerror = () => {
        ws?.close();
      };

      ws.onmessage = (event) => {
        try {
          const payload = JSON.parse(event.data);
          if (!Array.isArray(payload.sensors) || !ativo) {
            return;
          }

          const agora = new Date();
          const time = agora.toLocaleTimeString();
          const fullTime = agora.toLocaleString();
          const valoresSnapshot = {};

          payload.sensors.forEach((sensor) => {
            valoresSnapshot[sensor.id] = sensor.value;
          });

          setSensorMeta((prevMeta) => {
            const newMeta = { ...prevMeta };
            payload.sensors.forEach((sensor) => {
              newMeta[sensor.id] = {
                name: sensor.name,
                unit: sensor.unit,
                color: sensor.color,
              };
            });
            return newMeta;
          });

          setSensorData((prevData) => {
            const newData = { ...prevData };
            payload.sensors.forEach((sensor) => {
              const lista = newData[sensor.id] ?? [];
              newData[sensor.id] = [...lista, { time, value: sensor.value }].slice(
                -maxPontosGrafico,
              );
            });
            return newData;
          });

          setFullSensorData((prevData) => {
            const newData = { ...prevData };
            payload.sensors.forEach((sensor) => {
              const lista = newData[sensor.id] ?? [];
              newData[sensor.id] = [...lista, { fullTime, value: sensor.value }];
            });
            return newData;
          });

          setSessionRows((prevRows) => [...prevRows, { fullTime, valores: valoresSnapshot }]);
        } catch (error) {
          console.error('Erro ao interpretar dados do WebSocket:', error);
        }
      };
    };

    conectar();

    return () => {
      ativo = false;
      if (reconnectTimer !== null) {
        window.clearTimeout(reconnectTimer);
      }
      ws?.close();
    };
  }, []);

  const exportarSensorCsv = (sensorId) => {
    const data = fullSensorData[sensorId] ?? [];
    const meta = sensorMeta[sensorId];
    if (!meta || data.length === 0) {
      return;
    }

    baixarArquivoCsv(
      `${sensorId}_experimento.csv`,
      ['Horario', `${meta.name} (${meta.unit})`],
      data.map((row) => [row.fullTime, row.value]),
    );
  };

  const exportarTodosCsv = () => {
    const sensores = Object.entries(sensorMeta);
    if (sensores.length === 0 || sessionRows.length === 0) {
      return;
    }

    baixarArquivoCsv(
      'historico_bancada_multissensores.csv',
      ['Horario', ...sensores.map(([, meta]) => `${meta.name} (${meta.unit})`)],
      sessionRows.map((row) => [
        row.fullTime,
        ...sensores.map(([id]) => row.valores[id] ?? ''),
      ]),
    );
  };

  const sensorsToRender =
    activeView === 'todos'
      ? Object.keys(sensorData)
      : [activeView].filter((id) => sensorData[id]);

  return (
    <main className="page">
      <header className="topbar">
        <div>
          <p className="eyebrow">MONITORAMENTO EM TEMPO REAL</p>
          <h1>Bancada Multissensores</h1>
        </div>
        <span className={`connection ${online ? 'online' : ''}`}>
          <span className="connection-dot" />
          {online ? 'Conectado ao ESP32' : 'Reconectando'}
        </span>
      </header>

      <div className="section-heading">
        <div>
          <h2>Histórico da sessão</h2>
          <p>Exibindo os últimos {maxPontosGrafico} pontos por canal via WebSocket</p>
        </div>
        <button
          className="download"
          type="button"
          onClick={exportarTodosCsv}
          disabled={sessionRows.length === 0}
        >
          Baixar CSV Completo
        </button>
      </div>

      <nav className="filter-tabs" aria-label="Filtro de sensores">
        <button
          type="button"
          className={`filter-tab ${activeView === 'todos' ? 'active' : ''}`}
          onClick={() => setActiveView('todos')}
        >
          Visão Geral
        </button>
        {Object.entries(sensorMeta).map(([id, meta]) => (
          <button
            type="button"
            key={id}
            className={`filter-tab ${activeView === id ? 'active' : ''}`}
            style={
              activeView === id
                ? { backgroundColor: meta.color, color: '#0b1120' }
                : undefined
            }
            onClick={() => setActiveView(id)}
          >
            {meta.name}
          </button>
        ))}
      </nav>

      <section className={`cards-grid ${activeView !== 'todos' ? 'single' : ''}`}>
        {sensorsToRender.map((sensorId) => {
          const meta = sensorMeta[sensorId];
          const data = sensorData[sensorId] ?? [];
          const ultimaLeitura = data.length > 0 ? Number(data[data.length - 1].value) : null;

          return (
            <article key={sensorId} className="card">
              <div className="card-heading">
                <h2>{meta?.name}</h2>
                <button
                  className="download"
                  type="button"
                  onClick={() => exportarSensorCsv(sensorId)}
                  disabled={(fullSensorData[sensorId]?.length ?? 0) === 0}
                >
                  Baixar CSV
                </button>
              </div>

              <div className="reading-value">
                <strong style={{ color: meta?.color }}>
                  {ultimaLeitura != null && Number.isFinite(ultimaLeitura)
                    ? ultimaLeitura.toFixed(2)
                    : '--'}
                </strong>
                <span className="unit">{meta?.unit}</span>
              </div>

              <div className={`chart ${activeView !== 'todos' ? 'expanded' : ''}`}>
                <ResponsiveContainer width="100%" height="100%">
                  <AreaChart data={data}>
                    <CartesianGrid strokeDasharray="3 3" stroke="rgba(255,255,255,0.07)" vertical={false} />
                    <XAxis dataKey="time" hide />
                    <YAxis
                      domain={['auto', 'auto']}
                      width={46}
                      tick={{ fontSize: 12, fill: '#91a0b7' }}
                    />
                    <Tooltip
                      contentStyle={{
                        backgroundColor: '#121b2c',
                        border: '1px solid #293247',
                        borderRadius: '8px',
                        color: '#eef3fb',
                      }}
                    />
                    <Area
                      type="monotone"
                      dataKey="value"
                      stroke={meta?.color}
                      fill={meta?.color}
                      fillOpacity={0.2}
                      strokeWidth={2.5}
                      isAnimationActive={false}
                    />
                  </AreaChart>
                </ResponsiveContainer>
              </div>
            </article>
          );
        })}

        {Object.keys(sensorData).length === 0 && (
          <div className="empty-state">Aguardando dados da bancada experimental...</div>
        )}
      </section>

      <footer>{sessionRows.length} pacotes recebidos desde a abertura desta página</footer>
    </main>
  );
}
