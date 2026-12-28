#!/usr/bin/env python3
"""Genera Visor_A2.html sin red ni dependencias. Usar con los renders de A2."""
import base64
import csv
import json
import re
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
CAD = HERE.parent / "KiCad"
OUT = HERE / "Visor_A2.html"


def rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def sources():
    files = [
        ("Codol_A2_Frontal.png", 872, 782),
        ("Codol_A2_Bauber_2027.png", 1064, 956),
        ("Montaje.svg", 1, 1),
    ]
    images = []
    for name, side, diameter in files:
        data = (CAD/name).read_bytes()
        kind = "svg+xml" if name.endswith(".svg") else "png"
        if kind == "png" and struct.unpack(">II", data[16:24]) != (side, side):
            raise ValueError(f"Hay que recalibrar el contorno de {name}")
        # El borde del disco está centrado y deja un margen transparente en PNG.
        images.append({"src": f"data:image/{kind};base64," + base64.b64encode(data).decode(),
                       "ratio": side/diameter})
    return images


def components():
    positions = rows(CAD/"Posicion_KiCad.csv")
    catalog = {r: part for part in rows(CAD/"Catalogo.csv") for r in part["Posiciones"].split()}
    mounted = {r["Designator"] for r in rows(HERE/"Codol_A2_CPL.csv")}
    if mounted != set(catalog) or len(mounted) != 79 or len(positions) != 94:
        raise ValueError("Revisar el catálogo y el CPL de A2")
    names = {
        "U1":"Módulo ESP32-S3", "U2":"Cargador de batería", "U3":"Convertidor de 3,3 V",
        "U4":"Regulador de 1,8 V", "U5":"Adaptador de niveles I²S", "U6":"Adaptador de señal WAKE",
        "U7":"Amplificador de audio", "U8":"Expansor de entradas y salidas",
        "U9":"Alimentación de pantalla", "U11":"Supervisor de temperatura",
        "MK1":"Micrófono digital", "J1":"Flex de pantalla", "J2":"Puerto USB-C",
        "J3":"Batería · BAT+, NTC, GND", "J4":"Altavoz diferencial",
        "JP1":"Permiso de carga · abierto", "JP2":"USB500 · abierto", "SW1":"Pulsador externo",
        "Q1":"Control de luz de fondo", "Q2":"Aislamiento de SDA táctil",
        "Q3":"Aislamiento de SCL táctil", "Q4":"Inhibición de carga", "L1":"Inductor de potencia",
        "D1":"Protección USB D−", "D2":"Protección USB D+",
    }
    nets = {}
    for row in rows(CAD/"Conexiones.csv"):
        for end in row["Terminales"].split():
            ref, pin = end.split(".")
            nets.setdefault(ref, []).append((int(pin), row["Red"]))
    parts = []
    for pos in positions:
        ref = pos["Ref"]
        cat = catalog.get(ref, {})
        prefix, n = re.fullmatch(r"([A-Z]+)(\d+)", ref).groups()
        label = names.get(ref, {"C":"Condensador", "R":"Resistencia", "TP":"Punto de prueba"}.get(prefix))
        group = "PCBA" if ref in mounted else "Prueba" if prefix == "TP" else "Manual"
        parts.append({"ref": ref, "title": label, "group": group,
                      "value": pos["Val"], "pkg": pos["Package"], "code": cat.get("LCSC",""),
                      "mpn": cat.get("MPN contrastado",""), "x": float(pos["PosX"]),
                      "y": float(pos["PosY"]), "rot": float(pos["Rot"]) % 360,
                      "pins": sorted(nets[ref]),
                      "order": (["U","MK","J","JP","SW","Q","D","L","R","C","TP"].index(prefix),int(n))})
    return sorted(parts, key=lambda p:p["order"])


PAGE = r'''<!doctype html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data:; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>Còdol · Visor de placa A2</title>
<style>
*{box-sizing:border-box}
:root{color-scheme:dark;--bg:#101614;--panel:#161e1c;--edge:#303c38;--text:#f0f5ef;--muted:#a9b8b0;--accent:#c5f58a;--mono:ui-monospace,SFMono-Regular,Consolas,monospace}
body{margin:0;background:var(--bg);color:var(--text);font:14px/1.45 -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
button,input,select{font:inherit;color:inherit}button,select{cursor:pointer}button{background:none;border:0;padding:0}
button:hover,select:hover{color:var(--accent)}:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
header,.brand,.capsule,.switch,.tools,.hint,.bar,.filter,.part,.head,.stats{display:flex;align-items:center}
header{height:76px;padding:0 clamp(16px,3vw,46px);gap:20px;border-bottom:1px solid var(--edge)}
.brand{gap:12px;font-size:26px;font-weight:650;letter-spacing:-1px}
.brand svg{height:36px;width:36px;color:var(--accent)}
.brand b{font:600 12px var(--mono);letter-spacing:.5px;background:#2e402b;padding:5px 8px;color:var(--accent);border-radius:6px}
.stats{gap:20px;margin-left:auto;color:var(--muted);font:12px var(--mono);white-space:nowrap}
.capsule{gap:8px;font-size:12px;color:#dbe5d8}.capsule i{width:7px;height:7px;border-radius:100%;background:var(--accent)}
main{display:grid;grid-template-columns:minmax(0,1fr) clamp(326px,29vw,420px);height:calc(100vh - 76px);height:calc(100dvh - 76px);min-height:560px}
.board{min-width:0;display:grid;grid-template-rows:auto minmax(0,1fr) auto;overflow:hidden}
.bar,.hint{justify-content:space-between;gap:14px;padding:16px clamp(14px,2.4vw,36px)}
.switch,.tools{background:#1b2522;border:1px solid var(--edge);border-radius:11px;padding:4px;gap:3px}
.switch button,.tools button{padding:9px 16px;font-weight:550;font-size:13px;border-radius:7px}
.switch button[aria-pressed=true]{background:var(--accent);color:#152218}
.tools button{min-width:34px;padding:4px 8px;line-height:26px;font-size:20px}
.tools #fit{font-size:12px;padding:4px 12px;border-left:1px solid var(--edge);border-radius:0}
#zoom{min-width:48px;text-align:center;font:13px var(--mono)}
#stage{position:relative;overflow:hidden;isolation:isolate;cursor:grab;touch-action:none;user-select:none;background:radial-gradient(circle at center,#1d2c26 0%,transparent 73%),radial-gradient(#303c37 .85px,transparent 1px);background-size:auto,20px 20px}
#stage.dragging{cursor:grabbing}
#view{position:absolute;height:auto;pointer-events:none;transform-origin:center;filter:drop-shadow(0 13px 15px #0005)}
#marker,#hover{position:absolute;pointer-events:none;transform:translate(-50%,-50%);border-radius:50%;border:2px solid var(--accent);width:29px;height:29px;box-shadow:0 0 0 4px #0e201f88,0 0 0 8px #c5f58a44;background:#c5f58a26}
#marker::before{content:"";position:absolute;inset:10px;background:var(--accent);border-radius:50%;box-shadow:0 0 0 1px #101614}
#marker span,#hover span{position:absolute;bottom:calc(100% + 10px);left:50%;transform:translateX(-50%);background:var(--accent);color:#102015;padding:4px 8px;font:700 13px var(--mono);border-radius:5px;white-space:nowrap}
#hover{border-color:white;width:16px;height:16px;box-shadow:0 0 0 2px #151b18}
#hover span{background:white;font:600 12px var(--mono)}
#legend{position:absolute;left:16px;bottom:10px;display:grid;gap:3px;pointer-events:none;color:#dae6df;font:11px var(--mono);text-shadow:0 1px 3px #000}
#ruler{height:6px;border:1px solid;border-top:none;box-shadow:0 1px 0 #111}
#stageNote{position:absolute;right:13px;top:10px;max-width:70%;background:#17251fe6;color:#e6eee8;padding:5px 10px;border-radius:6px;font-size:12px;pointer-events:none}
.hint{color:var(--muted);font-size:12px;padding-block:14px}
#cursor{font:12px var(--mono);white-space:nowrap}
aside{min-height:0;background:var(--panel);border-left:1px solid var(--edge);display:flex;flex-direction:column}
.panel{padding:22px 20px 14px}.head{justify-content:space-between;gap:8px}
h1,h2,p{margin:0}h1{font-size:19px;letter-spacing:-.4px}#count{font:12px var(--mono);color:var(--muted)}
.search{display:flex;align-items:center;gap:9px;border-radius:9px;border:1px solid #405149;background:#101815;margin:16px 0 10px;padding:0 12px}
.search:focus-within{border-color:var(--accent)}.search svg{flex:none;color:var(--muted)}
input{padding:11px 0;min-width:0;width:100%;background:transparent;border:0;font-size:14px}input:focus-visible{outline:0}
input::placeholder{color:#93a69c}.filter{gap:5px}.filter button{padding:6px 9px;border-radius:6px;color:var(--muted);font-size:12px}
.filter button[aria-pressed=true]{background:#354638;color:var(--accent)}
#list{overflow:auto;min-height:82px;flex:1;scrollbar-color:#4b5c53 transparent;border-top:1px solid var(--edge)}
.part{gap:14px;padding:12px 20px;width:100%;text-align:left;border-bottom:1px solid #29342f}
.part:hover,.part[aria-pressed=true]{background:#24332a;color:var(--text)}
.part[aria-pressed=true]{box-shadow:inset 3px 0 var(--accent)}
.part b,.ref{font:600 13px var(--mono);border:1px solid #3c5143;color:var(--accent);min-width:48px;text-align:center;background:#202e24;padding:6px 4px;border-radius:6px}
.part span{min-width:0;flex:1}.part strong,.part small{display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.part strong{font-size:14px;font-weight:550}.part small{color:var(--muted);font:11.5px/1.65 var(--mono);margin-top:2px}.part i{font:20px sans-serif;color:#70867b}
#details{padding:16px 20px;border-top:1px solid #37483f;background:#1a2620;overflow:auto;max-height:46%;font-size:13px}
#details .head{margin-bottom:10px}#details .head strong{flex:1}
#close{font-size:20px;line-height:20px;width:26px}#meta{font:12px/1.6 var(--mono);overflow-wrap:anywhere;color:#d9e7de}
#pins{display:flex;flex-wrap:wrap;gap:5px;margin-top:10px}
#pins button{font:11px var(--mono);padding:4px 6px;border:1px solid #394f42;border-radius:5px}
#pins button b{color:var(--accent);margin-right:5px}
#empty{padding:25px 20px;color:var(--muted)}
#notice{color:#d7c6a5;padding:12px 20px;font-size:12px;background:#25261e;border-top:1px solid #413f2e}
@media(max-width:800px){
header{height:58px;gap:8px}.brand{font-size:22px;gap:8px}.brand svg{width:28px}.stats{gap:7px;font-size:10px}.stats span:last-child,.capsule{display:none}
main{display:block;height:auto;min-height:0}.board{height:56vh;height:56dvh;min-height:330px}.bar{padding:9px 10px;gap:6px}
.switch,.tools{padding:2px;gap:0}.switch button{padding:8px clamp(6px,2vw,13px);font-size:12px}.tools button{min-width:26px;font-size:17px;padding:3px}
.tools #fit{padding:3px 6px;font-size:11px}#zoom{min-width:37px;font-size:11px}.hint{padding:7px 12px;font-size:11px}#cursor{display:none}
aside{height:62vh;height:62dvh;min-height:415px;border:0;border-top:1px solid var(--edge)}.panel{padding:12px 14px 8px}
.search{margin:9px 0 6px}input{font-size:16px;padding:8px 0}.part{padding:9px 14px}#details{order:1;max-height:34%;padding:10px 14px}#list{order:2}#notice{order:3}#list{min-height:78px}
}
</style></head>
<body>
<header><div class="brand"><svg viewBox="0 0 36 36" fill="none" stroke="currentColor" stroke-width="2.1" aria-hidden="true"><circle cx="18" cy="18" r="16"/><circle cx="18" cy="18" r="8"/><path d="M2 18h8m16 0h8M18 2v8m0 16v8"/><circle cx="18" cy="18" r="2" fill="currentColor"/></svg>Còdol <b>A2</b></div>
<div class="stats"><span>Ø 60 mm</span><span>6 capas</span><span>FR-4 · 1,6 mm</span></div><div class="capsule"><i></i>Visor sin conexión</div></header>
<main><section class="board" aria-label="Inspección de la placa">
<div class="bar"><div class="switch" aria-label="Vista"><button data-side="0">Frontal</button><button data-side="1">Reverso</button><button data-side="2">Plano</button></div>
<div class="tools"><button id="minus" aria-label="Alejar">−</button><span id="zoom">100%</span><button id="plus" aria-label="Acercar">+</button><button id="fit">Ajustar</button></div></div>
<div id="stage" tabindex="0" aria-label="Placa. Usa la rueda para acercar, arrastra para mover o selecciona una referencia.">
<img id="view" alt="Placa Còdol A2" draggable="false">
<div id="marker" hidden><span></span></div><div id="hover" hidden><span></span></div>
<div id="legend"><span id="mm"></span><span id="ruler"></span></div><div id="stageNote" hidden></div></div>
<div class="hint"><span>Selecciona una pieza · Arrastra para mover · Pellizca o usa la rueda</span><span id="cursor">X · Y en mm</span></div></section>
<aside><div class="panel"><div class="head"><h1>Referencias</h1><span id="count" aria-live="polite"></span></div>
<label class="search"><svg width="17" height="17" viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><circle cx="8" cy="8" r="6"/><path d="m13 13 5 5"/></svg><input id="query" type="search" placeholder="Referencia, valor, red o LCSC" aria-label="Buscar referencias" autocomplete="off"></label>
<div class="filter"><button data-group="">Todas</button><button data-group="PCBA">PCBA · 79</button><button data-group="Manual">Manual · 5</button><button data-group="Prueba">Prueba · 10</button></div></div>
<div id="list"></div>
<div id="details" hidden><div class="head"><span class="ref" id="reference"></span><strong id="title"></strong><button id="close" aria-label="Cerrar ficha">×</button></div>
<div id="meta"></div><div id="pins"></div></div>
<div id="notice">Prototipo de banco · JP1 y JP2 abiertos. Usar simulador de batería.</div>
</aside></main>
<script>
const parts=__PARTS__, pictures=__IMAGES__;
const el=id=>document.getElementById(id), stage=el('stage'), view=el('view'), query=el('query'), list=el('list');
const norm=v=>v.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'').trim();
const clamp=(v,l,h)=>Math.max(l,Math.min(v,h));
const fmt=n=>n.toLocaleString('es-ES',{minimumFractionDigits:2,maximumFractionDigits:3});
let side=0,z=1,dx=0,dy=0,selected=null,group='',shown=[],moving=false;
const scale=()=>Math.min(stage.clientWidth,stage.clientHeight)*.87*z/60;
function center(p){return [stage.clientWidth/2+dx+(side===1?-1:1)*(p.x-30)*scale(),stage.clientHeight/2+dy+(30-p.y)*scale()]}
function mark(id,p){
 const node=el(id);node.hidden=!p;if(!p)return;
 const [x,y]=center(p);node.style.left=x+'px';node.style.top=y+'px';node.firstElementChild.textContent=p.ref;
}
function draw(){
 const unit=scale(),w=60*unit*pictures[side].ratio;
 dx=clamp(dx,-unit*30,unit*30);dy=clamp(dy,-unit*30,unit*30);
 view.style.width=w+'px';view.style.left=(stage.clientWidth/2+dx-w/2)+'px';view.style.top=(stage.clientHeight/2+dy-w/2)+'px';
 el('zoom').textContent=Math.round(z*100)+'%';
 const ruler=unit<11?10:unit<23?5:unit<45?2:1;
 el('mm').textContent=ruler+' mm';el('ruler').style.width=ruler*unit+'px';
 mark('marker',selected);mark('hover',null);
}
function fit(){z=1;dx=0;dy=0;draw()}
function focusOn(p){
 if(!p)return;z=Math.max(2.15,z);dx=(side===1?1:-1)*(p.x-30)*scale();dy=(p.y-30)*scale();draw();
}
function setSide(n){
 if(side!==n&&((side===1)!==(n===1)))dx=-dx;
 side=n;view.src=pictures[n].src;view.alt=['Cara de montaje','Reverso con marca bauber.xyz 2027','Plano superior de montaje'][n];
 document.querySelectorAll('[data-side]').forEach(b=>b.setAttribute('aria-pressed',+b.dataset.side===side));
 el('stageNote').hidden=side!==1;el('stageNote').textContent='Referencias proyectadas desde el frontal';draw();
}
function choose(p,focus){
 selected=p;el('details').hidden=!p;mark('marker',p);
 for(const btn of list.children)btn.setAttribute('aria-pressed',!!p&&btn.dataset.ref===p.ref);
 if(!p)return;
 el('reference').textContent=p.ref;el('title').textContent=p.title;
 const lines=[p.mpn||p.value,p.code?[p.code,p.pkg,p.group].join(' · '):[p.pkg,p.group].join(' · '),
 'X '+fmt(p.x)+'   Y '+fmt(p.y)+' mm · '+p.rot+'°'];
 el('meta').replaceChildren();for(const line of lines){const d=document.createElement('div');d.textContent=line;el('meta').append(d)}
 const pins=el('pins');pins.replaceChildren();
 for(const [number,net] of p.pins){const b=document.createElement('button'),n=document.createElement('b');n.textContent=number;
 b.append(n,net);b.title='Filtrar por la red '+net;b.onclick=()=>{group='';query.value=net;filter()};pins.append(b)}
 el('details').scrollTop=0;
 if(focus)focusOn(p);
}
function filter(){
 const q=norm(query.value);shown=parts.filter(p=>(!group||p.group===group)&&norm([p.ref,p.title,p.value,p.code,p.pkg,p.mpn,...p.pins.map(x=>x[1])].join(' ')).includes(q));
 const rank=p=>norm(p.ref)===q?0:norm(p.ref).startsWith(q)?1:2;
 shown.sort((a,b)=>rank(a)-rank(b));el('count').textContent=shown.length+' de '+parts.length;
 document.querySelectorAll('[data-group]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.group===group));
 list.replaceChildren();list.scrollTop=0;
 for(const p of shown){
 const b=document.createElement('button');b.className='part';b.dataset.ref=p.ref;b.setAttribute('aria-pressed',p===selected);
 b.innerHTML='<b></b><span><strong></strong><small></small></span><i>›</i>';
 b.firstChild.textContent=p.ref;b.querySelector('strong').textContent=p.title;b.querySelector('small').textContent=p.value+(p.code?' · '+p.code:'');
 b.onclick=()=>{choose(p,true);if(innerWidth<=800)stage.scrollIntoView({block:'center',behavior:'smooth'})};
 b.onmouseenter=()=>mark('hover',p===selected?null:p);b.onmouseleave=()=>mark('hover',null);list.append(b)
 }
 if(!shown.length){const d=document.createElement('p');d.id='empty';d.textContent='Sin coincidencias. Cambia la búsqueda o el filtro.';list.append(d)}
}
function zoom(target,x=stage.clientWidth/2,y=stage.clientHeight/2){
 const next=clamp(target,1,10),r=next/z;
 dx=(x-stage.clientWidth/2)*(1-r)+dx*r;dy=(y-stage.clientHeight/2)*(1-r)+dy*r;
 z=next;if(z===1){dx=0;dy=0}draw()
}
function local(e){const rect=stage.getBoundingClientRect();return [e.clientX-rect.left,e.clientY-rect.top]}
function point(x,y){
 const px=30+(side===1?-1:1)*(x-stage.clientWidth/2-dx)/scale(),py=30-(y-stage.clientHeight/2-dy)/scale();
 el('cursor').textContent=Math.hypot(px-30,py-30)<=30?'X '+fmt(px)+' · Y '+fmt(py)+' mm':'X · Y en mm';
 let best=null,dist=Math.max(1.65,14/scale());
 for(const p of parts){const d=Math.hypot(px-p.x,py-p.y);if(d<dist){dist=d;best=p}}
 if(!best)for(const [ref,w,h] of [['U1',18,19.2],['J1',24.5,7],['J2',9,7.35]]){
 const p=parts.find(k=>k.ref===ref);if(Math.abs(px-p.x)<=w/2&&Math.abs(py-p.y)<=h/2)return p}
 return best;
}
const fingers=new Map();
let start,pinch;
const span=()=>{const [a,b]=fingers.values();return Math.hypot(a[0]-b[0],a[1]-b[1])};
stage.onpointerdown=e=>{
 if(e.button!==0)return;stage.setPointerCapture(e.pointerId);const pos=local(e);fingers.set(e.pointerId,pos);
 if(fingers.size===1){start=pos;moving=false}else{pinch=span();moving=true}stage.classList.add('dragging')
};
stage.onpointermove=e=>{
 const [x,y]=local(e),old=fingers.get(e.pointerId);
 if(!old){const p=point(x,y);mark('hover',p===selected?null:p);stage.style.cursor=p?'pointer':'grab';return}
 fingers.set(e.pointerId,[x,y]);
 if(fingers.size>1){const next=span(),[a,b]=fingers.values();if(pinch>0)zoom(z*next/pinch,(a[0]+b[0])/2,(a[1]+b[1])/2);pinch=next;return}
 if(Math.hypot(x-start[0],y-start[1])>4)moving=true;
 if(moving){dx+=x-old[0];dy+=y-old[1];draw()}
};
function release(e){
 if(!fingers.has(e.pointerId))return;fingers.delete(e.pointerId);
 if(!fingers.size){stage.classList.remove('dragging');if(!moving&&e.type==='pointerup'){
 const p=point(...local(e));if(p&&!shown.includes(p)){group='';query.value='';filter()}choose(p,false);
 if(p){const b=list.querySelector('[aria-pressed=true]');if(b)list.scrollTop=b.offsetTop-list.firstElementChild.offsetTop-list.clientHeight/2+b.clientHeight/2}
 }}
}
stage.onpointerup=release;stage.onpointercancel=release;
stage.onpointerleave=()=>{mark('hover',null);el('cursor').textContent='X · Y en mm'};
stage.addEventListener('wheel',e=>{e.preventDefault();zoom(z*Math.exp(-clamp(e.deltaY,-150,150)*.003),...local(e))},{passive:false});
stage.ondblclick=e=>zoom(z*1.6,...local(e));
el('fit').onclick=fit;el('minus').onclick=()=>zoom(z/1.35);el('plus').onclick=()=>zoom(z*1.35);el('close').onclick=()=>choose(null);
document.querySelectorAll('[data-side]').forEach(b=>b.onclick=()=>setSide(+b.dataset.side));
document.querySelectorAll('[data-group]').forEach(b=>b.onclick=()=>{group=b.dataset.group;filter()});
query.oninput=filter;query.onkeydown=e=>{if(e.key==='Enter'&&shown.length){choose(shown[0],true);query.blur()}};
document.onkeydown=e=>{if(e.key==='Escape'){query.value='';group='';choose(null);filter();fit();return}
 if(e.target===query)return;
 if(e.key==='/'){e.preventDefault();query.focus()}else if(e.key==='+'||e.key==='=')zoom(z*1.35);else if(e.key==='-')zoom(z/1.35);else if(e.key==='0')fit();
};
new ResizeObserver(()=>{if(selected&&z>1)focusOn(selected);else draw()}).observe(stage);filter();setSide(0);
</script></body></html>'''


def main():
    def js(obj):
        return json.dumps(obj, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    html = PAGE.replace("__PARTS__", js(components())).replace("__IMAGES__", js(sources()))
    raw = html.encode("utf-8")
    if len(raw) > 1_500_000:
        raise ValueError("El visor excede 1,5 MB")
    OUT.write_bytes(raw)
    print(f"{OUT.name} · {len(raw)} bytes · 94 referencias · 3 vistas")


if __name__ == "__main__":
    main()
