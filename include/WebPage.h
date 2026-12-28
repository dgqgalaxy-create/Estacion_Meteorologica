#ifndef WEB_PAGE_H
#define WEB_PAGE_H

#include <Arduino.h>

// Sin recursos externos: el panel funciona aunque no haya Internet.
// Los %NOMBRE% los sustituye handleRoot(); el script los refresca despues.
const char index_html[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Estación Clima Pro</title>
<style>
:root{--bg:#fff;--ink:#12222e;--mut:#566873;--line:#dbe3e7;--soft:#f1f5f7;--acc:#17619f;--temp:#c8480f;--hum:#1f6fb2;--ok:#1c7f4b;--warn:#a86200;--bad:#c22f2f;color-scheme:light}
@media(prefers-color-scheme:dark){:root{--bg:#101a22;--ink:#e8eff3;--mut:#9fb1bc;--line:#2a3a46;--soft:#18252f;--acc:#7dbcf0;--temp:#e0692f;--hum:#4596d6;--ok:#58c48a;--warn:#e5a540;--bad:#f28080;color-scheme:dark}}
*{box-sizing:border-box;min-width:0}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;font-variant-numeric:tabular-nums}
.in{max-width:1080px;margin:auto;padding:0 20px}
h1,h2,p,dl,dd{margin:0}
h1{font-size:18px;font-weight:600}
h2{font-size:22px;line-height:1.2;margin-bottom:14px}
section{padding:30px 0;border-top:1px solid var(--line)}
/* Cielo segun la hora */
header{position:relative;overflow:hidden;color:#fff;background:linear-gradient(#0d549b,#3b8bca)}
header.alba{background:linear-gradient(#31518c,#b8604f)}
header.ocaso{background:linear-gradient(#352f6b,#b7503f)}
header.noche{background:linear-gradient(#070f24,#1d3358)}
header>svg{position:absolute;inset:0;width:100%;height:100%}
#astro{fill:#ffd977}
.alba #astro,.ocaso #astro{fill:#ffc08a}
.noche #astro{fill:#e6ebf5}
#estrellas{display:none;fill:#fff}
.noche #estrellas{display:block}
.c1{fill:#2b6f8f}.c2{fill:#1c5560}.c3{fill:#123c40}
.alba .c1,.ocaso .c1{fill:#7a4560}.alba .c2,.ocaso .c2{fill:#4d3150}.alba .c3,.ocaso .c3{fill:#2b2138}
.noche .c1{fill:#182b4a}.noche .c2{fill:#101f38}.noche .c3{fill:#0a1527}
header .in{position:relative;min-height:400px;padding-top:14px;padding-bottom:150px}
.top{display:flex;justify-content:space-between;align-items:center;gap:16px}
.top button{color:#fff;border-color:#fff9;background:#0003;margin-left:6px}
.top button:hover{background:#0006}
.big{font-size:clamp(88px,17vw,150px);line-height:1;font-weight:300;letter-spacing:-.04em;margin:22px 0 8px -4px}
.big small{font-size:.42em;vertical-align:.95em;letter-spacing:0}
header p{font-size:18px}
/* Medidas */
.med{display:grid;grid-template-columns:repeat(4,1fr);gap:24px;padding:26px 0}
.med dt,.mut{color:var(--mut);font-size:14px}
.med dd{font-size:32px;line-height:1.25;font-weight:600}
.med dd small{font-size:16px;font-weight:400;color:var(--mut)}
.dos{display:grid;grid-template-columns:1fr 1fr;gap:0 48px}
/* Historial */
.gh{display:flex;justify-content:space-between;gap:12px;font-size:15px}
.gh b::before{content:"";display:inline-block;width:14px;height:3px;border-radius:2px;margin-right:8px;vertical-align:4px;background:var(--c)}
.g{width:100%;height:190px;display:block;margin-bottom:18px;touch-action:pan-y}
.g text{fill:var(--mut);font-size:12px}
.g path{fill:none;stroke:var(--c);stroke-width:2;stroke-linejoin:round;stroke-linecap:round}
.g circle{fill:var(--c);stroke:var(--bg);stroke-width:2}
.g line{stroke:var(--line)}
.g .cur{stroke:var(--mut)}
table{width:100%;border-collapse:collapse;font-size:15px}
td,th{padding:8px 4px;border-bottom:1px solid var(--line);text-align:right;font-weight:400}
th{color:var(--mut)}
td:first-child,th:first-child{text-align:left}
/* Estado y ajustes */
.fila{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:6px 16px;min-height:44px;padding:8px 0;border-bottom:1px solid var(--line);margin:0}
.sw{flex-wrap:nowrap}
.sw .mut{display:inline-block}
.fila>b{text-align:right;font-weight:600}
.p::before{content:"";display:inline-block;width:10px;height:10px;border-radius:50%;margin-right:8px;background:var(--mut)}
.ok::before{background:var(--ok)}.warn::before{background:var(--warn)}.bad::before{background:var(--bad)}
.ctl{display:flex;gap:8px;align-items:center}
input{font:inherit;color:inherit;background:var(--soft);border:1px solid var(--line);border-radius:8px;height:44px;padding:0 10px}
input[type=number]{width:96px}
input[type=url]{flex:1 1 200px}
input[type=checkbox]{appearance:none;-webkit-appearance:none;flex:none;width:48px;height:28px;padding:0;margin:0;border-radius:14px;background:var(--mut);border:0;cursor:pointer;position:relative}
input[type=checkbox]::after{content:"";position:absolute;top:3px;left:3px;width:22px;height:22px;border-radius:50%;background:var(--bg);transition:left .15s}
input:checked{background:var(--acc)}
input:checked::after{left:23px}
button{font:inherit;font-weight:600;height:44px;padding:0 18px;border-radius:8px;border:1px solid var(--line);background:none;color:var(--acc);cursor:pointer}
button:hover{background:var(--soft)}
.del{color:var(--bad)}
:focus-visible{outline:3px solid var(--acc);outline-offset:2px}
.acc{display:flex;flex-wrap:wrap;gap:10px;margin-top:16px}
.acc form{margin:0}
.todo{flex:1 1 100%}
h3{font-size:17px;margin:30px 0 4px}
dialog{width:min(520px,100%);height:100%;max-width:none;max-height:none;margin:0 0 0 auto;padding:0 20px 32px;border:0;background:var(--bg);color:var(--ink);overscroll-behavior:contain}
dialog::backdrop{background:#0009}
.tit{position:sticky;top:0;z-index:1;display:flex;justify-content:space-between;align-items:center;background:var(--bg);padding:14px 0;border-bottom:1px solid var(--line)}
.tit h2{margin:0}
.umb{display:grid;grid-template-columns:1fr auto auto;gap:8px 12px;align-items:center;margin:14px 0}
summary{cursor:pointer;min-height:44px;padding:9px 0;color:var(--acc);font-weight:600}
pre{white-space:pre-wrap;overflow-wrap:anywhere;background:var(--soft);padding:16px;border-radius:8px;font:13px/1.6 ui-monospace,Consolas,monospace;margin:0}
@media(max-width:760px){.dos{grid-template-columns:1fr}.med{grid-template-columns:1fr 1fr}header .in{min-height:360px}h1{font-size:15px}.top{gap:8px}.top button{padding:0 10px}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<header id="cielo">
<svg viewBox="0 0 1200 400" preserveAspectRatio="xMidYMax slice" aria-hidden="true">
<g id="estrellas"><circle cx="420" cy="70" r="1.5"/><circle cx="520" cy="150" r="2"/><circle cx="610" cy="60" r="1.5"/><circle cx="700" cy="190" r="1.5"/><circle cx="760" cy="95" r="2"/><circle cx="905" cy="45" r="1.5"/><circle cx="985" cy="180" r="2"/><circle cx="1090" cy="80" r="1.5"/><circle cx="1150" cy="150" r="1.5"/></g>
<circle id="astro" cx="820" cy="130" r="44"/>
<path class="c1" d="M0 310C150 290 230 250 340 262S520 300 640 250 830 170 930 205s170 85 270 70v125H0z"/>
<path class="c2" d="M0 335c140-32 260-30 390-6s230 20 380-22 280-22 430 10v83H0z"/>
<path class="c3" d="M0 372c200-26 380-22 600-6s400 4 600-14v48H0z"/>
</svg>
<div class="in">
<div class="top"><h1>Estación Clima Pro</h1><div class="ctl"><span id="hora">%TIEMPO%</span><button id="abrir">Ajustes</button></div></div>
<div class="big"><span id="temp">%TEMPERATURA%</span><small>°C</small></div>
<p>Sensación de <span id="hi">%SENSACION%</span> °C</p>
<p>Hoy: mínima <span id="tmin">%TEMP_MIN%</span>°, máxima <span id="tmax">%TEMP_MAX%</span>°</p>
</div>
</header>
<main class="in">
<dl class="med">
<div><dt>Humedad</dt><dd><span id="hum">%HUMEDAD%</span> <small>%</small></dd><span class="mut">Hoy: <span id="hmin">%HUM_MIN%</span> a <span id="hmax">%HUM_MAX%</span></span></div>
<div><dt>Presión</dt><dd><span id="pres">%PRESION%</span> <small>hPa</small></dd><span class="mut">Hoy: <span id="pmin">%PRES_MIN%</span> a <span id="pmax">%PRES_MAX%</span></span></div>
<div><dt>Tendencia de presión</dt><dd id="tend">%TENDENCIA%</dd><span class="mut">Altitud aprox. <span id="alt">%ALTURA%</span> m</span></div>
<div><dt>Punto de rocío</dt><dd><span id="dp">%ROCIO%</span> <small>°C</small></dd></div>
</dl>

<section>
<h2>Últimos 4 días</h2>
<div class="gh" style="--c:var(--temp)"><b>Temperatura (°C)</b><span id="rt"></span></div>
<svg class="g" id="gt" style="--c:var(--temp)" tabindex="0" role="img" aria-label="Temperatura por hora"></svg>
<div class="gh" style="--c:var(--hum)"><b>Humedad (%)</b><span id="rh"></span></div>
<svg class="g" id="gh" style="--c:var(--hum)" tabindex="0" role="img" aria-label="Humedad por hora"></svg>
<details><summary>Ver mínimas y máximas por día</summary>
<table><thead><tr><th>Día</th><th>Temp. mín.</th><th>Temp. máx.</th><th>Hum. mín.</th><th>Hum. máx.</th></tr></thead><tbody id="dias"></tbody></table></details>
</section>

<section>
<h2>Estado</h2>
<div class="dos est"><div>
<div class="fila"><span>WiFi</span><b class="p" id="wifi">%ESTADO_WIFI%</b></div>
<div class="fila"><span>Sensor</span><b class="p" id="sensor">%ESTADO_SENSOR%</b></div>
<div class="fila"><span>Google Sheets</span><b class="p" id="sheets">%ESTADO_SHEETS%</b></div>
<div class="fila"><span>Alertas</span><b class="p" id="alerta">%ALERTA%</b></div>
<div class="fila"><span>Envío de datos</span><b id="estado">%ESTADO%</b></div>
</div><div>
<div class="fila"><span>Actualizaciones</span><b id="ota">%AUTO_ESTADO%</b></div>
<div class="fila"><span>Firmware</span><b><span id="version">%FIRMWARE_VERSION%</span> <span class="mut" id="actualizado">%FIRMWARE_DATE%</span></b></div>
<div class="fila"><span>Procesador</span><b id="cpu">%CPU_FREQ% MHz</b></div>
<div class="fila"><span>Red</span><b><span id="ip">%IP%</span> <span class="mut"><span id="rssi">%RSSI%</span> dBm</span></b></div>
</div></div>
</section>

<section>
<details id="diag"><summary>Diagnóstico</summary><pre id="diagText">Cargando...</pre></details>
</section>
</main>

<dialog id="menu" aria-labelledby="tm">
<div class="tit"><h2 id="tm">Ajustes</h2><button id="cerrar">Cerrar</button></div>
<h3>Medición y envío</h3>
<form class="fila" action="/setinterval" method="POST"><label for="seg">Medir cada (segundos)</label><span class="ctl"><input id="seg" type="number" name="segundos" value="%INTERVALO_SEC%" min="5" max="86400"><button>Guardar</button></span></form>
<form class="fila" action="/settimezone" method="POST"><label for="gmt">Zona horaria (UTC)</label><span class="ctl"><input id="gmt" type="number" step="0.5" name="horas" value="%GMT_OFFSET%" min="-12" max="14"><button>Guardar</button></span></form>
<form class="fila" action="/setsheetsurl" method="POST"><label for="url">URL de Google Sheets</label><span class="ctl todo"><input id="url" type="url" name="url" value="%SHEETS_URL%"><button>Guardar</button></span></form>
<div class="acc">
<form action="/toggle" method="POST" data-c="¿%TOGGLE_TEXT% de datos a Google Sheets?"><button>%TOGGLE_TEXT%</button></form>
<form action="/retry" method="POST"><button>Reintentar envío</button></form>
</div>
<h3>Alertas</h3>
<form action="/setalerts" method="POST">
<div class="umb">
<span class="mut">Avisar si</span><span class="mut">baja de</span><span class="mut">sube de</span>
<span>Temperatura (°C)</span><input type="number" step="0.1" name="tmin" value="%ALERTA_TMIN%" min="-20" max="60" aria-label="Temperatura mínima"><input type="number" step="0.1" name="tmax" value="%ALERTA_TMAX%" min="-20" max="60" aria-label="Temperatura máxima">
<span>Humedad (%)</span><input type="number" name="hmin" value="%ALERTA_HMIN%" min="0" max="100" aria-label="Humedad mínima"><input type="number" name="hmax" value="%ALERTA_HMAX%" min="0" max="100" aria-label="Humedad máxima">
</div>
<div class="fila"><label class="ctl"><input type="checkbox" name="on" value="1" %ALERTA_CHECK%> Alertas activas</label><button>Guardar alertas</button></div>
</form>
<h3>Sistema</h3>
<form class="fila sw" action="/seteco" method="POST"><label for="eco">Modo Eco <span class="mut">Baja el procesador a 80 MHz</span></label><input id="eco" type="checkbox" name="eco" value="1" %ECO_CHECK% onchange="this.form.submit()"></form>
<form class="fila sw" action="/autoupdate" method="POST"><label for="aut">Auto-actualizar <span class="mut">Instala las versiones nuevas</span></label><input id="aut" type="checkbox" name="activa" value="1" %AUTO_CHECK% onchange="this.form.submit()"></form>
<div class="acc">
<form action="/checkupdate" method="POST"><button>Buscar actualización</button></form>
<form action="/resetwifi" method="POST" data-c="¿Borrar la red WiFi guardada? Tendrás que configurarla de nuevo."><button class="del">Borrar WiFi</button></form>
</div>
</dialog>
<script>
const $=i=>document.getElementById(i),put=(i,v)=>{$(i).textContent=v},dias=['Hace 3 días','Hace 2 días','Ayer','Hoy'];
let T=[],H=[];
const json=(u,f)=>fetch(u).then(r=>r.json()).then(f).catch(console.error);

// El sol o la luna cruza el cielo segun la hora de la estacion
function cielo(hora){
  const h=parseInt(hora)+parseInt(hora.slice(3))/60;
  if(isNaN(h))return;
  const dia=h>=6.5&&h<19,x=dia?(h-6.5)/12.5:((h+5)%24)/11.5;
  $('cielo').className=h<6||h>=20?'noche':h<8?'alba':h>=18?'ocaso':'';
  // En pantallas estrechas solo se ve el centro del dibujo: se deja a la derecha del texto
  const c=$('cielo'),v=400*c.clientWidth/c.clientHeight,m=v<800,a=$('astro');
  a.setAttribute('r',m?32:44);
  a.setAttribute('cx',m?600+v*(.28+x*.12):620+x*400);
  a.setAttribute('cy',m?145-Math.sin(Math.PI*x)*35:230-Math.sin(Math.PI*x)*145);
}

// Una linea por magnitud, cada una con su propia escala
function grafica(id,lec,datos,uni){
  const s=$(id),W=s.clientWidth,A=190,v=datos.filter(n=>n!=null);
  if(!v.length){s.innerHTML='<text x="0" y="90">Aún no hay lecturas guardadas</text>';return}
  let lo=Math.min(...v),hi=Math.max(...v);
  const paso=[1,2,5,10,20,50].find(p=>(hi-lo)/p<=4)||50;
  lo=Math.floor(lo/paso)*paso;hi=Math.ceil(hi/paso)*paso;if(hi==lo)hi+=paso;
  const x=i=>34+i*(W-44)/95,y=n=>160-(n-lo)*148/(hi-lo);
  let o='',d='',c='',ult=0;
  for(let n=lo;n<=hi;n+=paso)o+=`<line x1="34" x2="${W}" y1="${y(n)}" y2="${y(n)}"/><text x="26" y="${y(n)+4}" text-anchor="end">${n}</text>`;
  dias.forEach((t,k)=>{o+=`<text x="${x(k*24)}" y="184">${W<380?t.replace('días','d'):t}</text>`+(k?`<line x1="${x(k*24)}" x2="${x(k*24)}" y1="12" y2="160"/>`:'')});
  datos.forEach((n,i)=>{
    if(n==null)return;
    const sola=datos[i-1]==null;
    d+=(sola?'M':'L')+x(i).toFixed(1)+' '+y(n).toFixed(1);
    if(sola&&datos[i+1]==null)c+=`<circle cx="${x(i)}" cy="${y(n)}" r="4"/>`;
    ult=i;
  });
  s.innerHTML=o+`<path d="${d}"/>${c}<line class="cur" y1="12" y2="160"/><circle class="pt" r="5"/>`;
  const ver=i=>{
    if(datos[i]==null)return;
    s.i=i;
    const l=s.querySelector('.cur'),p=s.querySelector('.pt');
    l.setAttribute('x1',x(i));l.setAttribute('x2',x(i));
    p.setAttribute('cx',x(i));p.setAttribute('cy',y(datos[i]));
    put(lec,`${dias[i/24|0]}, ${i%24} h: ${datos[i]} ${uni}`);
  };
  s.onpointermove=s.onpointerdown=e=>{
    const q=(e.clientX-s.getBoundingClientRect().left-34)*95/(W-44);
    let m=ult;datos.forEach((n,i)=>{if(n!=null&&Math.abs(i-q)<Math.abs(m-q))m=i});ver(m);
  };
  s.onpointerleave=()=>ver(ult);
  s.onkeydown=e=>{
    const k={ArrowLeft:-1,ArrowRight:1}[e.key];if(!k)return;
    e.preventDefault();let i=s.i+k;while(i>=0&&i<96&&datos[i]==null)i+=k;ver(i);
  };
  ver(ult);
}
function pintar(){grafica('gt','rt',T,'°C');grafica('gh','rh',H,'%')}

function historial(){json('/data.json',d=>{
  const une=k=>[3,2,1,0].flatMap(n=>d[k+n].slice(0,24));
  T=une('t');H=une('h');pintar();
  $('dias').replaceChildren(...dias.map((t,k)=>{
    const f=document.createElement('tr'),ex=a=>{const v=a.slice(k*24,k*24+24).filter(n=>n!=null);return v.length?[Math.min(...v),Math.max(...v)]:['--','--']};
    [t,...ex(T),...ex(H)].forEach(v=>f.insertCell().textContent=v);return f;
  }).reverse());
})}

const punto=(i,c)=>{$(i).className='p '+c};
function marcar(){
  const w=$('wifi').textContent,s=$('sheets').textContent;
  punto('wifi',w=='Conectado'?'ok':'bad');
  punto('sensor',$('sensor').textContent=='OK'?'ok':'bad');
  punto('sheets',s=='OK'?'ok':s.startsWith('Error')?'bad':'warn');
  punto('alerta',$('alerta').textContent=='Sin alertas'?'ok':'bad');
  cielo($('hora').textContent);
}
function actual(){json('/api/current',d=>{
  for(const k of ['temp','hum','pres','hi','dp','alt','wifi','sensor','sheets','hora','ip','rssi','estado','version','actualizado','tend','alerta'])put(k,d[k]);
  for(const k of ['temp','hum','pres','hi','dp'])put(k,d[k].toFixed(1));
  put('tmax',d.tmax<-50?'--':d.tmax);put('tmin',d.tmin>99?'--':d.tmin);
  put('hmax',d.hmax<1?'--':d.hmax);put('hmin',d.hmin>99?'--':d.hmin);
  put('pmax',d.pmax<1?'--':d.pmax);put('pmin',d.pmin>1999?'--':d.pmin);
  if(d.pendientes)put('sheets',d.sheets+' ('+d.pendientes+' pendientes)');
  put('cpu',d.cpu+' MHz'+(d.eco?' (Eco)':''));
  put('ota',d.ota+(d.otaPct>=0?' '+d.otaPct+'%':'')+(d.otaVer?' ('+d.otaVer+')':'')+(d.otaAuto?'':', en pausa'));
  marcar();
  if(d.pendientes&&d.sheets=='OK')punto('sheets','warn');
})}
function diagnostico(){json('/api/diag',d=>{
  const f=(k,v)=>(k+':').padEnd(16)+v;
  put('diagText',[
    f('Versión',d.version+'  ('+d.build+')'),f('Fecha',d.fecha+' '+d.hora),f('Encendida',d.uptime+' s'),
    f('RAM libre',d.heap+' B (mín '+d.heapMin+', bloque '+d.heapMax+')'),f('Último reinicio',d.reset),
    f('WiFi',d.ssid+' canal '+d.canal+' ('+d.rssi+' dBm)'),f('MAC',d.mac),
    f('Intervalo',d.intervalo+' s, envío '+(d.enviar?'activo':'en pausa')),f('Zona horaria','UTC '+d.gmt+' h'),
    f('Pendientes',d.pendientes),f('Flash',d.flash+' B, programa '+d.sketch+', libre '+d.sketchLibre),
    f('CPU / SDK',d.cpu+' MHz  '+d.sdk),f('Último fallo',d.fallo),'','Eventos:',...d.log.split(' | ')].join('\n'));
})}
// Todo lo que cambia algo esta en el menu; lo delicado, ademas, se confirma
const m=$('menu');
$('abrir').onclick=()=>m.showModal();
$('cerrar').onclick=()=>m.close();
m.onclick=e=>{if(e.target==m&&e.clientX<m.getBoundingClientRect().left)m.close()};
document.querySelectorAll('[data-c]').forEach(f=>f.onsubmit=()=>confirm(f.dataset.c));
marcar();historial();actual();diagnostico();
addEventListener('resize',()=>{pintar();cielo($('hora').textContent)});
setInterval(historial,15000);setInterval(actual,10000);setInterval(()=>{if($('diag').open)diagnostico()},20000);
</script>
</body>
</html>
)rawliteral";

#endif
