const descripciones = {
  sin_sincronizacion:
    "<strong>Sin Sincronización:</strong> Los hilos leen y escriben el saldo sin protección. Se producen condiciones de carrera (lost updates) y el saldo real diverge del teórico.",
  mutex:
    "<strong>std::mutex:</strong> Exclusión mutua estricta. Solo un hilo entra a la sección crítica; los demás esperan bloqueados hasta que se libere el candado.",
  condition_variable:
    "<strong>std::condition_variable:</strong> Los hilos que intentan retirar sin saldo suficiente se suspenden sin consumir CPU hasta que un depósito los notifique.",
  atomic:
    "<strong>std::atomic (CAS):</strong> Sincronización libre de bloqueos (lock-free) mediante instrucciones atómicas de hardware Compare-And-Swap.",
  semaphore:
    "<strong>std::counting_semaphore:</strong> Limita el acceso concurrente a N cajeros simultáneos. Los hilos excedentes esperan en cola hasta liberar un permiso."
};

const selectMecanismo = document.getElementById("selectMecanismo");
const descBox = document.getElementById("descripcionMecanismo");
const sliderVelocidad = document.getElementById("sliderVelocidad");
const lblVelocidad = document.getElementById("lblVelocidad");

const btnIniciar = document.getElementById("btnIniciar");
const btnPausar = document.getElementById("btnPausar");
const btnDetener = document.getElementById("btnDetener");

let estadoPausado = false;

selectMecanismo.addEventListener("change", () => {
  descBox.innerHTML = descripciones[selectMecanismo.value] || "";
});

sliderVelocidad.addEventListener("input", async () => {
  const val = parseInt(sliderVelocidad.value, 10);
  lblVelocidad.textContent = `${val} ms`;
  try {
    await fetch("/api/velocidad", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ retardoMs: val })
    });
  } catch (_) {}
});

btnIniciar.addEventListener("click", async () => {
  const payload = {
    mecanismo: selectMecanismo.value,
    numHilos: parseInt(document.getElementById("inputHilos").value, 10) || 8,
    permisosSemaforo: parseInt(document.getElementById("inputSemaforo").value, 10) || 2,
    saldoInicial: parseInt(document.getElementById("inputSaldo").value, 10) || 1000,
    montoOperacion: parseInt(document.getElementById("inputMonto").value, 10) || 100,
    operacionesPorHilo: parseInt(document.getElementById("inputOps").value, 10) || 0,
    retardoMs: parseInt(sliderVelocidad.value, 10) || 0
  };

  await fetch("/api/iniciar", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(payload)
  });
  estadoPausado = false;
  actualizarTelemetria();
});

btnPausar.addEventListener("click", async () => {
  const ruta = estadoPausado ? "/api/reanudar" : "/api/pausar";
  await fetch(ruta, { method: "POST" });
  estadoPausado = !estadoPausado;
  actualizarTelemetria();
});

btnDetener.addEventListener("click", async () => {
  await fetch("/api/detener", { method: "POST" });
  actualizarTelemetria();
});

function formatoMoneda(valor) {
  const signo = valor < 0 ? "-" : "";
  return `${signo}$${Math.abs(valor).toLocaleString("en-US")}`;
}

function traducirEstado(estado) {
  const mapa = {
    INACTIVO: "En espera / Listo",
    EJECUTANDO_CRITICA: "En Sección Crítica",
    BLOQUEADO_MUTEX: "Bloqueado (Mutex)",
    ESPERANDO_CV: "Suspendido (CondVar)",
    ESPERANDO_SEMAFORO: "Esperando Semáforo",
    PAUSADO: "Pausado",
    FINALIZADO: "Finalizado"
  };
  return mapa[estado] || estado;
}

function renderizarHilos(hilos) {
  const grid = document.getElementById("threadsGrid");
  grid.innerHTML = hilos
    .map(
      (h) => `
      <div class="thread-box ${h.estado}">
        <div class="thread-top">
          <span>Hilo #${h.id}</span>
          <span>${h.completadas} ops</span>
        </div>
        <div class="thread-state">${traducirEstado(h.estado)}</div>
        <div class="thread-meta">Última: ${h.ultimaOp} ($${h.monto})</div>
      </div>`
    )
    .join("");
}

function renderizarLogs(logs) {
  const tbody = document.getElementById("tablaLogs");
  tbody.innerHTML = logs
    .map(
      (r) => `
      <tr>
        <td>${r.id}</td>
        <td>${r.ts}</td>
        <td>H-${r.hiloId}</td>
        <td>${r.op}</td>
        <td>$${r.monto}</td>
        <td class="${r.exito ? "tag-ok" : "tag-err"}">${r.exito ? "OK" : "RECH"}</td>
        <td>${formatoMoneda(r.saldo)}</td>
      </tr>`
    )
    .join("");
}

function renderizarGrafica(historial) {
  const canvas = document.getElementById("chartSaldo");
  const ctx = canvas.getContext("2d");
  const w = canvas.width;
  const h = canvas.height;

  ctx.clearRect(0, 0, w, h);

  if (!historial || historial.length < 2) {
    ctx.fillStyle = "#64748b";
    ctx.font = "13px sans-serif";
    ctx.fillText("Inicia la simulación para visualizar la curva de saldo...", 20, h / 2);
    return;
  }

  let minVal = Infinity;
  let maxVal = -Infinity;
  for (const p of historial) {
    minVal = Math.min(minVal, p.real, p.teorico);
    maxVal = Math.max(maxVal, p.real, p.teorico);
  }
  if (minVal === maxVal) {
    minVal -= 100;
    maxVal += 100;
  }

  const padL = 55, padR = 16, padT = 18, padB = 24;
  const plotW = w - padL - padR;
  const plotH = h - padT - padB;

  // Líneas guía horizontales
  ctx.strokeStyle = "#1e293b";
  ctx.lineWidth = 1;
  ctx.fillStyle = "#94a3b8";
  ctx.font = "11px sans-serif";
  for (let i = 0; i <= 4; i++) {
    const y = padT + (plotH * i) / 4;
    const val = Math.round(maxVal - ((maxVal - minVal) * i) / 4);
    ctx.beginPath();
    ctx.moveTo(padL, y);
    ctx.lineTo(w - padR, y);
    ctx.stroke();
    ctx.fillText(`$${val}`, 6, y + 4);
  }

  const mapX = (idx) => padL + (plotW * idx) / (historial.length - 1);
  const mapY = (val) => padT + plotH - ((val - minVal) / (maxVal - minVal)) * plotH;

  // Línea Saldo Teórico (punteada azul)
  ctx.save();
  ctx.strokeStyle = "#3b82f6";
  ctx.lineWidth = 2;
  ctx.setLineDash([5, 4]);
  ctx.beginPath();
  historial.forEach((p, idx) => {
    const x = mapX(idx);
    const y = mapY(p.teorico);
    if (idx === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  });
  ctx.stroke();
  ctx.restore();

  // Línea Saldo Real (sólida verde o roja si hay discrepancia)
  const ultimo = historial[historial.length - 1];
  ctx.strokeStyle = ultimo.real !== ultimo.teorico ? "#ef4444" : "#10b981";
  ctx.lineWidth = 2.5;
  ctx.beginPath();
  historial.forEach((p, idx) => {
    const x = mapX(idx);
    const y = mapY(p.real);
    if (idx === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  });
  ctx.stroke();
}

async function actualizarTelemetria() {
  try {
    const res = await fetch("/api/estado");
    const data = await res.json();

    document.getElementById("badgeMecanismo").textContent = data.mecanismo;
    const badgeEstado = document.getElementById("badgeEstado");
    const statusDot = document.getElementById("statusDot");

    if (data.enEjecucion) {
      badgeEstado.textContent = data.pausada ? "PAUSADO" : "EN EJECUCIÓN";
      statusDot.classList.add("active");
      btnPausar.disabled = false;
      btnDetener.disabled = false;
      btnPausar.textContent = data.pausada ? "Reanudar" : "Pausar";
      estadoPausado = data.pausada;
    } else {
      badgeEstado.textContent = "DETENIDO / FINALIZADO";
      statusDot.classList.remove("active");
      btnPausar.disabled = true;
      btnDetener.disabled = true;
      btnPausar.textContent = "Pausar";
      estadoPausado = false;
    }

    document.getElementById("kpiSaldoReal").textContent = formatoMoneda(data.saldoReal);
    document.getElementById("kpiSaldoTeorico").textContent = formatoMoneda(data.saldoTeorico);

    const cardDisc = document.getElementById("cardDiscrepancia");
    const kpiDisc = document.getElementById("kpiDiscrepancia");
    const subDisc = document.getElementById("kpiDiscrepanciaSub");
    kpiDisc.textContent = formatoMoneda(data.discrepancia);

    if (data.discrepancia !== 0) {
      cardDisc.classList.add("error-alert");
      subDisc.textContent = "¡Condición de carrera detectada!";
    } else {
      cardDisc.classList.remove("error-alert");
      subDisc.textContent = "Integridad verificada";
    }

    document.getElementById("kpiThroughput").textContent = `${data.throughput.toFixed(1)} ops/s`;
    document.getElementById("kpiOpsDetalle").textContent = `${data.opsExitosas} exitosas · ${data.opsRechazadas} rechazadas`;
    document.getElementById("lblTiempo").textContent = `Tiempo: ${data.tiempoSeg.toFixed(1)} s`;

    renderizarHilos(data.hilos || []);
    renderizarLogs(data.logs || []);
    renderizarGrafica(data.historial || []);
  } catch (_) {}
}

setInterval(actualizarTelemetria, 120);
actualizarTelemetria();
