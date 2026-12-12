#pragma once

namespace pvz2native {

inline const char kSandboxEditorHtml[] = R"SBHTML(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sandbox Editor</title>
<link rel="icon" type="image/png" href="/favicon.png">
<style>
:root{
  /* Material 3 Dark — Botanical Lawn Green tonal palette */
  --md-bg:#11140f;
  --md-surf:#11140f;
  --md-surf-low:#191d16;
  --md-surf-mid:#1d211a;
  --md-surf-high:#282b24;
  --md-surf-highest:#32362e;
  --md-primary:#a1d584;
  --md-on-primary:#123800;
  --md-primary-c:#265111;
  --md-on-primary-c:#bcf29d;
  --md-sec-c:#3c4b35;
  --md-on-sec-c:#d8e7cb;
  --md-tert:#a0cfd0;
  --md-tert-c:#1e4e4f;
  --md-on-tert-c:#bcebed;
  --md-err:#ffb4ab;
  --md-err-c:#93000a;
  --md-on-err-c:#ffdad6;
  --md-on-surf:#e1e4da;
  --md-on-surf-v:#c3c8bc;
  --md-outline:#8d9387;
  --md-outline-v:#43483e;
  --md-inv-surf:#e1e4da;
  --md-inv-on-surf:#2e312b;
  --md-elev-1:0 1px 2px rgba(0,0,0,.30),0 1px 3px 1px rgba(0,0,0,.15);
  --md-elev-3:0 4px 8px 3px rgba(0,0,0,.22),0 1px 3px rgba(0,0,0,.32);
}
[data-theme="light"]{
  --md-bg:#f8faf0;
  --md-surf:#f8faf0;
  --md-surf-low:#f2f5ea;
  --md-surf-mid:#ecefe4;
  --md-surf-high:#e6e9df;
  --md-surf-highest:#e1e4da;
  --md-primary:#3c6925;
  --md-on-primary:#ffffff;
  --md-primary-c:#bcf29d;
  --md-on-primary-c:#0a2100;
  --md-sec-c:#d8e7cb;
  --md-on-sec-c:#131f0d;
  --md-tert:#386667;
  --md-tert-c:#bcebed;
  --md-on-tert-c:#002021;
  --md-err:#ba1a1a;
  --md-err-c:#ffdad6;
  --md-on-err-c:#410002;
  --md-on-surf:#191d16;
  --md-on-surf-v:#43483e;
  --md-outline:#73796d;
  --md-outline-v:#c3c8bc;
  --md-inv-surf:#2e312b;
  --md-inv-on-surf:#eff2e7;
  --md-elev-1:0 1px 2px rgba(0,0,0,.12),0 1px 3px 1px rgba(0,0,0,.08);
  --md-elev-3:0 4px 10px 2px rgba(0,0,0,.14),0 1px 3px rgba(0,0,0,.12);
}
*{box-sizing:border-box}
html,body{
  margin:0;height:100%;background:var(--md-bg);color:var(--md-on-surf);
  font-family:"Roboto","Segoe UI Variable","Segoe UI",system-ui,-apple-system,sans-serif;
  font-size:14px;line-height:1.4;-webkit-font-smoothing:antialiased;overflow:hidden;
  transition:background .18s,color .18s;
}
button,input,select{font:inherit;color:inherit}
::-webkit-scrollbar{width:8px;height:8px}
::-webkit-scrollbar-track{background:transparent}
::-webkit-scrollbar-thumb{background:var(--md-outline-v);border-radius:999px}
::-webkit-scrollbar-thumb:hover{background:var(--md-outline)}

.app{display:flex;flex-direction:column;height:100vh}

/* M3 Top App Bar */
.topbar{
  display:flex;align-items:center;gap:10px;padding:12px 20px;
  background:var(--md-surf-low);border-bottom:1px solid var(--md-outline-v);
  flex-shrink:0;flex-wrap:wrap;
}
.brand{display:flex;align-items:center;gap:12px;margin-right:auto}
.brand-icon{
  width:38px;height:38px;border-radius:12px;background:var(--md-primary-c);color:var(--md-on-primary-c);
  display:grid;place-items:center;font-size:19px;font-weight:700;flex-shrink:0;overflow:hidden;
}
.brand-icon img{width:100%;height:100%;object-fit:cover;display:block}
.brand h1{margin:0;font-size:19px;font-weight:600;color:var(--md-on-surf);letter-spacing:-.2px}
.pill{
  display:inline-flex;align-items:center;gap:8px;padding:5px 12px;border-radius:999px;
  background:var(--md-surf-high);border:1px solid var(--md-outline-v);
  font-size:12px;font-weight:500;color:var(--md-on-surf-v);
}
.dot{width:8px;height:8px;border-radius:50%;background:var(--md-err)}
.dot.ok{background:#4cd964;box-shadow:0 0 8px rgba(76,217,100,.6)}
.dot.warn{background:#f5b841;box-shadow:0 0 8px rgba(245,184,65,.55)}

/* M3 Buttons (Pill Tonal / Outlined / Extended FAB) */
.btn{
  border:none;border-radius:999px;padding:9px 16px;font-weight:500;font-size:13px;cursor:pointer;
  display:inline-flex;align-items:center;gap:7px;letter-spacing:.1px;
  background:var(--md-sec-c);color:var(--md-on-sec-c);
  transition:background .14s,box-shadow .14s,transform .06s,filter .12s;
}
.btn:hover{filter:brightness(1.07);box-shadow:var(--md-elev-1)}
.btn:active{transform:scale(.98)}
.btn-icon{
  width:38px;height:38px;padding:0;justify-content:center;border-radius:999px;
  background:var(--md-surf-high);color:var(--md-on-surf);border:1px solid var(--md-outline-v);
}
.bgm-pill{
  display:inline-flex;align-items:center;gap:8px;padding:4px 12px 4px 6px;border-radius:999px;
  background:var(--md-surf-high);border:1px solid var(--md-outline-v);font-size:12px;color:var(--md-on-surf-v);
}
.bgm-btn{
  width:28px;height:28px;border-radius:999px;border:none;cursor:pointer;
  background:var(--md-primary-c);color:var(--md-on-primary-c);display:grid;place-items:center;font-size:12px;font-weight:700;
}
.bgm-btn:hover{filter:brightness(1.1)}
.bgm-vol{width:64px;accent-color:var(--md-primary);cursor:pointer}
.bgm-credit{color:var(--md-on-surf-v);text-decoration:none;font-weight:500;white-space:nowrap}
.bgm-credit:hover{color:var(--md-primary);text-decoration:underline}
.btn-play{
  border-radius:16px;padding:10px 20px;font-size:14px;font-weight:600;
  background:var(--md-primary);color:var(--md-on-primary);box-shadow:var(--md-elev-3);
}
.btn-green{background:var(--md-primary-c);color:var(--md-on-primary-c)}
.btn-red{background:var(--md-err-c);color:var(--md-on-err-c)}
.btn-sm{padding:6px 12px;font-size:12px}

/* M3 Navigation Bar / Pill Tabs */
.tabs{
  display:flex;gap:8px;padding:10px 20px;background:var(--md-surf);flex-shrink:0;
}
.tab{
  padding:8px 18px;border-radius:999px;background:transparent;color:var(--md-on-surf-v);
  border:1px solid transparent;cursor:pointer;font-weight:500;font-size:13px;
  display:inline-flex;align-items:center;gap:6px;transition:background .14s,color .14s;
}
.tab:hover:not(.soon){background:var(--md-surf-high)}
.tab.active{background:var(--md-sec-c);color:var(--md-on-sec-c);font-weight:600}
.tab.soon{opacity:.52;cursor:default}
.tab .badge{
  font-size:10px;font-weight:600;background:var(--md-surf-highest);color:var(--md-on-surf-v);
  padding:2px 8px;border-radius:999px;
}

/* M3 3-Column Tonal Cards Workspace */
.workspace{display:grid;grid-template-columns:292px 308px 1fr;gap:14px;padding:4px 20px 18px;flex:1;min-height:0}
.col{
  background:var(--md-surf-low);border:1px solid var(--md-outline-v);border-radius:22px;
  display:flex;flex-direction:column;min-height:0;overflow:hidden;
}
.col-head{
  padding:14px 18px;background:var(--md-surf-mid);border-bottom:1px solid var(--md-outline-v);
  display:flex;align-items:center;justify-content:space-between;gap:8px;flex-shrink:0;
}
.col-head h2{margin:0;font-size:15px;font-weight:600;color:var(--md-on-surf);letter-spacing:-.1px}
.col-body{padding:14px 16px;overflow-y:auto;flex:1;min-height:0}

/* M3 Outlined Fields & Chips */
.field{margin-bottom:13px}
.field label{display:block;font-size:12px;color:var(--md-on-surf-v);margin-bottom:5px;font-weight:500}
.field input[type="text"],.field input[type="number"],.field select{
  width:100%;background:var(--md-surf);border:1px solid var(--md-outline-v);
  border-radius:12px;padding:9px 12px;color:var(--md-on-surf);transition:border-color .14s,box-shadow .14s;
}
.field input:focus,.field select:focus{
  outline:none;border-color:var(--md-primary);box-shadow:0 0 0 2px rgba(161,213,132,.22);
}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-top:7px}
.chip{
  padding:4px 11px;border-radius:8px;background:var(--md-surf-mid);border:1px solid var(--md-outline-v);
  font-size:12px;font-weight:500;cursor:pointer;color:var(--md-on-surf-v);transition:background .12s,color .12s;
}
.chip:hover{background:var(--md-sec-c);color:var(--md-on-sec-c);border-color:transparent}

/* M3 Switch Row */
.toggle-row{
  display:flex;align-items:center;justify-content:space-between;padding:10px 12px;
  background:var(--md-surf-mid);border:1px solid var(--md-outline-v);border-radius:14px;margin-bottom:13px;
  font-weight:500;
}
.m3-switch{position:relative;display:inline-block;width:48px;height:28px;flex-shrink:0}
.m3-switch input{opacity:0;width:0;height:0}
.m3-slider{
  position:absolute;inset:0;cursor:pointer;border-radius:999px;
  background:var(--md-surf-highest);border:2px solid var(--md-outline);transition:.18s;
}
.m3-slider:before{
  content:"";position:absolute;height:16px;width:16px;left:4px;top:4px;border-radius:50%;
  background:var(--md-outline);transition:.18s;
}
.m3-switch input:checked + .m3-slider{background:var(--md-primary);border-color:var(--md-primary)}
.m3-switch input:checked + .m3-slider:before{
  transform:translateX(20px);height:20px;width:20px;top:2px;left:2px;background:var(--md-on-primary);
}

.summary-box{
  background:var(--md-surf-mid);border-radius:14px;padding:11px 13px;
  font-size:12px;color:var(--md-on-surf-v);line-height:1.55;
}
.summary-box strong{color:var(--md-on-surf)}

/* Wave timeline cards */
.wave-card{
  display:flex;align-items:center;justify-content:space-between;gap:8px;
  padding:11px 13px;border-radius:14px;margin-bottom:8px;cursor:pointer;
  background:var(--md-surf-mid);border:1px solid transparent;transition:background .12s,border-color .12s;
}
.wave-card:hover{background:var(--md-surf-high)}
.wave-card.selected{
  background:var(--md-primary-c);color:var(--md-on-primary-c);border-color:var(--md-primary);
}
.wave-card.selected .wave-meta{color:var(--md-on-primary-c);opacity:.82}
.wave-card.flag{border-left:4px solid var(--md-err)}
.wave-title{font-weight:600;font-size:13.5px;display:flex;align-items:center;gap:6px;flex-wrap:wrap}
.wave-meta{font-size:12px;color:var(--md-on-surf-v);margin-top:3px}
.flag-tag{
  font-size:10.5px;font-weight:600;padding:2px 8px;border-radius:999px;
  background:var(--md-err-c);color:var(--md-on-err-c);
}
.ev-tag{
  font-size:10.5px;font-weight:600;padding:2px 8px;border-radius:999px;
  background:var(--md-tert-c);color:var(--md-on-tert-c);
}

/* Wave inspector */
.section-title{
  font-size:12px;font-weight:600;letter-spacing:.35px;color:var(--md-primary);
  margin:18px 0 10px;padding-bottom:6px;border-bottom:1px solid var(--md-outline-v);
  display:flex;align-items:center;justify-content:space-between;gap:8px;
}
.section-title:first-child{margin-top:0}
.z-entry{
  display:grid;grid-template-columns:1fr auto auto auto;align-items:center;gap:8px;
  padding:9px 12px;border-radius:14px;background:var(--md-surf-mid);margin-bottom:7px;
}
.z-entry .zname{font-weight:600;font-size:13.5px}
.z-entry .zid{font-size:11px;color:var(--md-on-surf-v)}
.qty-box{
  display:inline-flex;align-items:center;gap:4px;background:var(--md-surf-high);
  border-radius:999px;padding:2px;
}
.qty-box button{
  width:26px;height:26px;border-radius:999px;border:none;background:var(--md-sec-c);
  color:var(--md-on-sec-c);font-weight:700;cursor:pointer;
}
.qty-box button:hover{filter:brightness(1.1)}
.qty-box span{min-width:24px;text-align:center;font-weight:600;font-size:13px}
.lane-sel{
  background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:10px;
  padding:6px 8px;font-size:12px;
}

/* Zombie Catalog */
.cat-bar{display:flex;gap:8px;margin-bottom:10px;flex-wrap:wrap}
.cat-bar input{
  flex:1;min-width:150px;background:var(--md-surf);border:1px solid var(--md-outline-v);
  border-radius:999px;padding:8px 14px;
}
.cat-bar input:focus{outline:none;border-color:var(--md-primary)}
.cat-bar select{
  background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:999px;padding:8px 12px;
}
.catalog-grid{
  display:grid;grid-template-columns:repeat(auto-fill,minmax(182px,1fr));gap:7px;
  max-height:244px;overflow-y:auto;padding:2px;
}
.cat-item{
  display:flex;align-items:center;justify-content:space-between;gap:8px;
  padding:8px 11px;border-radius:14px;background:var(--md-surf-mid);border:1px solid transparent;
  cursor:pointer;text-align:left;transition:background .12s,border-color .12s;
}
.cat-item:hover{background:var(--md-surf-high);border-color:var(--md-primary)}
.cat-item .cn{font-size:12.5px;font-weight:600;line-height:1.25}
.cat-item .cw{font-size:10.5px;color:var(--md-on-surf-v)}
.cat-item .plus{
  width:26px;height:26px;border-radius:999px;background:var(--md-primary-c);color:var(--md-on-primary-c);
  display:grid;place-items:center;font-weight:700;font-size:15px;flex-shrink:0;
}

/* Events */
.event-card{
  background:var(--md-surf-mid);border:1px solid var(--md-outline-v);border-radius:14px;
  padding:10px 12px;margin-bottom:7px;display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap;
}
.event-controls{display:flex;align-items:center;gap:7px;flex-wrap:wrap;font-size:12px;color:var(--md-on-surf-v)}
.event-controls select,.event-controls input{
  background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:10px;
  padding:5px 8px;font-size:12px;color:var(--md-on-surf);
}

/* M3 Snackbar & Dialogs */
.toast{
  position:fixed;bottom:20px;right:20px;padding:12px 18px;border-radius:12px;
  background:var(--md-inv-surf);color:var(--md-inv-on-surf);font-weight:500;font-size:13.5px;
  box-shadow:var(--md-elev-3);opacity:0;transform:translateY(8px);pointer-events:none;
  transition:opacity .18s,transform .18s;z-index:50;
}
.toast.show{opacity:1;transform:translateY(0)}
.toast.err{background:var(--md-err-c);color:var(--md-on-err-c)}
.modal-bg{
  position:fixed;inset:0;background:rgba(0,0,0,.58);backdrop-filter:blur(3px);
  display:none;align-items:center;justify-content:center;z-index:40;
}
.modal-bg.open{display:flex}
.modal{
  width:min(780px,92vw);max-height:85vh;background:var(--md-surf-high);
  border-radius:28px;box-shadow:var(--md-elev-3);display:flex;flex-direction:column;overflow:hidden;
}
.modal-head{
  padding:18px 22px 14px;display:flex;justify-content:space-between;align-items:center;gap:10px;
  border-bottom:1px solid var(--md-outline-v);
}
.modal-head strong{font-size:17px;font-weight:600;color:var(--md-on-surf)}
.modal-body{padding:16px 22px 22px;overflow:auto;flex:1}
.modal textarea{
  width:100%;height:420px;background:var(--md-surf);color:var(--md-on-surf);
  border:1px solid var(--md-outline-v);border-radius:14px;padding:12px;
  font-family:"Cascadia Code",Consolas,monospace;font-size:12px;
}
.saved-item{
  display:flex;align-items:center;justify-content:space-between;padding:10px 14px;
  background:var(--md-surf-mid);border-radius:14px;margin-bottom:8px;
}

/* Phase 2: 9x5 Lawn Tile Editor */
.workspace-tiles{display:grid;grid-template-columns:310px 1fr;gap:14px;padding:4px 20px 18px;flex:1;min-height:0}
.workspace-mods{display:grid;grid-template-columns:1fr 1fr;gap:14px;padding:4px 20px 18px;flex:1;min-height:0}
.mod-card{
  background:var(--md-surf-mid);border:1px solid var(--md-outline-v);border-radius:16px;
  padding:13px 15px;margin-bottom:10px;
}
.mod-head{display:flex;align-items:center;justify-content:space-between;gap:10px}
.mod-title{font-weight:600;font-size:14px;color:var(--md-on-surf)}
.mod-desc{font-size:12px;color:var(--md-on-surf-v);margin-top:2px}
.mod-params{
  display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-top:10px;
  padding-top:10px;border-top:1px solid var(--md-outline-v);font-size:12.5px;color:var(--md-on-surf-v);
}
.mod-params input{
  width:84px;background:var(--md-surf);border:1px solid var(--md-outline-v);
  border-radius:10px;padding:6px 9px;color:var(--md-on-surf);
}
.ban-grid{
  display:grid;grid-template-columns:repeat(auto-fill,minmax(148px,1fr));gap:6px;
  max-height:290px;overflow-y:auto;margin-top:8px;padding:2px;
}
.ban-chip{
  display:flex;align-items:center;justify-content:space-between;gap:6px;
  padding:6px 10px;border-radius:10px;cursor:pointer;font-size:12px;font-weight:500;
  background:var(--md-surf);border:1px solid var(--md-outline-v);color:var(--md-on-surf);
  text-align:left;transition:background .12s,border-color .12s,color .12s;
}
.ban-chip:hover{border-color:var(--md-primary)}
.ban-chip.banned{
  background:var(--md-err-c);color:var(--md-on-err-c);border-color:var(--md-err);font-weight:600;
}
.ban-chip.forced{
  background:var(--md-primary-c);color:var(--md-on-primary-c);border-color:var(--md-primary);font-weight:600;
}
.conv-row{
  display:grid;grid-template-columns:1fr auto auto;align-items:center;gap:8px;
  padding:7px 10px;border-radius:12px;background:var(--md-surf);border:1px solid var(--md-outline-v);margin-bottom:6px;
}
.hidden{display:none!important}
.tool-group{margin-bottom:14px}
.tool-group-title{font-size:11.5px;font-weight:600;color:var(--md-primary);margin-bottom:6px;letter-spacing:.3px}
.tool-grid{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.tool-btn{
  display:flex;align-items:center;gap:7px;padding:8px 10px;border-radius:12px;cursor:pointer;
  background:var(--md-surf-mid);border:1px solid transparent;color:var(--md-on-surf);
  font-size:12px;font-weight:500;text-align:left;transition:background .12s,border-color .12s;
}
.tool-btn:hover{background:var(--md-surf-high)}
.tool-btn.active{background:var(--md-primary-c);color:var(--md-on-primary-c);border-color:var(--md-primary);font-weight:600}
.lawn-wrap{display:flex;flex-direction:column;gap:12px;height:100%;min-height:0}
.lawn-board{
  display:grid;grid-template-columns:34px repeat(9,1fr);gap:6px;
  user-select:none;align-items:center;max-width:980px;width:100%;margin:auto 0;
}
.lawn-hdr{text-align:center;font-size:11.5px;font-weight:600;color:var(--md-on-surf-v);padding-bottom:2px}
.lawn-row-lbl{text-align:center;font-size:12px;font-weight:600;color:var(--md-on-surf-v)}
.tile-cell{
  aspect-ratio:1/1;border-radius:14px;position:relative;cursor:pointer;
  display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;
  border:2px solid transparent;transition:transform .06s,border-color .1s,filter .1s;
  overflow:hidden;padding:4px;text-align:center;
}
.tile-cell.even{background:#2d4a22}
.tile-cell.odd{background:#253e1c}
[data-theme="light"] .tile-cell.even{background:#7cb352}
[data-theme="light"] .tile-cell.odd{background:#6da345}
.tile-cell:hover{border-color:var(--md-primary);filter:brightness(1.1)}
.tile-cell.pt-alpha{box-shadow:inset 0 0 0 4px #45e05b}
.tile-cell.pt-beta{box-shadow:inset 0 0 0 4px #ff5454}
.tile-cell.pt-gamma{box-shadow:inset 0 0 0 4px #4aa3ff}
.tile-cell.pt-delta{box-shadow:inset 0 0 0 4px #ffd43b}
.tile-cell.has-rail{background-image:repeating-linear-gradient(0deg,rgba(255,255,255,.16) 0 4px,transparent 4px 12px)}
.tile-icon{font-size:22px;line-height:1;filter:drop-shadow(0 1px 2px rgba(0,0,0,.55))}
.tile-sub{
  font-size:9.5px;font-weight:700;color:#fff;background:rgba(0,0,0,.52);
  padding:1px 5px;border-radius:999px;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
}
.tile-badge-tl{
  position:absolute;top:4px;left:4px;font-size:10px;font-weight:700;
  padding:1px 5px;border-radius:6px;background:rgba(0,0,0,.62);color:#fff;
}
.tile-badge-br{
  position:absolute;bottom:4px;right:4px;font-size:11px;
  padding:1px 4px;border-radius:6px;background:rgba(0,0,0,.62);color:#fff;
}
.plank-bar{
  display:flex;align-items:center;gap:10px;flex-wrap:wrap;
  background:var(--md-surf-mid);border:1px solid var(--md-outline-v);border-radius:14px;padding:10px 14px;
}
@media (max-width:1024px){
  .workspace,.workspace-tiles,.workspace-mods{grid-template-columns:1fr;overflow-y:auto}
  html,body{overflow:auto}
}
</style>
</head>
<body>
<div class="app">
  <div class="topbar">
    <div class="brand">
      <div class="brand-icon"><img src="/favicon.png" alt="Sandbox Editor"></div>
      <h1>Sandbox Editor</h1>
      <div class="pill"><span id="connDot" class="dot"></span><span id="connText">Conectando con PvZ2...</span></div>
    </div>
    <div class="bgm-pill" title="Música de fondo del editor (clic para reproducir/pausar)">
      <button class="bgm-btn" id="bgmBtn" onclick="toggleBgm()">▶</button>
      <input class="bgm-vol" id="bgmVol" type="range" min="0" max="1" step="0.02" value="0.18" oninput="setBgmVol(this.value)">
      <a class="bgm-credit" href="https://www.youtube.com/@Patriice" target="_blank" rel="noopener">🎵 Patrice Scott Jr.</a>
    </div>
    <button class="btn btn-icon" id="btnTheme" onclick="toggleTheme()" title="Cambiar tema claro/oscuro">☀️</button>
    <button class="btn" id="btnLoad" onclick="openLoadModal()">📂 Cargar</button>
    <button class="btn" id="btnSave" onclick="saveLevel()">💾 Guardar .json</button>
    <button class="btn" id="btnJson" onclick="openJsonModal()">📋 Ver JSON</button>
    <button class="btn btn-play" id="btnPlay" onclick="playInPvz2()">▶ Probar en PvZ2</button>
  </div>

  <div class="tabs">
    <div class="tab active" id="tabWaves" onclick="switchTab('waves')">🌊 Oleadas y Banderas</div>
    <div class="tab" id="tabTiles" onclick="switchTab('tiles')">🟩 Casillas 9×5</div>
    <div class="tab" id="tabMods" onclick="switchTab('mods')">⚙️ Modificadores</div>
  </div>

  <div class="workspace" id="viewWaves">
    <!-- Column 1: Level & Flag settings -->
    <div class="col">
      <div class="col-head"><h2 id="hLevel">Ajustes del nivel</h2></div>
      <div class="col-body">
        <div class="field">
          <label id="lName">Nombre del nivel</label>
          <input type="text" id="inName" value="Mi Nivel Sandbox" oninput="state.name=this.value">
        </div>
        <div class="field">
          <label id="lDesc">Descripción</label>
          <input type="text" id="inDesc" value="Sandbox Editor" oninput="state.description=this.value">
        </div>
        <div class="field">
          <label id="lStage">Mundo / Escenario</label>
          <select id="inStage" onchange="state.stage=this.value"></select>
        </div>
        <div class="field">
          <label id="lMode">Modo de juego</label>
          <select id="inMode" onchange="onModeChange(this.value)">
            <option value="normal">Normal (cae sol del cielo)</option>
            <option value="last_stand">Último Batallón (planta antes)</option>
            <option value="conveyor">Cinta transportadora</option>
          </select>
        </div>
        <div class="field">
          <label id="lSun">Sol inicial</label>
          <input type="number" id="inSun" min="0" max="9990" step="25" value="1500" oninput="state.sun=Math.max(0,parseInt(this.value||0,10))">
          <div class="chips">
            <span class="chip" onclick="setSun(50)">50</span>
            <span class="chip" onclick="setSun(500)">500</span>
            <span class="chip" onclick="setSun(2000)">2000</span>
            <span class="chip" onclick="setSun(5000)">5000</span>
            <span class="chip" onclick="setSun(9900)">9900</span>
          </div>
        </div>
        <div class="field">
          <label id="lPF">Nutrientes iniciales (0–5)</label>
          <input type="number" id="inPF" min="0" max="5" value="3" oninput="state.plantfood=clamp(parseInt(this.value||0,10),0,5)">
        </div>
        <div class="toggle-row">
          <span id="lMowers">Cortacéspedes</span>
          <label class="m3-switch">
            <input type="checkbox" id="inMowers" checked onchange="state.mowers=this.checked">
            <span class="m3-slider"></span>
          </label>
        </div>
        <div class="row2">
          <div class="field">
            <label id="lFlags">Banderas</label>
            <input type="number" id="inFlags" min="1" value="2" onchange="applyFlagGrid()">
          </div>
          <div class="field">
            <label id="lWpf">Oleadas / bandera</label>
            <input type="number" id="inWpf" min="1" value="4" onchange="applyFlagGrid()">
          </div>
        </div>
        <div class="summary-box" id="flagSummary"></div>
      </div>
    </div>

    <!-- Column 2: Wave Timeline -->
    <div class="col">
      <div class="col-head">
        <h2 id="hTimeline">Oleadas (<span id="waveCountLbl">0</span>)</h2>
        <div style="display:flex;gap:5px">
          <button class="btn btn-sm btn-green" onclick="autoFillWaves()" title="Generar oleadas automáticamente">⚡ Auto</button>
          <button class="btn btn-sm" onclick="addWave()" title="Añadir oleada">+1</button>
        </div>
      </div>
      <div class="col-body" id="waveList"></div>
    </div>

    <!-- Column 3: Selected Wave Inspector -->
    <div class="col">
      <div class="col-head">
        <h2 id="inspectorTitle">Oleada 1</h2>
        <div style="display:flex;gap:6px;flex-wrap:wrap">
          <button class="btn btn-sm" onclick="moveWave(-1)" title="Subir oleada">↑</button>
          <button class="btn btn-sm" onclick="moveWave(1)" title="Bajar oleada">↓</button>
          <button class="btn btn-sm" onclick="duplicateWave()">Duplicar</button>
          <button class="btn btn-sm" onclick="clearWave()">Limpiar</button>
          <button class="btn btn-sm btn-red" id="btnDelWave" onclick="deleteWave()">Eliminar</button>
        </div>
      </div>
      <div class="col-body">
        <div class="section-title">
          <span id="hWaveZombies">Zombis de esta oleada</span>
          <label style="font-size:12px;color:var(--md-on-surf-v);display:flex;align-items:center;gap:6px">
            <span>Nutrientes extra:</span>
            <input type="number" id="inWavePF" min="0" max="5" value="0" style="width:54px;padding:4px 8px;border-radius:10px;background:var(--md-surf);border:1px solid var(--md-outline-v)" onchange="setWavePF(this.value)">
          </label>
        </div>
        <div id="waveZombies"></div>

        <div class="section-title"><span id="hAddZombie">Añadir zombi específico</span></div>
        <div class="cat-bar">
          <input type="text" id="zSearch" placeholder="Buscar zombi (ej. Zombistein, Pianista, Mago...)" oninput="renderCatalog()">
          <select id="zWorldFilter" onchange="renderCatalog()">
            <option value="all">Todos los mundos</option>
            <option value="modern">Básicos / Modernos</option>
            <option value="egypt">Antiguo Egipto</option>
            <option value="pirate">Mares Piratas</option>
            <option value="west">Salvaje Oeste</option>
            <option value="future">Futuro Lejano</option>
            <option value="dark">Edad Oscura</option>
            <option value="beach">Playa Gran Ola</option>
            <option value="iceage">Cuevas Congeladas</option>
            <option value="lostcity">Ciudad Perdida</option>
            <option value="eighties">Vueltacasete Neón</option>
            <option value="dino">Pantano Jurásico</option>
          </select>
        </div>
        <div class="catalog-grid" id="zombieCatalog"></div>

        <div class="section-title">
          <span id="hEvents">Eventos especiales en esta oleada</span>
          <div style="display:flex;gap:6px;align-items:center">
            <select id="newEventType" style="background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:999px;padding:5px 12px;font-size:12px;color:var(--md-on-surf)">
              <option value="sandstorm">Tormenta de arena</option>
              <option value="raiding">Incursión pirata</option>
              <option value="botrain">Lluvia de bots</option>
              <option value="parachute">Paracaidistas</option>
              <option value="portal">Portal temporal</option>
              <option value="dino">Dinosaurio</option>
              <option value="tide">Cambio de marea</option>
              <option value="jam">Cambiar música (Neón)</option>
            </select>
            <button class="btn btn-sm btn-green" onclick="addWaveEvent()">+ Añadir</button>
          </div>
        </div>
        <div id="waveEvents"></div>
      </div>
    </div>
  </div>

  <!-- Phase 2: 9x5 Lawn Tile Editor -->
  <div class="workspace-tiles hidden" id="viewTiles">
    <div class="col">
      <div class="col-head">
        <h2>Pinceles de casillas</h2>
        <button class="btn btn-sm btn-red" onclick="clearBoard()">Vaciar</button>
      </div>
      <div class="col-body">
        <div class="tool-group">
          <div class="tool-group-title">Básico</div>
          <div class="tool-grid">
            <button class="tool-btn active" id="tool_eraser" onclick="selectTool('eraser')">🧹 Borrador</button>
            <button class="tool-btn" id="tool_rail" onclick="selectTool('rail')">🚃 Raíl / Vagoneta</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Lápidas</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_gravestone_egypt" onclick="selectTool('gravestone_egypt')">🪦 Egipto</button>
            <button class="tool-btn" id="tool_gravestone_dark" onclick="selectTool('gravestone_dark')">🪦 Edad Oscura</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Casillas especiales</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_goldtile" onclick="selectTool('goldtile')">🟨 Casilla dorada</button>
            <button class="tool-btn" id="tool_slider_up" onclick="selectTool('slider_up')">⬆️ Hielo arriba</button>
            <button class="tool-btn" id="tool_slider_down" onclick="selectTool('slider_down')">⬇️ Hielo abajo</button>
            <button class="tool-btn" id="tool_zombiepotion_speed" onclick="selectTool('zombiepotion_speed')">🧪 Poción vel.</button>
            <button class="tool-btn" id="tool_zombiepotion_toughness" onclick="selectTool('zombiepotion_toughness')">🧪 Poción dur.</button>
            <button class="tool-btn" id="tool_flame_spreader_trap" onclick="selectTool('flame_spreader_trap')">🔥 Trampa fuego</button>
            <button class="tool-btn" id="tool_zomboss_boulder_trap_falling_forward" onclick="selectTool('zomboss_boulder_trap_falling_forward')">🪨 Trampa roca</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Casillas de poder (Nutrientes enlazados)</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_pt_alpha" onclick="selectTool('pt_alpha')">🟢 Poder Verde</button>
            <button class="tool-btn" id="tool_pt_beta" onclick="selectTool('pt_beta')">🔴 Poder Rojo</button>
            <button class="tool-btn" id="tool_pt_gamma" onclick="selectTool('pt_gamma')">🔵 Poder Azul</button>
            <button class="tool-btn" id="tool_pt_delta" onclick="selectTool('pt_delta')">🟡 Poder Amarillo</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Planta pre-colocada</div>
          <button class="tool-btn" id="tool_plant" onclick="selectTool('plant')" style="width:100%;margin-bottom:8px">🌱 Pintar planta en casilla</button>
          <div class="field" style="margin-bottom:8px">
            <select id="inBrushPlant" onchange="brushPlant=this.value;selectTool('plant')"></select>
          </div>
          <div class="toggle-row" style="margin-bottom:0">
            <span style="font-size:12.5px">❄️ Congelada en hielo</span>
            <label class="m3-switch">
              <input type="checkbox" id="inBrushFrozen" onchange="brushFrozen=this.checked;selectTool('plant')">
              <span class="m3-slider"></span>
            </label>
          </div>
        </div>
      </div>
    </div>

    <div class="col">
      <div class="col-head">
        <h2>Tablero del jardín (9 columnas × 5 filas)</h2>
        <span style="font-size:12px;color:var(--md-on-surf-v)" id="boardStats">Clic o arrastra para pintar · Clic derecho borra</span>
      </div>
      <div class="col-body">
        <div class="lawn-wrap">
          <div class="lawn-board" id="lawnBoard"></div>
          <div class="plank-bar hidden" id="piratePlankBar">
            <strong style="font-size:12.5px">🏴‍☠️ Tablones de Mares Piratas (filas con puente):</strong>
            <label><input type="checkbox" checked onchange="togglePlank(0,this.checked)"> Fila 1</label>
            <label><input type="checkbox" checked onchange="togglePlank(1,this.checked)"> Fila 2</label>
            <label><input type="checkbox" checked onchange="togglePlank(2,this.checked)"> Fila 3</label>
            <label><input type="checkbox" checked onchange="togglePlank(3,this.checked)"> Fila 4</label>
            <label><input type="checkbox" checked onchange="togglePlank(4,this.checked)"> Fila 5</label>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- Phase 3: Modifiers & Challenges -->
  <div class="workspace-mods hidden" id="viewMods">
    <div class="col">
      <div class="col-head">
        <h2>Modificadores de partida</h2>
        <button class="btn btn-sm btn-red" onclick="resetMods()">Restablecer</button>
      </div>
      <div class="col-body">
        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🧪 Pociones de Edad Oscura</div>
              <div class="mod-desc">Aparecen pociones de velocidad y dureza periódicamente en el jardín.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="modPotions" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Iniciales:</span><input type="number" id="modPotInit" min="1" max="15" value="4" onchange="syncModsFromUI()">
            <span>Máx.:</span><input type="number" id="modPotMax" min="1" max="25" value="15" onchange="syncModsFromUI()">
            <span>Cada (seg):</span><input type="number" id="modPotMin" min="1" max="30" value="4" onchange="syncModsFromUI()">
            <span>–</span><input type="number" id="modPotMaxT" min="1" max="60" value="8" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">💣 Bombas de sol (Futuro Lejano)</div>
              <div class="mod-desc">El sol que cae del cielo llega cargado y explota si lo tocas mientras está morado.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="modSunBomb" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🎞️ Cinta transportadora (<span id="convCountLbl">0</span> plantas)</div>
              <div class="mod-desc">Activa el modo "Cinta transportadora" en Ajustes del nivel y elige qué plantas salen y con qué frecuencia.</div>
            </div>
            <div style="display:flex;gap:5px;align-items:center">
              <button class="btn btn-sm btn-green" onclick="enableConveyorMode()">Usar cinta</button>
              <button class="btn btn-sm btn-red" onclick="clearConveyor()">Vaciar</button>
            </div>
          </div>
          <div class="mod-params">
            <span>Velocidad cinta:</span>
            <input type="number" id="convSpeed" min="30" max="250" step="10" value="100" onchange="state.mods.conveyorSpeed=clamp(parseInt(this.value||100,10),30,250)">
            <span>Añadir planta:</span>
            <select id="convPlantPick" style="background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:10px;padding:6px 9px;color:var(--md-on-surf)"></select>
            <button class="btn btn-sm btn-green" onclick="addConveyorPlant()">+ Añadir</button>
          </div>
          <div id="convList" style="margin-top:8px"></div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🔒 Plantas forzadas (<span id="presetCountLbl">0</span>/8)</div>
              <div class="mod-desc">Fija plantas en el banco de semillas (o bloquea la selección para jugar solo con ellas).</div>
            </div>
            <button class="btn btn-sm btn-red" onclick="clearPresetPlants()">Limpiar</button>
          </div>
          <div class="mod-params">
            <span>Selección:</span>
            <select id="presetMethod" onchange="state.mods.presetOnly=(this.value==='preset')"
                    style="background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:10px;padding:6px 10px;color:var(--md-on-surf)">
              <option value="chooser">Forzar estas y elegir el resto</option>
              <option value="preset">Solo estas plantas (sin selector)</option>
            </select>
          </div>
          <div style="margin-top:9px">
            <input type="text" id="presetSearch" placeholder="Buscar planta para forzar..." oninput="renderPresetGrid()"
                   style="width:100%;background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:999px;padding:7px 13px;color:var(--md-on-surf)">
          </div>
          <div class="ban-grid" id="presetGrid"></div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🚫 Plantas bloqueadas (<span id="banCountLbl">0</span>)</div>
              <div class="mod-desc">Las plantas marcadas en rojo no se podrán elegir en el banco de semillas.</div>
            </div>
            <div style="display:flex;gap:5px;flex-wrap:wrap">
              <button class="btn btn-sm" onclick="banSunProducers()">Sin sol</button>
              <button class="btn btn-sm btn-red" onclick="clearBannedPlants()">Limpiar</button>
            </div>
          </div>
          <div style="margin-top:9px">
            <input type="text" id="banSearch" placeholder="Buscar planta para bloquear..." oninput="renderBanGrid()"
                   style="width:100%;background:var(--md-surf);border:1px solid var(--md-outline-v);border-radius:999px;padding:7px 13px;color:var(--md-on-surf)">
          </div>
          <div class="ban-grid" id="banGrid"></div>
        </div>
      </div>
    </div>

    <div class="col">
      <div class="col-head">
        <h2>Retos y condiciones de derrota</h2>
      </div>
      <div class="col-body">
        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🌺 Línea de flores</div>
              <div class="mod-desc">Pierdes si algún zombi pisa las flores en la columna elegida.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chFlower" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Columna (1–8):</span><input type="number" id="chFlowerCol" min="1" max="8" value="4" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🚫 No perder más de X plantas</div>
              <div class="mod-desc">Pierdes si mueren más plantas que el máximo indicado.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chLost" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Máx. perdidas:</span><input type="number" id="chLostMax" min="0" max="30" value="3" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🌱 Límite de plantas simultáneas</div>
              <div class="mod-desc">No puedes tener más de X plantas a la vez en el tablero.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chSimul" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Máx. plantas:</span><input type="number" id="chSimulMax" min="1" max="45" value="15" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">☀️ Producir al menos X sol</div>
              <div class="mod-desc">Debes generar esa cantidad total de sol antes de acabar el nivel.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chSunProd" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Objetivo de sol:</span><input type="number" id="chSunProdAmt" min="100" max="50000" step="50" value="2000" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">💸 No gastar más de X sol</div>
              <div class="mod-desc">Tope total de sol que puedes gastar durante toda la partida.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chSunUsed" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Máx. sol gastado:</span><input type="number" id="chSunUsedAmt" min="100" max="50000" step="50" value="1500" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">⏱️ No gastar sol durante X segundos</div>
              <div class="mod-desc">Debes aguantar ese tiempo seguido sin plantar nada que cueste sol.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chHoldout" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Segundos:</span><input type="number" id="chHoldoutSec" min="5" max="300" value="45" onchange="syncModsFromUI()">
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">🚜 No perder ningún cortacésped</div>
              <div class="mod-desc">Pierdes automáticamente si se activa cualquier cortacésped.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chMowers" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
        </div>
      </div>
    </div>
  </div>
</div>

<!-- JSON Preview / Import Modal -->
<div class="modal-bg" id="jsonModal">
  <div class="modal">
    <div class="modal-head">
      <strong>JSON del nivel (compatible con PvZ2)</strong>
      <div style="display:flex;gap:6px">
        <button class="btn btn-sm" onclick="copyJson()">Copiar</button>
        <button class="btn btn-sm btn-green" onclick="applyRawJson()">Importar desde texto</button>
        <button class="btn btn-sm btn-red" onclick="closeModal('jsonModal')">Cerrar</button>
      </div>
    </div>
    <div class="modal-body">
      <textarea id="jsonArea" spellcheck="false"></textarea>
    </div>
  </div>
</div>

<!-- Saved Levels Modal -->
<div class="modal-bg" id="loadModal">
  <div class="modal">
    <div class="modal-head">
      <strong>Cargar nivel .json</strong>
      <div style="display:flex;gap:6px">
        <label class="btn btn-sm btn-green" style="cursor:pointer">
          📁 Abrir archivo del PC
          <input type="file" accept=".json" style="display:none" onchange="importLocalFile(this)">
        </label>
        <button class="btn btn-sm btn-red" onclick="closeModal('loadModal')">Cerrar</button>
      </div>
    </div>
    <div class="modal-body" id="savedList"></div>
  </div>
</div>

<div class="toast" id="toast"></div>
<audio id="bgmAudio" src="/api/music.ogg" autoplay loop preload="auto"></audio>

<script>
const STAGES = [
  {id:"EgyptStage",      mower:"EgyptMowers",      name:"Antiguo Egipto",         world:"egypt"},
  {id:"PirateStage",     mower:"PirateMowers",     name:"Mares Piratas",          world:"pirate"},
  {id:"WestStage",       mower:"WestMowers",       name:"Salvaje Oeste",          world:"west"},
  {id:"FutureStage",     mower:"FutureMowers",     name:"Futuro Lejano",          world:"future"},
  {id:"DarkStage",       mower:"DarkMowers",       name:"Edad Oscura",            world:"dark"},
  {id:"BeachStage",      mower:"BeachMowers",      name:"Playa de la Gran Ola",   world:"beach"},
  {id:"IceageStage",     mower:"IceageMowers",     name:"Cuevas Congeladas",      world:"iceage"},
  {id:"LostCityStage",   mower:"LostCityMowers",   name:"Ciudad Perdida",         world:"lostcity"},
  {id:"EightiesStage",   mower:"EightiesMowers",   name:"Vueltacasete de Neón",   world:"eighties"},
  {id:"DinoStage",       mower:"DinoMowers",       name:"Pantano del Jurásico",   world:"dino"},
  {id:"ModernStage",     mower:"ModernMowers",     name:"Tiempos Modernos",       world:"modern"},
  {id:"TutorialStage",   mower:"FrontLawnMowers",  name:"Jardín Clásico",         world:"modern"},
  {id:"JoustStage",      mower:"ModernMowers",     name:"Arena Batallaz (6.6.1)", world:"modern", v661:true}
];

const ZOMBIES = [
  // Modern / Basic (official LawnStrings-es names, verified in 4.5.2 & 6.6.1 OBB)
  {id:"tutorial",                 n:"Zombi",                            w:"modern"},
  {id:"tutorial_armor1",          n:"Zombi caracono",                   w:"modern"},
  {id:"tutorial_armor2",          n:"Zombi caracubo",                   w:"modern"},
  {id:"tutorial_imp",             n:"Zombidito",                        w:"modern"},
  {id:"modern_newspaper",         n:"Zombi lector",                     w:"modern"},
  {id:"modern_balloon",           n:"Zombi con globo",                  w:"modern"},
  {id:"modern_allstar",           n:"Zombi All-Star",                   w:"modern"},
  {id:"modern_superfanimp",       n:"Zombidito superfan",               w:"modern"},
  {id:"tutorial_gargantuar",      n:"Zombistein",                       w:"modern"},
  // Egypt
  {id:"mummy",                    n:"Zombi momia",                      w:"egypt"},
  {id:"mummy_armor1",             n:"Momia caracono",                   w:"egypt"},
  {id:"mummy_armor2",             n:"Momia caracubo",                   w:"egypt"},
  {id:"egypt_imp",                n:"Zombidito momia",                  w:"egypt"},
  {id:"ra",                       n:"Zombi Ra",                         w:"egypt"},
  {id:"camel_onehump",            n:"Zombi camello",                    w:"egypt"},
  {id:"explorer",                 n:"Zombi explorador",                 w:"egypt"},
  {id:"tomb_raiser",              n:"Zombi levantatumbas",              w:"egypt"},
  {id:"pharaoh",                  n:"Zombi faraón",                     w:"egypt"},
  {id:"egypt_gargantuar",         n:"Zombistein momificado",            w:"egypt"},
  // Pirate
  {id:"pirate",                   n:"Zombi pirata",                     w:"pirate"},
  {id:"pirate_armor1",            n:"Pirata caracono",                  w:"pirate"},
  {id:"pirate_armor2",            n:"Pirata caracubo",                  w:"pirate"},
  {id:"swashbuckler",             n:"Zombi espadachín",                 w:"pirate"},
  {id:"seagull",                  n:"Zombi gaviotero",                  w:"pirate"},
  {id:"barrelroller",             n:"Zombi tonelero",                   w:"pirate"},
  {id:"cannon",                   n:"Cañón zombidito",                  w:"pirate"},
  {id:"pirate_captain",           n:"Zombi capitán pirata",             w:"pirate"},
  {id:"pirate_gargantuar",        n:"Zombistein pirata",                w:"pirate"},
  // West
  {id:"cowboy",                   n:"Zombi cowboy",                     w:"west"},
  {id:"cowboy_armor1",            n:"Cowboy caracono",                  w:"west"},
  {id:"cowboy_armor2",            n:"Cowboy caracubo",                  w:"west"},
  {id:"piano",                    n:"Zombi pianista",                   w:"west"},
  {id:"poncho",                   n:"Zombi poncho",                     w:"west"},
  {id:"chicken_farmer",           n:"Zombi gallinero",                  w:"west"},
  {id:"west_bull",                n:"Toro zombi",                       w:"west"},
  {id:"west_bullrider",           n:"Zombi jinete de toro",             w:"west"},
  {id:"cowboy_gargantuar",        n:"Zombistein del Salvaje Oeste",     w:"west"},
  // Future
  {id:"future",                   n:"Zombi futuro",                     w:"future"},
  {id:"future_armor1",            n:"Zombi caracono futuro",            w:"future"},
  {id:"future_armor2",            n:"Zombi caracubo futuro",            w:"future"},
  {id:"future_jetpack",           n:"Zombi propulsado",                 w:"future"},
  {id:"future_protector",         n:"Zombi escudo",                     w:"future"},
  {id:"mech_cone",                n:"Zombi robocono",                   w:"future"},
  {id:"football_mech",            n:"Zombi mecanizado de football",     w:"future"},
  {id:"future_gargantuar",        n:"Zombistein prime",                 w:"future"},
  // Dark
  {id:"dark",                     n:"Zombi campesino",                  w:"dark"},
  {id:"dark_armor1",              n:"Campesino caracono",               w:"dark"},
  {id:"dark_armor2",              n:"Campesino caracubo",               w:"dark"},
  {id:"dark_armor3",              n:"Zombi caballero",                  w:"dark"},
  {id:"dark_juggler",             n:"Zombi bufón",                      w:"dark"},
  {id:"dark_wizard",              n:"Zombi mago",                       w:"dark"},
  {id:"dark_king",                n:"Rey zombi",                        w:"dark"},
  {id:"dark_imp",                 n:"Zombidito monje",                  w:"dark"},
  {id:"dark_imp_dragon",          n:"Zombidito dragón",                 w:"dark"},
  {id:"dark_gargantuar",          n:"Zombistein de la Edad Oscura",     w:"dark"},
  // Beach
  {id:"beach",                    n:"Zombi pompadour",                  w:"beach"},
  {id:"beach_armor1",             n:"Pompadour caracono",               w:"beach"},
  {id:"beach_armor2",             n:"Pompadour caracubo",               w:"beach"},
  {id:"beach_fem",                n:"Zombi con bikini",                 w:"beach"},
  {id:"beach_imp",                n:"Zombidito sirena",                 w:"beach"},
  {id:"beach_snorkel",            n:"Zombi buzo",                       w:"beach"},
  {id:"beach_surfer",             n:"Zombi surfista",                   w:"beach"},
  {id:"beach_octopus",            n:"Pulpozombi",                       w:"beach"},
  {id:"beach_fisherman",          n:"Zombi pescador",                   w:"beach"},
  {id:"beach_gargantuar",         n:"Zombistein de las profundidades",  w:"beach"},
  // Iceage
  {id:"iceage",                   n:"Zombi cavernario",                 w:"iceage"},
  {id:"iceage_armor1",            n:"Zombi caracono cavernario",        w:"iceage"},
  {id:"iceage_armor2",            n:"Zombi caracubo cavernario",        w:"iceage"},
  {id:"iceage_armor3",            n:"Zombi carabloque",                 w:"iceage"},
  {id:"iceage_hunter",            n:"Zombi cazador",                    w:"iceage"},
  {id:"iceage_dodo",              n:"Zombi jinete de dodo",             w:"iceage"},
  {id:"iceage_troglobite",        n:"Troglobocado",                     w:"iceage"},
  {id:"iceage_weaselhoarder",     n:"Comadrejera",                      w:"iceage"},
  {id:"iceage_gargantuar",        n:"Zombistein perezoso",              w:"iceage"},
  // Lost City
  {id:"lostcity",                 n:"Zombi aventurero",                 w:"lostcity"},
  {id:"lostcity_armor1",          n:"Zombi aventurero caracono",        w:"lostcity"},
  {id:"lostcity_armor2",          n:"Zombi aventurero caracubo",        w:"lostcity"},
  {id:"lostcity_imp",             n:"Zombidito de la Ciudad perdida",   w:"lostcity"},
  {id:"lostcity_excavator",       n:"Zombi excavador",                  w:"lostcity"},
  {id:"lostcity_jane",            n:"Zombi parasol",                    w:"lostcity"},
  {id:"lostcity_bug",             n:"Zombicho",                         w:"lostcity"},
  {id:"lostcity_impporter",       n:"Zombidito porteador",              w:"lostcity"},
  {id:"lostcity_relichunter",     n:"Zombi cazador de reliquias",       w:"lostcity"},
  {id:"lostcity_crystalskull",    n:"Zombi calavera turquesa",          w:"lostcity"},
  {id:"lostcity_gargantuar",      n:"Zombistein porteador",             w:"lostcity"},
  // Eighties
  {id:"eighties",                 n:"Zombi neón",                       w:"eighties"},
  {id:"eighties_armor1",          n:"Caracono neón",                    w:"eighties"},
  {id:"eighties_armor2",          n:"Caracubo neón",                    w:"eighties"},
  {id:"eighties_imp",             n:"Zombidito punk",                   w:"eighties"},
  {id:"eighties_punk",            n:"Zombi punk",                       w:"eighties"},
  {id:"eighties_glitter",         n:"Zombi purpurina",                  w:"eighties"},
  {id:"eighties_mc",              n:"MC Zom-B",                         w:"eighties"},
  {id:"eighties_breakdancer",     n:"Zombi breakdancer",                w:"eighties"},
  {id:"eighties_arcade",          n:"Zombi de recreativos",             w:"eighties"},
  {id:"eighties_boombox",         n:"Zombi radiocasetero",              w:"eighties"},
  {id:"eighties_gargantuar",      n:"Zombistein melena del metal",      w:"eighties"},
  // Dino
  {id:"dino",                     n:"Zombi jurásico",                   w:"dino"},
  {id:"dino_armor1",              n:"Caracono jurásico",                w:"dino"},
  {id:"dino_armor2",              n:"Caracubo jurásico",                w:"dino"},
  {id:"dino_armor3",              n:"Carafósil jurásico",               w:"dino"},
  {id:"dino_imp",                 n:"Zombidito jurásico",               w:"dino"},
  {id:"dino_gargantuar",          n:"Zombistein jurásico",              w:"dino"}
];

const PLANTS = [
  {id:"akee",              n:"AKEE"},
  {id:"banana",            n:"Lanzaplátanos"},
  {id:"bloominghearts",    n:"Corazón floreciente"},
  {id:"blover",            n:"Trebolador"},
  {id:"bonkchoy",          n:"Bonk Choi"},
  {id:"bowlingbulb",       n:"Bulbo de bolera"},
  {id:"cabbagepult",       n:"Coltapulta"},
  {id:"cactus",            n:"Cactus"},
  {id:"celerystalker",     n:"Apio furtivo"},
  {id:"cherry_bomb",       n:"Petacereza"},
  {id:"chilibean",         n:"Frijol"},
  {id:"chomper",           n:"Planta carnívora"},
  {id:"citron",            n:"Pomelo"},
  {id:"coconutcannon",     n:"Cococañón"},
  {id:"coldsnapdragon",    n:"Bocadragón gélido"},
  {id:"dandelion",         n:"Diente de león"},
  {id:"dusklobber",        n:"Lanzadora oscura"},
  {id:"electricblueberry", n:"Arándano eléctrico"},
  {id:"empea",             n:"P.E.Melocotonético"},
  {id:"endurian",          n:"Endurián"},
  {id:"firepeashooter",    n:"Lanzaguisantes de fuego"},
  {id:"fumeshroom",        n:"Humoseta"},
  {id:"garlic",            n:"Ajo"},
  {id:"ghostpepper",       n:"Chile fantasma"},
  {id:"goldbloom",         n:"Florecimiento dorado"},
  {id:"goldleaf",          n:"Hoja dorada"},
  {id:"grapeshot",         n:"Uva de racimo"},
  {id:"gravebuster",       n:"Comepiedras"},
  {id:"grimrose",          n:"Siniestrosa"},
  {id:"guacodile",         n:"Guacadrilo"},
  {id:"holonut",           n:"Nuez infinita"},
  {id:"homingthistle",     n:"Cardo teledirigido"},
  {id:"hotpotato",         n:"Papa caliente"},
  {id:"hurrikale",         n:"Huracol"},
  {id:"hypnoshroom",       n:"Hipnoseta"},
  {id:"iceburg",           n:"Lechuga iceberg"},
  {id:"imitater",          n:"Imitadora"},
  {id:"intensivecarrot",   n:"Zanahoria intensiva"},
  {id:"jackolantern",      n:"Calabaza iluminada"},
  {id:"jalapeno",          n:"Jalapeño"},
  {id:"kernelpult",        n:"Lanzamaíz"},
  {id:"lavaguava",         n:"Guayalava"},
  {id:"lightningreed",     n:"Junco eléctrico"},
  {id:"lilypad",           n:"Nenúfar"},
  {id:"magnetshroom",      n:"Magnetoseta"},
  {id:"magnifyinggrass",   n:"Hierba lupa"},
  {id:"melonpult",         n:"Melonpulta"},
  {id:"moonflower",        n:"Flor lunar"},
  {id:"peanut",            n:"Cacahuete"},
  {id:"peapod",            n:"Vaina"},
  {id:"peashooter",        n:"Lanzaguisantes"},
  {id:"perfumeshroom",     n:"Seta perfumada"},
  {id:"phatbeet",          n:"Remolacha tremenda"},
  {id:"potatomine",        n:"Papapum"},
  {id:"powerlily",         n:"Lirio poderoso"},
  {id:"primalpeashooter",  n:"Lanzaguisantes primitivo"},
  {id:"primalpotatomine",  n:"Papapum primitiva"},
  {id:"primalsunflower",   n:"Girasol primitivo"},
  {id:"primalwallnut",     n:"Nuez primitiva"},
  {id:"puffshroom",        n:"Seta desesporada"},
  {id:"repeater",          n:"Repetidora"},
  {id:"sapfling",          n:"Lanzasavia"},
  {id:"shadowshroom",      n:"Sombraseta"},
  {id:"shrinkingviolet",   n:"Violeta reductora"},
  {id:"snapdragon",        n:"Boca de dragón"},
  {id:"snowpea",           n:"Hielaguisantes"},
  {id:"spikerock",         n:"Pinchorroca"},
  {id:"spikeweed",         n:"Pinchohierba"},
  {id:"splitpea",          n:"Bipetidora"},
  {id:"sporeshroom",       n:"Seta esporada"},
  {id:"squash",            n:"Apisonaflor"},
  {id:"stallia",           n:"Paralia"},
  {id:"starfruit",         n:"Frustrella"},
  {id:"stunion",           n:"Cebolla aturdidora"},
  {id:"sunbean",           n:"Frijol solar"},
  {id:"sunflower",         n:"Girasol"},
  {id:"sunshroom",         n:"Seta solar"},
  {id:"sweetpotato",       n:"Boniato"},
  {id:"tallnut",           n:"Nuez cáscara-rabias"},
  {id:"threepeater",       n:"Tripitidora"},
  {id:"thymewarp",         n:"Tomillo tiempillo"},
  {id:"toadstool",         n:"Hongo"},
  {id:"torchwood",         n:"Plantorcha"},
  {id:"twinsunflower",     n:"Birasol"},
  {id:"wallnut",           n:"Nuez"},
  {id:"wintermelon",       n:"Melonpulta congelada"},
  {id:"xshot",             n:"Rotinabo"}
];
const PMAP = Object.fromEntries(PLANTS.map(p => [p.id, p]));

const GRID_META = {
  gravestone_egypt:  {ic:"🪦", lbl:"Lápida Egipto"},
  gravestone_dark:   {ic:"🪦", lbl:"Lápida Oscura"},
  goldtile:          {ic:"🟨", lbl:"Dorada"},
  slider_up:         {ic:"⬆️", lbl:"Hielo ↑"},
  slider_down:       {ic:"⬇️", lbl:"Hielo ↓"},
  zombiepotion_speed:     {ic:"🧪", lbl:"Poción Vel."},
  zombiepotion_toughness: {ic:"🧪", lbl:"Poción Dur."},
  flame_spreader_trap:    {ic:"🔥", lbl:"Fuego"},
  zomboss_boulder_trap_falling_forward: {ic:"🪨", lbl:"Roca"}
};

const ZMAP = Object.fromEntries(ZOMBIES.map(z => [z.id, z]));
let serverStatus = { version:"4.5.2", locale:"es", onWorldMap:false, inLevel:false, savedLevels:[] };

function makeEmptyTiles(){
  const arr = [];
  for(let y=0;y<5;y++){
    const row = [];
    for(let x=0;x<9;x++) row.push({gridItem:null, power:null, rail:false, plant:null, frozen:false});
    arr.push(row);
  }
  return arr;
}

function makeDefaultMods(){
  return {
    potions:false, potInit:4, potMax:15, potMinT:4, potMaxT:8,
    sunBomb:false,
    flower:false, flowerCol:4,
    plantsLost:false, plantsLostMax:3,
    simulPlants:false, simulPlantsMax:15,
    sunProd:false, sunProdAmt:2000,
    sunUsed:false, sunUsedAmt:1500,
    holdout:false, holdoutSec:45,
    saveMowers:false,
    bannedPlants:[],
    presetPlants:[],
    presetOnly:false,
    conveyorSpeed:100,
    conveyorPlants:[
      {type:"peashooter", weight:100},
      {type:"repeater",   weight:60},
      {type:"wallnut",    weight:50},
      {type:"cherry_bomb",weight:30}
    ]
  };
}

let state = {
  name: "Mi Nivel Sandbox",
  description: "Sandbox Editor",
  stage: "ModernStage",
  mode: "last_stand",
  sun: 2000,
  plantfood: 3,
  mowers: true,
  flags: 2,
  wavesPerFlag: 4,
  selectedWave: 0,
  waves: [],
  tiles: makeEmptyTiles(),
  piratePlanks: [true, true, true, true, true],
  mods: makeDefaultMods()
};

let activeTool = "eraser";
let brushPlant = "sunflower";
let brushFrozen = false;
let isPainting = false;
let paintEraseMode = false;

function switchTab(tab){
  document.getElementById("tabWaves").classList.toggle("active", tab === "waves");
  document.getElementById("tabTiles").classList.toggle("active", tab === "tiles");
  document.getElementById("tabMods").classList.toggle("active", tab === "mods");
  document.getElementById("viewWaves").classList.toggle("hidden", tab !== "waves");
  document.getElementById("viewTiles").classList.toggle("hidden", tab !== "tiles");
  document.getElementById("viewMods").classList.toggle("hidden", tab !== "mods");
  if(tab === "tiles") renderBoard();
  if(tab === "mods") syncModsToUI();
}

function syncModsFromUI(){
  const m = state.mods;
  m.potions = document.getElementById("modPotions").checked;
  m.potInit = clamp(parseInt(document.getElementById("modPotInit").value||4,10), 1, 15);
  m.potMax  = clamp(parseInt(document.getElementById("modPotMax").value||15,10), 1, 25);
  m.potMinT = clamp(parseInt(document.getElementById("modPotMin").value||4,10), 1, 30);
  m.potMaxT = Math.max(m.potMinT, clamp(parseInt(document.getElementById("modPotMaxT").value||8,10), 1, 60));
  m.sunBomb = document.getElementById("modSunBomb").checked;
  m.flower = document.getElementById("chFlower").checked;
  m.flowerCol = clamp(parseInt(document.getElementById("chFlowerCol").value||4,10), 1, 8);
  m.plantsLost = document.getElementById("chLost").checked;
  m.plantsLostMax = clamp(parseInt(document.getElementById("chLostMax").value||3,10), 0, 30);
  m.simulPlants = document.getElementById("chSimul").checked;
  m.simulPlantsMax = clamp(parseInt(document.getElementById("chSimulMax").value||15,10), 1, 45);
  m.sunProd = document.getElementById("chSunProd").checked;
  m.sunProdAmt = clamp(parseInt(document.getElementById("chSunProdAmt").value||2000,10), 100, 50000);
  m.sunUsed = document.getElementById("chSunUsed").checked;
  m.sunUsedAmt = clamp(parseInt(document.getElementById("chSunUsedAmt").value||1500,10), 100, 50000);
  m.holdout = document.getElementById("chHoldout").checked;
  m.holdoutSec = clamp(parseInt(document.getElementById("chHoldoutSec").value||45,10), 5, 300);
  m.saveMowers = document.getElementById("chMowers").checked;
}

function syncModsToUI(){
  const m = state.mods;
  document.getElementById("modPotions").checked = m.potions;
  document.getElementById("modPotInit").value = m.potInit;
  document.getElementById("modPotMax").value = m.potMax;
  document.getElementById("modPotMin").value = m.potMinT;
  document.getElementById("modPotMaxT").value = m.potMaxT;
  document.getElementById("modSunBomb").checked = m.sunBomb;
  document.getElementById("chFlower").checked = m.flower;
  document.getElementById("chFlowerCol").value = m.flowerCol;
  document.getElementById("chLost").checked = m.plantsLost;
  document.getElementById("chLostMax").value = m.plantsLostMax;
  document.getElementById("chSimul").checked = m.simulPlants;
  document.getElementById("chSimulMax").value = m.simulPlantsMax;
  document.getElementById("chSunProd").checked = m.sunProd;
  document.getElementById("chSunProdAmt").value = m.sunProdAmt;
  document.getElementById("chSunUsed").checked = m.sunUsed;
  document.getElementById("chSunUsedAmt").value = m.sunUsedAmt;
  document.getElementById("chHoldout").checked = m.holdout;
  document.getElementById("chHoldoutSec").value = m.holdoutSec;
  document.getElementById("chMowers").checked = m.saveMowers;
  document.getElementById("presetMethod").value = m.presetOnly ? "preset" : "chooser";
  document.getElementById("convSpeed").value = m.conveyorSpeed || 100;
  renderBanGrid();
  renderPresetGrid();
  renderConveyorList();
}

function onModeChange(val){
  state.mode = val;
  if(val === "conveyor"){
    showToast("Modo Cinta activado — configura las plantas en ⚙️ Modificadores");
  }
}

function enableConveyorMode(){
  state.mode = "conveyor";
  document.getElementById("inMode").value = "conveyor";
  showToast("Modo cambiado a Cinta transportadora");
}

function addConveyorPlant(){
  const id = document.getElementById("convPlantPick").value;
  if(!id) return;
  const ex = state.mods.conveyorPlants.find(p => p.type === id);
  if(ex) ex.weight = Math.min(300, ex.weight + 20);
  else state.mods.conveyorPlants.push({type: id, weight: 80});
  renderConveyorList();
}

function stepConveyorWeight(idx, delta){
  const p = state.mods.conveyorPlants[idx];
  if(!p) return;
  p.weight += delta;
  if(p.weight <= 0) state.mods.conveyorPlants.splice(idx, 1);
  else if(p.weight > 300) p.weight = 300;
  renderConveyorList();
}

function clearConveyor(){
  state.mods.conveyorPlants = [];
  renderConveyorList();
}

function renderConveyorList(){
  const box = document.getElementById("convList");
  if(!box) return;
  const list = state.mods.conveyorPlants;
  document.getElementById("convCountLbl").textContent = String(list.length);
  if(list.length === 0){
    box.innerHTML = `<div style="color:var(--md-on-surf-v);font-size:12px">Sin plantas en la cinta. Añade al menos una arriba.</div>`;
    return;
  }
  box.innerHTML = "";
  list.forEach((p, idx) => {
    const pn = (PMAP[p.type] && PMAP[p.type].n) ? PMAP[p.type].n : p.type;
    const row = document.createElement("div");
    row.className = "conv-row";
    row.innerHTML = `
      <div><strong>${pn}</strong> <span style="font-size:11px;color:var(--md-on-surf-v)">(${p.type})</span></div>
      <div class="qty-box">
        <button onclick="stepConveyorWeight(${idx}, -10)">-</button>
        <span title="Peso / frecuencia">${p.weight}</span>
        <button onclick="stepConveyorWeight(${idx}, 10)">+</button>
      </div>
      <button class="btn btn-sm btn-red" onclick="stepConveyorWeight(${idx}, -999)">×</button>`;
    box.appendChild(row);
  });
}

function togglePresetPlant(id){
  const list = state.mods.presetPlants;
  const idx = list.indexOf(id);
  if(idx >= 0) list.splice(idx, 1);
  else {
    if(list.length >= 8){ showToast("Máximo 8 plantas forzadas", true); return; }
    list.push(id);
  }
  renderPresetGrid();
}

function clearPresetPlants(){
  state.mods.presetPlants = [];
  renderPresetGrid();
}

function renderPresetGrid(){
  const grid = document.getElementById("presetGrid");
  if(!grid) return;
  const q = (document.getElementById("presetSearch")?.value || "").toLowerCase().trim();
  const forced = new Set(state.mods.presetPlants);
  document.getElementById("presetCountLbl").textContent = String(forced.size);
  grid.innerHTML = "";
  PLANTS.forEach(p => {
    if(q && !p.n.toLowerCase().includes(q) && !p.id.toLowerCase().includes(q)) return;
    const isF = forced.has(p.id);
    const btn = document.createElement("button");
    btn.className = "ban-chip" + (isF ? " forced" : "");
    btn.onclick = () => togglePresetPlant(p.id);
    btn.innerHTML = `<span>${p.n}</span><span>${isF ? "🔒" : ""}</span>`;
    grid.appendChild(btn);
  });
}

function toggleBannedPlant(id){
  const list = state.mods.bannedPlants;
  const idx = list.indexOf(id);
  if(idx >= 0) list.splice(idx, 1);
  else list.push(id);
  renderBanGrid();
}

function banSunProducers(){
  const sunIds = ["sunflower","twinsunflower","sunshroom","sunbean","primalsunflower","moonflower","goldbloom","toadstool","goldleaf"];
  sunIds.forEach(id => { if(!state.mods.bannedPlants.includes(id)) state.mods.bannedPlants.push(id); });
  renderBanGrid();
  showToast("Productoras de sol bloqueadas");
}

function clearBannedPlants(){
  state.mods.bannedPlants = [];
  renderBanGrid();
}

function renderBanGrid(){
  const grid = document.getElementById("banGrid");
  if(!grid) return;
  const q = (document.getElementById("banSearch")?.value || "").toLowerCase().trim();
  const banned = new Set(state.mods.bannedPlants);
  document.getElementById("banCountLbl").textContent = String(banned.size);
  grid.innerHTML = "";
  PLANTS.forEach(p => {
    if(q && !p.n.toLowerCase().includes(q) && !p.id.toLowerCase().includes(q)) return;
    const isB = banned.has(p.id);
    const btn = document.createElement("button");
    btn.className = "ban-chip" + (isB ? " banned" : "");
    btn.onclick = () => toggleBannedPlant(p.id);
    btn.innerHTML = `<span>${p.n}</span><span>${isB ? "🚫" : ""}</span>`;
    grid.appendChild(btn);
  });
}

function resetMods(){
  state.mods = makeDefaultMods();
  syncModsToUI();
  showToast("Modificadores restablecidos");
}

function selectTool(t){
  activeTool = t;
  document.querySelectorAll(".tool-btn").forEach(b => b.classList.remove("active"));
  const el = document.getElementById("tool_" + t);
  if(el) el.classList.add("active");
}

function togglePlank(row, val){
  state.piratePlanks[row] = !!val;
}

function clearBoard(){
  state.tiles = makeEmptyTiles();
  renderBoard();
  showToast("Tablero 9×5 limpiado");
}

function applyBrush(x, y, forceErase){
  const cell = state.tiles[y][x];
  if(forceErase || activeTool === "eraser"){
    cell.gridItem = null; cell.power = null; cell.rail = false; cell.plant = null; cell.frozen = false;
  } else if(activeTool === "rail"){
    cell.rail = true;
  } else if(activeTool.startsWith("pt_")){
    cell.power = activeTool.slice(3);
  } else if(activeTool === "plant"){
    cell.plant = brushPlant;
    cell.frozen = brushFrozen;
  } else if(GRID_META[activeTool]){
    cell.gridItem = activeTool;
  }
  renderBoard();
}

function renderBoard(){
  const board = document.getElementById("lawnBoard");
  board.innerHTML = "";
  board.appendChild(document.createElement("div"));
  for(let x=0;x<9;x++){
    const h = document.createElement("div");
    h.className = "lawn-hdr";
    h.textContent = "Col " + (x + 1);
    board.appendChild(h);
  }
  let nItems = 0, nPower = 0, nRails = 0, nPlants = 0;
  for(let y=0;y<5;y++){
    const rl = document.createElement("div");
    rl.className = "lawn-row-lbl";
    rl.textContent = "F" + (y + 1);
    board.appendChild(rl);
    for(let x=0;x<9;x++){
      const c = state.tiles[y][x];
      if(c.gridItem) nItems++;
      if(c.power) nPower++;
      if(c.rail) nRails++;
      if(c.plant) nPlants++;

      const div = document.createElement("div");
      div.className = "tile-cell " + (((x + y) % 2 === 0) ? "even" : "odd") +
        (c.power ? (" pt-" + c.power) : "") + (c.rail ? " has-rail" : "");
      div.onmousedown = (ev) => {
        ev.preventDefault();
        isPainting = true;
        paintEraseMode = (ev.button === 2);
        applyBrush(x, y, paintEraseMode);
      };
      div.onmouseenter = () => { if(isPainting) applyBrush(x, y, paintEraseMode); };
      div.oncontextmenu = (ev) => ev.preventDefault();

      let html = "";
      if(c.rail) html += `<span class="tile-badge-tl">🚃</span>`;
      if(c.plant){
        const pn = (PMAP[c.plant] && PMAP[c.plant].n) ? PMAP[c.plant].n : c.plant;
        html += `<div class="tile-icon">${c.frozen ? "🧊" : "🌱"}</div><div class="tile-sub">${pn}</div>`;
      } else if(c.gridItem && GRID_META[c.gridItem]){
        html += `<div class="tile-icon">${GRID_META[c.gridItem].ic}</div><div class="tile-sub">${GRID_META[c.gridItem].lbl}</div>`;
      }
      if(c.plant && c.gridItem && GRID_META[c.gridItem]){
        html += `<span class="tile-badge-br">${GRID_META[c.gridItem].ic}</span>`;
      }
      div.innerHTML = html;
      board.appendChild(div);
    }
  }
  document.getElementById("boardStats").textContent =
    `Objetos: ${nItems} · Poder: ${nPower} · Raíles: ${nRails} · Plantas: ${nPlants} (clic der. borra)`;
  const pb = document.getElementById("piratePlankBar");
  pb.classList.toggle("hidden", state.stage !== "PirateStage");
  if(state.stage === "PirateStage"){
    const cbs = pb.querySelectorAll("input[type=checkbox]");
    cbs.forEach((cb, idx) => cb.checked = !!state.piratePlanks[idx]);
  }
}
window.addEventListener("mouseup", () => { isPainting = false; });

function initPlantBrush(){
  const sel = document.getElementById("inBrushPlant");
  const csel = document.getElementById("convPlantPick");
  sel.innerHTML = "";
  if(csel) csel.innerHTML = "";
  PLANTS.forEach(p => {
    const o = document.createElement("option");
    o.value = p.id; o.textContent = p.n;
    sel.appendChild(o);
    if(csel){
      const o2 = document.createElement("option");
      o2.value = p.id; o2.textContent = p.n;
      csel.appendChild(o2);
    }
  });
  sel.value = brushPlant;
  if(csel) csel.value = "peashooter";
}

function clamp(v, lo, hi){ return Math.max(lo, Math.min(hi, isNaN(v)?lo:v)); }

function makeEmptyWave(){
  return { zombies: [], plantfood: 0, events: [] };
}

function initDefaultWaves(){
  state.waves = [];
  const total = state.flags * state.wavesPerFlag;
  for(let i=0;i<total;i++) state.waves.push(makeEmptyWave());
  autoFillWaves(true);
}

function setSun(v){
  state.sun = v;
  document.getElementById("inSun").value = v;
}

function applyFlagGrid(){
  const f = Math.max(1, parseInt(document.getElementById("inFlags").value||1,10) || 1);
  const wpf = Math.max(1, parseInt(document.getElementById("inWpf").value||1,10) || 1);
  state.flags = f;
  state.wavesPerFlag = wpf;
  document.getElementById("inFlags").value = f;
  document.getElementById("inWpf").value = wpf;
  const total = f * wpf;
  while(state.waves.length < total) state.waves.push(makeEmptyWave());
  if(state.waves.length > total) state.waves.length = total;
  if(state.selectedWave >= state.waves.length) state.selectedWave = state.waves.length - 1;
  renderAll();
}

function addWave(){
  state.waves.push(makeEmptyWave());
  state.selectedWave = state.waves.length - 1;
  renderAll();
}

function duplicateWave(){
  const cur = state.waves[state.selectedWave];
  if(!cur) return;
  const copy = JSON.parse(JSON.stringify(cur));
  state.waves.splice(state.selectedWave + 1, 0, copy);
  state.selectedWave++;
  renderAll();
}

function clearWave(){
  if(!state.waves[state.selectedWave]) return;
  state.waves[state.selectedWave] = makeEmptyWave();
  renderAll();
}

function deleteWave(){
  if(state.waves.length <= 1){
    showToast("El nivel necesita al menos 1 oleada", true);
    return;
  }
  state.waves.splice(state.selectedWave, 1);
  if(state.selectedWave >= state.waves.length) state.selectedWave = state.waves.length - 1;
  state.flags = Math.max(1, Math.floor(state.waves.length / Math.max(1, state.wavesPerFlag)));
  document.getElementById("inFlags").value = state.flags;
  renderAll();
}

function moveWave(dir){
  const i = state.selectedWave;
  const j = i + dir;
  if(j < 0 || j >= state.waves.length) return;
  const tmp = state.waves[i];
  state.waves[i] = state.waves[j];
  state.waves[j] = tmp;
  state.selectedWave = j;
  renderAll();
}

function autoFillWaves(silent){
  const st = STAGES.find(s => s.id === state.stage) || STAGES[0];
  const pool = ZOMBIES.filter(z => z.w === st.world);
  const basic = pool[0]?.id || "tutorial";
  const cone  = pool[1]?.id || "tutorial_armor1";
  const bucket= pool[2]?.id || "tutorial_armor2";
  const specs = pool.slice(3).filter(z => !z.id.includes("flag") && !z.id.includes("gargantuar"));
  const garg  = pool.find(z => z.id.includes("gargantuar"))?.id || "tutorial_gargantuar";

  const total = state.waves.length;
  for(let i=0;i<total;i++){
    const w = makeEmptyWave();
    const isFlag = ((i + 1) % state.wavesPerFlag) === 0;
    const prog = (i + 1) / Math.max(1, total);
    w.zombies.push({type: basic, count: isFlag ? 3 + Math.floor(prog*4) : 1 + Math.floor(prog*3), row: 0});
    if(i >= 1) w.zombies.push({type: cone, count: isFlag ? 2 + Math.floor(prog*3) : 1 + Math.floor(prog*2), row: 0});
    if(prog >= 0.35) w.zombies.push({type: bucket, count: isFlag ? 2 : 1, row: 0});
    if(specs.length && (isFlag || prog >= 0.3)){
      const sp = specs[i % specs.length];
      w.zombies.push({type: sp.id, count: isFlag ? 2 : 1, row: 0});
    }
    if(isFlag && prog >= 0.75){
      w.zombies.push({type: garg, count: 1, row: 0});
    }
    state.waves[i] = w;
  }
  renderAll();
  if(!silent) showToast("Oleadas generadas según el mundo elegido");
}

function addZombieToWave(id){
  const w = state.waves[state.selectedWave];
  if(!w) return;
  const ex = w.zombies.find(z => z.type === id && z.row === 0);
  if(ex) ex.count = Math.min(30, ex.count + 1);
  else w.zombies.push({type: id, count: 1, row: 0});
  renderAll();
}

function stepZombieCount(idx, delta){
  const w = state.waves[state.selectedWave];
  if(!w || !w.zombies[idx]) return;
  w.zombies[idx].count += delta;
  if(w.zombies[idx].count <= 0) w.zombies.splice(idx, 1);
  else if(w.zombies[idx].count > 30) w.zombies[idx].count = 30;
  renderAll();
}

function setZombieRow(idx, row){
  const w = state.waves[state.selectedWave];
  if(!w || !w.zombies[idx]) return;
  w.zombies[idx].row = parseInt(row, 10) || 0;
}

function setWavePF(v){
  const w = state.waves[state.selectedWave];
  if(!w) return;
  w.plantfood = clamp(parseInt(v||0, 10), 0, 5);
  renderWaveList();
}

function addWaveEvent(){
  const w = state.waves[state.selectedWave];
  if(!w) return;
  const kind = document.getElementById("newEventType").value;
  if(kind === "sandstorm") w.events.push({kind, zombie:"mummy_armor1", count:3, colStart:4, colEnd:8});
  else if(kind === "raiding") w.events.push({kind, count:5});
  else if(kind === "botrain") w.events.push({kind, count:4});
  else if(kind === "parachute") w.events.push({kind, count:4});
  else if(kind === "portal") w.events.push({kind, portal:"egypt", col:6, row:3});
  else if(kind === "dino") w.events.push({kind, dino:"raptor", row:3});
  else if(kind === "tide") w.events.push({kind, col:5});
  else if(kind === "jam") w.events.push({kind, jam:"jam_punk"});
  renderAll();
}

function removeWaveEvent(idx){
  const w = state.waves[state.selectedWave];
  if(!w) return;
  w.events.splice(idx, 1);
  renderAll();
}

/* Build standard PvZ2 LevelDefinition JSON */
function buildLevelJson(){
  const st = STAGES.find(s => s.id === state.stage) || STAGES[0];
  const modules = [
    "RTID(ZombiesDeadWinCon@LevelModules)",
    "RTID(DefaultZombieWinCondition@LevelModules)",
    "RTID(NewWaves@CurrentLevel)"
  ];
  if(state.mode === "conveyor"){
    modules.push("RTID(ConveyorBelt@CurrentLevel)");
  } else {
    modules.push("RTID(SeedBank@CurrentLevel)");
    if(state.mode === "last_stand") modules.push("RTID(LastStand@CurrentLevel)");
    else modules.push("RTID(DefaultSunDropper@LevelModules)");
  }
  if(state.mowers) modules.push(`RTID(${st.mower}@LevelModules)`);
  if(state.stage === "BeachStage"){
    modules.push("RTID(Tide@CurrentLevel)");
  }

  /* Phase 2: Collect 9x5 tile placements */
  const gridPlacements = [];
  const powerTiles = [];
  const plantPlacements = [];
  const rails = [];
  const railcarts = [];
  for(let y=0;y<5;y++){
    for(let x=0;x<9;x++){
      const c = state.tiles[y][x];
      if(c.gridItem) gridPlacements.push({ GridX: x, GridY: y, TypeName: c.gridItem });
      if(c.power) powerTiles.push({ Group: c.power, Location: { mX: x, mY: y }, PropagationDelay: 1.5 });
      if(c.plant){
        const pe = { GridX: x, GridY: y, TypeName: c.plant };
        if(c.frozen) pe.Condition = "icecubed";
        plantPlacements.push(pe);
      }
    }
  }
  /* Group contiguous rail cells per column into Rails + one Railcart per segment */
  for(let x=0;x<9;x++){
    let y = 0;
    while(y < 5){
      if(!state.tiles[y][x].rail){ y++; continue; }
      const y0 = y;
      while(y + 1 < 5 && state.tiles[y + 1][x].rail) y++;
      rails.push({ Column: x, RowStart: y0, RowEnd: y });
      railcarts.push({ Column: x, Row: y0 });
      y++;
    }
  }
  if(gridPlacements.length) modules.push("RTID(InitialGridItems@CurrentLevel)");
  if(powerTiles.length) modules.push("RTID(PowerTiles@CurrentLevel)");
  if(plantPlacements.length) modules.push("RTID(InitialPlants@CurrentLevel)");
  if(rails.length) modules.push("RTID(Railcarts@CurrentLevel)");
  const customPlanks = state.stage === "PirateStage" && state.piratePlanks.some(v => !v);
  if(customPlanks) modules.push("RTID(PiratePlanks@CurrentLevel)");

  /* Phase 3: Modifiers & StarChallenges */
  const m = state.mods;
  if(m.potions) modules.push("RTID(ZombiePotions@CurrentLevel)");
  if(m.sunBomb) modules.push("RTID(SunBombs@CurrentLevel)");
  const challengeRefs = [];
  const challengeObjs = [];
  if(m.flower){
    challengeRefs.push("RTID(ChFlower@CurrentLevel)");
    challengeObjs.push({ aliases:["ChFlower"], objclass:"StarChallengeZombieDistanceProps", objdata:{ TargetDistance: clamp(m.flowerCol,1,8) } });
  }
  if(m.plantsLost){
    challengeRefs.push("RTID(ChPlantsLost@CurrentLevel)");
    challengeObjs.push({ aliases:["ChPlantsLost"], objclass:"StarChallengePlantsLostProps", objdata:{ MaximumPlantsLost: clamp(m.plantsLostMax,0,30) } });
  }
  if(m.simulPlants){
    challengeRefs.push("RTID(ChSimulPlants@CurrentLevel)");
    challengeObjs.push({ aliases:["ChSimulPlants"], objclass:"StarChallengeSimultaneousPlantsProps", objdata:{ MaximumPlants: clamp(m.simulPlantsMax,1,45) } });
  }
  if(m.sunProd){
    challengeRefs.push("RTID(ChSunProd@CurrentLevel)");
    challengeObjs.push({ aliases:["ChSunProd"], objclass:"StarChallengeSunProducedProps", objdata:{ TargetSun: clamp(m.sunProdAmt,100,50000) } });
  }
  if(m.sunUsed){
    challengeRefs.push("RTID(ChSunUsed@CurrentLevel)");
    challengeObjs.push({ aliases:["ChSunUsed"], objclass:"StarChallengeSunUsedProps", objdata:{ MaximumSun: clamp(m.sunUsedAmt,100,50000) } });
  }
  if(m.holdout){
    challengeRefs.push("RTID(ChHoldout@CurrentLevel)");
    challengeObjs.push({ aliases:["ChHoldout"], objclass:"StarChallengeSpendSunHoldoutProps", objdata:{ HoldoutSeconds: clamp(m.holdoutSec,5,300) } });
  }
  if(m.saveMowers){
    challengeRefs.push("RTID(ChSaveMowers@CurrentLevel)");
    challengeObjs.push({ aliases:["ChSaveMowers"], objclass:"StarChallengeSaveMowersProps", objdata:{} });
  }
  if(challengeRefs.length) modules.push("RTID(ChallengeModule@CurrentLevel)");

  modules.push("RTID(StandardIntro@LevelModules)");

  const objects = [
    {
      objclass: "LevelDefinition",
      objdata: {
        Description: state.description || "",
        LevelNumber: 1,
        Loot: "RTID(DefaultLoot@LevelModules)",
        Modules: modules,
        Name: state.name || "Sandbox",
        NormalPresentTable: "egypt_normal_01",
        ShinyPresentTable: "egypt_shiny_01",
        StageModule: `RTID(${st.id}@LevelModules)`,
        StartingSun: state.sun
      }
    }
  ];

  if(state.mode === "conveyor"){
    const convPool = (m.conveyorPlants && m.conveyorPlants.length)
      ? m.conveyorPlants
      : [{type:"peashooter", weight:100}];
    objects.push({
      aliases: ["ConveyorBelt"],
      objclass: "ConveyorSeedBankProperties",
      objdata: {
        DropDelayConditions: [
          { Delay: 3, MaxPackets: 0 },
          { Delay: 6, MaxPackets: 2 },
          { Delay: 9, MaxPackets: 4 },
          { Delay: 12, MaxPackets: 8 }
        ],
        InitialPlantList: convPool.map(p => ({ PlantType: p.type, Weight: clamp(p.weight||80, 1, 300) })),
        SpeedConditions: [
          { MaxPackets: 0, Speed: clamp(m.conveyorSpeed||100, 30, 250) }
        ]
      }
    });
  } else {
    const sbData = {
      SelectionMethod: (m.presetOnly && m.presetPlants && m.presetPlants.length) ? "preset" : "chooser"
    };
    if(m.bannedPlants && m.bannedPlants.length) sbData.PlantBlackList = [...m.bannedPlants];
    if(m.presetPlants && m.presetPlants.length){
      sbData.PresetPlantList = (serverStatus.version === "6.6.1")
        ? m.presetPlants.map(id => ({ Level: -1, PlantType: id }))
        : [...m.presetPlants];
    }
    objects.push({
      aliases: ["SeedBank"],
      objclass: "SeedBankProperties",
      objdata: sbData
    });
  }

  if(state.mode === "last_stand"){
    objects.push({
      aliases: ["LastStand"],
      objclass: "LastStandMinigameProperties",
      objdata: {
        StartingPlantfood: clamp(state.plantfood, 0, 5),
        StartingSun: state.sun
      }
    });
  }

  if(state.stage === "BeachStage"){
    objects.push({
      aliases: ["Tide"],
      objclass: "TideProperties",
      objdata: { StartingWaveLocation: 6 }
    });
  }
  if(gridPlacements.length){
    objects.push({
      aliases: ["InitialGridItems"],
      objclass: "InitialGridItemProperties",
      objdata: { InitialGridItemPlacements: gridPlacements }
    });
  }
  if(powerTiles.length){
    objects.push({
      aliases: ["PowerTiles"],
      objclass: "PowerTileProperties",
      objdata: { LinkedTiles: powerTiles }
    });
  }
  if(plantPlacements.length){
    objects.push({
      aliases: ["InitialPlants"],
      objclass: "InitialPlantProperties",
      objdata: { InitialPlantPlacements: plantPlacements }
    });
  }
  if(rails.length){
    objects.push({
      aliases: ["Railcarts"],
      objclass: "RailcartProperties",
      objdata: { RailcartType: "railcart_cowboy", Railcarts: railcarts, Rails: rails }
    });
  }
  if(customPlanks){
    const rows = [];
    state.piratePlanks.forEach((on, r) => { if(on) rows.push(r); });
    objects.push({
      aliases: ["PiratePlanks"],
      objclass: "PiratePlankProperties",
      objdata: { PlankRows: rows }
    });
  }
  if(m.potions){
    objects.push({
      aliases: ["ZombiePotions"],
      objclass: "ZombiePotionModuleProperties",
      objdata: {
        InitialPotionCount: m.potInit,
        MaxPotionCount: m.potMax,
        PotionSpawnTimer: { Min: m.potMinT, Max: m.potMaxT },
        PotionTypes: ["zombiepotion_speed", "zombiepotion_toughness"]
      }
    });
  }
  if(m.sunBomb){
    objects.push({
      aliases: ["SunBombs"],
      objclass: "SunBombChallengeProperties",
      objdata: {
        PlantBombExplosionRadius: 25,
        PlantDamage: 500,
        ZombieBombExplosionRadius: 80,
        ZombieDamage: 500
      }
    });
  }
  if(challengeRefs.length){
    objects.push({
      aliases: ["ChallengeModule"],
      objclass: "StarChallengeModuleProperties",
      objdata: { Challenges: [challengeRefs], ChallengesAlwaysAvailable: true }
    });
    challengeObjs.forEach(o => objects.push(o));
  }

  const waveRefs = [];
  const waveObjs = [];

  state.waves.forEach((w, idx) => {
    const num = idx + 1;
    const refs = [];
    const zArr = [];
    w.zombies.forEach(z => {
      for(let k=0;k<z.count;k++){
        const entry = { Type: `RTID(${z.type}@ZombieTypes)` };
        if(z.row >= 1 && z.row <= 5) entry.Row = String(z.row);
        zArr.push(entry);
      }
    });
    const jamEvs = w.events.filter(ev => ev.kind === "jam").map(ev => ev.jam || "jam_punk");
    if(zArr.length === 0 && w.events.length === 0){
      zArr.push({ Type: "RTID(tutorial@ZombieTypes)" });
    }
    if(zArr.length > 0 || jamEvs.length > 0){
      const alias = `Wave${num}`;
      refs.push(`RTID(${alias}@CurrentLevel)`);
      const objdata = { Zombies: zArr };
      if(jamEvs.length > 0) objdata.NotificationEvents = jamEvs;
      if(state.mode === "normal" && w.plantfood > 0) objdata.AdditionalPlantfood = w.plantfood;
      else if(state.mode === "normal" && num === 1 && state.plantfood > 0) objdata.AdditionalPlantfood = Math.min(state.plantfood, 3);
      waveObjs.push({
        aliases: [alias],
        objclass: "SpawnZombiesJitteredWaveActionProps",
        objdata
      });
    }

    w.events.forEach((ev, eidx) => {
      if(ev.kind === "jam") return;
      const alias = `Wave${num}Ev${eidx+1}`;
      refs.push(`RTID(${alias}@CurrentLevel)`);
      if(ev.kind === "sandstorm"){
        const sz = [];
        for(let k=0;k<(ev.count||3);k++) sz.push({ Type: `RTID(${ev.zombie||"mummy_armor1"}@ZombieTypes)` });
        waveObjs.push({
          aliases: [alias],
          objclass: "StormZombieSpawnerProps",
          objdata: {
            ColumnEnd: clamp(ev.colEnd||8, 1, 9),
            ColumnStart: clamp(ev.colStart||4, 1, 9),
            GroupSize: 1, TimeBetweenGroups: 1, Type: "sandstorm", Zombies: sz
          }
        });
      } else if(ev.kind === "raiding"){
        waveObjs.push({
          aliases: [alias],
          objclass: "RaidingPartyZombieSpawnerProps",
          objdata: { GroupSize: 2, SwashbucklerCount: clamp(ev.count||5, 1, 20), TimeBetweenGroups: 2 }
        });
      } else if(ev.kind === "botrain"){
        waveObjs.push({
          aliases: [alias],
          objclass: "SpiderRainZombieSpawnerProps",
          objdata: {
            ColumnEnd: 8, ColumnStart: 4, GroupSize: 2,
            SpiderCount: clamp(ev.count||4, 1, 20), SpiderZombieName: "future_imp",
            TimeBeforeFullSpawn: 1, TimeBetweenGroups: 1, ZombieFallTime: 1.5
          }
        });
      } else if(ev.kind === "parachute"){
        waveObjs.push({
          aliases: [alias],
          objclass: "ParachuteRainZombieSpawnerProps",
          objdata: {
            ColumnEnd: 8, ColumnStart: 4, GroupSize: 2,
            SpiderCount: clamp(ev.count||4, 1, 20), SpiderZombieName: "lostcity_lostpilot",
            TimeBeforeFullSpawn: 1, TimeBetweenGroups: 1, ZombieFallTime: 1.5
          }
        });
      } else if(ev.kind === "portal"){
        waveObjs.push({
          aliases: [alias],
          objclass: "SpawnModernPortalsWaveActionProps",
          objdata: {
            PortalColumn: clamp((ev.col||6) - 1, 0, 8),
            PortalRow: clamp((ev.row||3) - 1, 0, 4),
            PortalType: ev.portal || "egypt"
          }
        });
      } else if(ev.kind === "dino"){
        waveObjs.push({
          aliases: [alias],
          objclass: "DinoWaveActionProps",
          objdata: {
            DinoRow: clamp((ev.row||3) - 1, 0, 4),
            DinoType: ev.dino || "raptor"
          }
        });
      } else if(ev.kind === "tide"){
        waveObjs.push({
          aliases: [alias],
          objclass: "TidalChangeWaveActionProps",
          objdata: { TidalChange: { ChangeAmount: clamp(ev.col||5, 0, 9), ChangeType: "absolute" } }
        });
      }
    });

    waveRefs.push(refs);
  });

  objects.push({
    aliases: ["NewWaves"],
    objclass: "WaveManagerModuleProperties",
    objdata: { WaveManagerProps: "RTID(WaveManagerProps@CurrentLevel)" }
  });
  objects.push({
    aliases: ["WaveManagerProps"],
    objclass: "WaveManagerProperties",
    objdata: {
      FlagWaveInterval: Math.max(1, state.wavesPerFlag),
      WaveCount: state.waves.length,
      Waves: waveRefs
    }
  });
  waveObjs.forEach(o => objects.push(o));

  return { version: 1, objects };
}

function loadFromLevelJson(doc){
  if(!doc || !Array.isArray(doc.objects)) throw new Error("JSON sin array objects");
  const byAlias = {};
  let lvl = null, wmp = null, ls = null, conv = null;
  doc.objects.forEach(o => {
    if(o.objclass === "LevelDefinition") lvl = o.objdata || {};
    if(o.objclass === "WaveManagerProperties") wmp = o.objdata || {};
    if(o.objclass === "LastStandMinigameProperties") ls = o.objdata || {};
    if(o.objclass === "ConveyorSeedBankProperties") conv = o.objdata || {};
    if(Array.isArray(o.aliases)) o.aliases.forEach(a => byAlias[a] = o);
  });
  if(!lvl) throw new Error("No contiene LevelDefinition");

  state.name = lvl.Name || "Nivel Cargado";
  state.description = (lvl.Description != null) ? String(lvl.Description) : "";
  const sm = String(lvl.StageModule || "");
  const mStage = sm.match(/RTID\(([^@]+)@/);
  if(mStage && STAGES.some(s => s.id === mStage[1])) state.stage = mStage[1];
  state.mode = conv ? "conveyor" : (ls ? "last_stand" : "normal");
  state.sun = Number((ls && ls.StartingSun != null) ? ls.StartingSun : (lvl.StartingSun != null ? lvl.StartingSun : 500));
  state.plantfood = ls && ls.StartingPlantfood != null ? Number(ls.StartingPlantfood) : 3;
  state.mowers = Array.isArray(lvl.Modules) && lvl.Modules.some(m => String(m).includes("Mowers"));

  const wavesArr = (wmp && Array.isArray(wmp.Waves)) ? wmp.Waves : [];
  state.wavesPerFlag = Math.max(1, Number(wmp && wmp.FlagWaveInterval ? wmp.FlagWaveInterval : 4) || 4);
  state.flags = Math.max(1, Math.ceil(Math.max(1, wavesArr.length) / state.wavesPerFlag));
  state.waves = wavesArr.map(refs => {
    const w = makeEmptyWave();
    (Array.isArray(refs) ? refs : []).forEach(r => {
      const m = String(r).match(/RTID\(([^@]+)@/);
      const obj = m ? byAlias[m[1]] : null;
      if(!obj || !obj.objdata) return;
      if(obj.objclass === "SpawnZombiesJitteredWaveActionProps"){
        if(obj.objdata.AdditionalPlantfood) w.plantfood = Number(obj.objdata.AdditionalPlantfood);
        if(Array.isArray(obj.objdata.NotificationEvents)){
          obj.objdata.NotificationEvents.forEach(ne => {
            if(String(ne).startsWith("jam_")) w.events.push({kind:"jam", jam:String(ne)});
          });
        }
        const map = new Map();
        (obj.objdata.Zombies || []).forEach(ze => {
          const zm = String(ze.Type || "").match(/RTID\(([^@]+)@/);
          if(!zm) return;
          const row = ze.Row ? parseInt(ze.Row, 10) || 0 : 0;
          const key = zm[1] + "#" + row;
          if(map.has(key)) map.get(key).count++;
          else { const item = {type: zm[1], count: 1, row}; map.set(key, item); w.zombies.push(item); }
        });
      } else if(obj.objclass === "StormZombieSpawnerProps"){
        const firstZ = (obj.objdata.Zombies && obj.objdata.Zombies[0]) ? String(obj.objdata.Zombies[0].Type||"") : "";
        const zm = firstZ.match(/RTID\(([^@]+)@/);
        w.events.push({kind:"sandstorm", zombie: zm?zm[1]:"mummy_armor1", count:(obj.objdata.Zombies||[]).length||3, colStart:obj.objdata.ColumnStart||4, colEnd:obj.objdata.ColumnEnd||8});
      } else if(obj.objclass === "RaidingPartyZombieSpawnerProps"){
        w.events.push({kind:"raiding", count: obj.objdata.SwashbucklerCount||5});
      } else if(obj.objclass === "SpiderRainZombieSpawnerProps"){
        w.events.push({kind:"botrain", count: obj.objdata.SpiderCount||4});
      } else if(obj.objclass === "ParachuteRainZombieSpawnerProps"){
        w.events.push({kind:"parachute", count: obj.objdata.SpiderCount||4});
      } else if(obj.objclass === "SpawnModernPortalsWaveActionProps"){
        w.events.push({kind:"portal", portal:obj.objdata.PortalType||"egypt", col:(obj.objdata.PortalColumn!=null?Number(obj.objdata.PortalColumn):5)+1, row:(obj.objdata.PortalRow!=null?Number(obj.objdata.PortalRow):2)+1});
      } else if(obj.objclass === "DinoWaveActionProps"){
        w.events.push({kind:"dino", dino:obj.objdata.DinoType||"raptor", row:(obj.objdata.DinoRow||0)+1});
      } else if(obj.objclass === "TidalChangeWaveActionProps"){
        w.events.push({kind:"tide", col:(obj.objdata.TidalChange&&obj.objdata.TidalChange.ChangeAmount)||5});
      }
    });
    return w;
  });
  if(state.waves.length === 0) state.waves.push(makeEmptyWave());
  state.selectedWave = 0;

  /* Parse Phase 2 9x5 tile modules back onto the visual board */
  state.tiles = makeEmptyTiles();
  state.piratePlanks = [true, true, true, true, true];
  doc.objects.forEach(o => {
    if(!o || !o.objdata) return;
    if(o.objclass === "InitialGridItemProperties" && Array.isArray(o.objdata.InitialGridItemPlacements)){
      o.objdata.InitialGridItemPlacements.forEach(p => {
        const x = Number(p.GridX), y = Number(p.GridY);
        if(x>=0 && x<9 && y>=0 && y<5 && p.TypeName) state.tiles[y][x].gridItem = String(p.TypeName);
      });
    } else if(o.objclass === "PowerTileProperties" && Array.isArray(o.objdata.LinkedTiles)){
      o.objdata.LinkedTiles.forEach(t => {
        if(!t || !t.Location) return;
        const x = Number(t.Location.mX), y = Number(t.Location.mY);
        if(x>=0 && x<9 && y>=0 && y<5 && t.Group) state.tiles[y][x].power = String(t.Group);
      });
    } else if(o.objclass === "InitialPlantProperties" && Array.isArray(o.objdata.InitialPlantPlacements)){
      o.objdata.InitialPlantPlacements.forEach(p => {
        const x = Number(p.GridX), y = Number(p.GridY);
        if(x>=0 && x<9 && y>=0 && y<5 && p.TypeName){
          state.tiles[y][x].plant = String(p.TypeName);
          state.tiles[y][x].frozen = (p.Condition === "icecubed");
        }
      });
    } else if(o.objclass === "RailcartProperties" && Array.isArray(o.objdata.Rails)){
      o.objdata.Rails.forEach(r => {
        const x = Number(r.Column), y0 = clamp(Number(r.RowStart),0,4), y1 = clamp(Number(r.RowEnd),0,4);
        if(x>=0 && x<9) for(let y=y0;y<=y1;y++) state.tiles[y][x].rail = true;
      });
    } else if(o.objclass === "PiratePlankProperties" && Array.isArray(o.objdata.PlankRows)){
      state.piratePlanks = [false, false, false, false, false];
      o.objdata.PlankRows.forEach(r => { const ri = Number(r); if(ri>=0 && ri<5) state.piratePlanks[ri] = true; });
    }
  });

  /* Parse Phase 3 Modifiers & Challenges back into state.mods */
  state.mods = makeDefaultMods();
  doc.objects.forEach(o => {
    if(!o || !o.objdata) return;
    const d = o.objdata;
    if(o.objclass === "ZombiePotionModuleProperties"){
      state.mods.potions = true;
      if(d.InitialPotionCount != null) state.mods.potInit = Number(d.InitialPotionCount);
      if(d.MaxPotionCount != null) state.mods.potMax = Number(d.MaxPotionCount);
      if(d.PotionSpawnTimer){
        if(d.PotionSpawnTimer.Min != null) state.mods.potMinT = Number(d.PotionSpawnTimer.Min);
        if(d.PotionSpawnTimer.Max != null) state.mods.potMaxT = Number(d.PotionSpawnTimer.Max);
      }
    } else if(o.objclass === "SunBombChallengeProperties"){
      state.mods.sunBomb = true;
    } else if(o.objclass === "StarChallengeZombieDistanceProps"){
      state.mods.flower = true;
      if(d.TargetDistance != null) state.mods.flowerCol = Math.round(Number(d.TargetDistance));
    } else if(o.objclass === "StarChallengePlantsLostProps"){
      state.mods.plantsLost = true;
      if(d.MaximumPlantsLost != null) state.mods.plantsLostMax = Number(d.MaximumPlantsLost);
    } else if(o.objclass === "StarChallengeSimultaneousPlantsProps"){
      state.mods.simulPlants = true;
      if(d.MaximumPlants != null) state.mods.simulPlantsMax = Number(d.MaximumPlants);
    } else if(o.objclass === "StarChallengeSunProducedProps"){
      state.mods.sunProd = true;
      if(d.TargetSun != null) state.mods.sunProdAmt = Number(d.TargetSun);
    } else if(o.objclass === "StarChallengeSunUsedProps"){
      state.mods.sunUsed = true;
      if(d.MaximumSun != null) state.mods.sunUsedAmt = Number(d.MaximumSun);
    } else if(o.objclass === "StarChallengeSpendSunHoldoutProps"){
      state.mods.holdout = true;
      if(d.HoldoutSeconds != null) state.mods.holdoutSec = Number(d.HoldoutSeconds);
    } else if(o.objclass === "StarChallengeSaveMowersProps"){
      state.mods.saveMowers = true;
    } else if(o.objclass === "SeedBankProperties"){
      if(Array.isArray(d.PlantBlackList)) state.mods.bannedPlants = d.PlantBlackList.map(String);
      if(Array.isArray(d.PresetPlantList)){
        state.mods.presetPlants = d.PresetPlantList.map(x => (typeof x === "string") ? x : String(x.PlantType||"")).filter(Boolean).slice(0, 8);
      }
      state.mods.presetOnly = (d.SelectionMethod === "preset");
    } else if(o.objclass === "ConveyorSeedBankProperties"){
      if(Array.isArray(d.InitialPlantList)){
        state.mods.conveyorPlants = d.InitialPlantList.map(p => ({ type: String(p.PlantType||"peashooter"), weight: Number(p.Weight||80) }));
      }
      if(Array.isArray(d.SpeedConditions) && d.SpeedConditions[0] && d.SpeedConditions[0].Speed != null){
        state.mods.conveyorSpeed = Number(d.SpeedConditions[0].Speed);
      }
    }
  });

  syncInputsFromState();
  syncModsToUI();
  renderAll();
  renderBoard();
}

function syncInputsFromState(){
  document.getElementById("inName").value = state.name;
  document.getElementById("inDesc").value = state.description || "";
  document.getElementById("inStage").value = state.stage;
  document.getElementById("inMode").value = state.mode;
  document.getElementById("inSun").value = state.sun;
  document.getElementById("inPF").value = state.plantfood;
  document.getElementById("inMowers").checked = state.mowers;
  document.getElementById("inFlags").value = state.flags;
  document.getElementById("inWpf").value = state.wavesPerFlag;
}

function renderStages(){
  const sel = document.getElementById("inStage");
  const prev = state.stage;
  sel.innerHTML = "";
  STAGES.forEach(s => {
    if(s.v661 && serverStatus.version !== "6.6.1") return;
    const opt = document.createElement("option");
    opt.value = s.id;
    opt.textContent = s.name;
    sel.appendChild(opt);
  });
  sel.value = prev;
}

function renderWaveList(){
  const box = document.getElementById("waveList");
  document.getElementById("waveCountLbl").textContent = state.waves.length;
  const flagCount = Math.floor(state.waves.length / Math.max(1, state.wavesPerFlag));
  document.getElementById("flagSummary").innerHTML =
    `Total: <strong>${state.waves.length} oleadas</strong> · <strong>${flagCount} bandera(s)</strong><br>` +
    `Cada <strong>${state.wavesPerFlag}</strong> oleadas aparece una gran oleada con bandera.`;

  box.innerHTML = "";
  state.waves.forEach((w, idx) => {
    const num = idx + 1;
    const isFlag = (num % state.wavesPerFlag) === 0;
    const flagNum = Math.floor(num / state.wavesPerFlag);
    const totalZ = w.zombies.reduce((a, b) => a + b.count, 0);
    const div = document.createElement("div");
    div.className = "wave-card" + (idx === state.selectedWave ? " selected" : "") + (isFlag ? " flag" : "");
    div.onclick = () => { state.selectedWave = idx; renderAll(); };
    div.innerHTML = `
      <div>
        <div class="wave-title">
          <span>Oleada ${num}</span>
          ${isFlag ? `<span class="flag-tag">🚩 Bandera ${flagNum}</span>` : ""}
          ${w.events.length ? `<span class="ev-tag">${w.events.length} ev</span>` : ""}
        </div>
        <div class="wave-meta">${totalZ} zombi(s)${w.plantfood ? ` · +${w.plantfood} 🍃` : ""}</div>
      </div>
      <div style="font-size:12px;color:var(--md-on-surf-v)">›</div>`;
    box.appendChild(div);
  });
}

function renderInspector(){
  const idx = state.selectedWave;
  const w = state.waves[idx];
  if(!w) return;
  const num = idx + 1;
  const isFlag = (num % state.wavesPerFlag) === 0;
  document.getElementById("inspectorTitle").textContent =
    isFlag ? `Oleada ${num} — 🚩 Bandera ${Math.floor(num / state.wavesPerFlag)}` : `Oleada ${num}`;
  document.getElementById("inWavePF").value = w.plantfood || 0;

  const zbox = document.getElementById("waveZombies");
  if(w.zombies.length === 0){
    zbox.innerHTML = `<div style="color:var(--md-on-surf-v);font-size:12px;padding:8px 0">Sin zombis todavía. Haz clic en cualquier zombi del catálogo de abajo para añadirlo.</div>`;
  } else {
    zbox.innerHTML = "";
    w.zombies.forEach((z, zi) => {
      const info = ZMAP[z.type] || {n: z.type};
      const row = document.createElement("div");
      row.className = "z-entry";
      row.innerHTML = `
        <div><div class="zname">${info.n}</div><div class="zid">${z.type}</div></div>
        <select class="lane-sel" onchange="setZombieRow(${zi}, this.value)">
          <option value="0" ${z.row===0?"selected":""}>Fila aleatoria</option>
          <option value="1" ${z.row===1?"selected":""}>Fila 1 (arriba)</option>
          <option value="2" ${z.row===2?"selected":""}>Fila 2</option>
          <option value="3" ${z.row===3?"selected":""}>Fila 3 (centro)</option>
          <option value="4" ${z.row===4?"selected":""}>Fila 4</option>
          <option value="5" ${z.row===5?"selected":""}>Fila 5 (abajo)</option>
        </select>
        <div class="qty-box">
          <button onclick="stepZombieCount(${zi}, -1)">-</button>
          <span>${z.count}</span>
          <button onclick="stepZombieCount(${zi}, 1)">+</button>
        </div>
        <button class="btn btn-sm btn-red" onclick="stepZombieCount(${zi}, -999)">×</button>`;
      zbox.appendChild(row);
    });
  }

  const ebox = document.getElementById("waveEvents");
  if(w.events.length === 0){
    ebox.innerHTML = `<div style="color:var(--md-on-surf-v);font-size:12px;padding:4px 0">Sin eventos especiales en esta oleada.</div>`;
  } else {
    ebox.innerHTML = "";
    w.events.forEach((ev, ei) => {
      const card = document.createElement("div");
      card.className = "event-card";
      let body = "";
      if(ev.kind === "sandstorm"){
        body = `<strong>🌪️ Tormenta de arena</strong>
          <div class="event-controls">
            Zombi: <select onchange="state.waves[${idx}].events[${ei}].zombie=this.value">
              ${ZOMBIES.map(z=>`<option value="${z.id}" ${z.id===ev.zombie?"selected":""}>${z.n}</option>`).join("")}
            </select>
            Cant: <input type="number" min="1" max="15" value="${ev.count}" style="width:52px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)">
          </div>`;
      } else if(ev.kind === "raiding"){
        body = `<strong>🏴‍☠️ Incursión pirata</strong>
          <div class="event-controls">Espadachines: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "botrain"){
        body = `<strong>🤖 Lluvia de bots</strong>
          <div class="event-controls">Cantidad: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "parachute"){
        body = `<strong>🪂 Paracaidistas</strong>
          <div class="event-controls">Cantidad: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "portal"){
        const pts = [
          {id:"egypt",    n:"Antiguo Egipto"},
          {id:"future",   n:"Futuro Lejano"},
          {id:"dark",     n:"Edad Oscura"},
          {id:"beach",    n:"Playa Gran Ola"},
          {id:"iceage",   n:"Cuevas Congeladas"},
          {id:"eighties", n:"Vueltacasete Neón"}
        ];
        body = `<strong>🌀 Portal temporal</strong>
          <div class="event-controls">
            Tipo: <select onchange="state.waves[${idx}].events[${ei}].portal=this.value">
              ${pts.map(p=>`<option value="${p.id}" ${p.id===ev.portal?"selected":""}>${p.n}</option>`).join("")}
            </select>
            Col: <input type="number" min="1" max="9" value="${ev.col}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].col=parseInt(this.value||6,10)">
            Fila: <input type="number" min="1" max="5" value="${ev.row}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].row=parseInt(this.value||3,10)">
          </div>`;
      } else if(ev.kind === "dino"){
        const ds = ["raptor","stego","ptero","tyranno","ankylo"];
        body = `<strong>🦖 Dinosaurio</strong>
          <div class="event-controls">
            Tipo: <select onchange="state.waves[${idx}].events[${ei}].dino=this.value">
              ${ds.map(d=>`<option value="${d}" ${d===ev.dino?"selected":""}>${d}</option>`).join("")}
            </select>
            Fila: <input type="number" min="1" max="5" value="${ev.row}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].row=parseInt(this.value||3,10)">
          </div>`;
      } else if(ev.kind === "tide"){
        body = `<strong>🌊 Cambio de marea</strong>
          <div class="event-controls">Columna agua (0–9): <input type="number" min="0" max="9" value="${ev.col}" style="width:52px" onchange="state.waves[${idx}].events[${ei}].col=parseInt(this.value||5,10)"></div>`;
      } else if(ev.kind === "jam"){
        const jams = [
          {id:"jam_punk",   n:"Punk"},
          {id:"jam_pop",    n:"Pop"},
          {id:"jam_rap",    n:"Rap"},
          {id:"jam_8bit",   n:"8-Bit"},
          {id:"jam_metal",  n:"Metal"},
          {id:"jam_ballad", n:"Balada"}
        ];
        body = `<strong>🎸 Cambiar música (Neón)</strong>
          <div class="event-controls">
            Pista: <select onchange="state.waves[${idx}].events[${ei}].jam=this.value">
              ${jams.map(j=>`<option value="${j.id}" ${j.id===ev.jam?"selected":""}>${j.n}</option>`).join("")}
            </select>
          </div>`;
      }
      card.innerHTML = body + `<button class="btn btn-sm btn-red" onclick="removeWaveEvent(${ei})">×</button>`;
      ebox.appendChild(card);
    });
  }
}

function renderCatalog(){
  const q = (document.getElementById("zSearch").value || "").toLowerCase().trim();
  const wf = document.getElementById("zWorldFilter").value;
  const grid = document.getElementById("zombieCatalog");
  grid.innerHTML = "";
  ZOMBIES.forEach(z => {
    if(wf !== "all" && z.w !== wf) return;
    if(q && !z.n.toLowerCase().includes(q) && !z.id.toLowerCase().includes(q)) return;
    const btn = document.createElement("button");
    btn.className = "cat-item";
    btn.onclick = () => addZombieToWave(z.id);
    btn.innerHTML = `<div><div class="cn">${z.n}</div><div class="cw">${z.id}</div></div><span class="plus">+</span>`;
    grid.appendChild(btn);
  });
}

function renderAll(){
  renderWaveList();
  renderInspector();
}

function showToast(msg, isErr){
  const t = document.getElementById("toast");
  t.textContent = msg;
  t.className = "toast show" + (isErr ? " err" : "");
  clearTimeout(window._toastTimer);
  window._toastTimer = setTimeout(() => t.className = "toast", 3200);
}

async function pollStatus(){
  try{
    const r = await fetch("/api/status");
    const d = await r.json();
    const prevVer = serverStatus.version;
    serverStatus = d;
    if(prevVer !== d.version) renderStages();
    const dot = document.getElementById("connDot");
    const txt = document.getElementById("connText");
    if(d.onWorldMap){
      dot.className = "dot ok";
      txt.textContent = `PvZ2 ${d.version} · En el mapa (listo para probar)`;
    } else if(d.inLevel){
      dot.className = "dot warn";
      txt.textContent = `PvZ2 ${d.version} · En partida (sal al mapa para probar)`;
    } else {
      dot.className = "dot warn";
      txt.textContent = `PvZ2 ${d.version} · Abre el mapa de mundos`;
    }
  }catch(e){
    document.getElementById("connDot").className = "dot";
    document.getElementById("connText").textContent = "Desconectado de PvZ2";
  }
}

async function playInPvz2(){
  const json = JSON.stringify(buildLevelJson(), null, 2);
  try{
    const r = await fetch("/api/play", {
      method: "POST",
      headers: {"Content-Type":"application/json"},
      body: json
    });
    const d = await r.json();
    if(d.ok) showToast(`¡Nivel lanzado en PvZ2! (${d.rtonBytes} bytes RTON)`);
    else showToast(d.error || "No se pudo lanzar el nivel", true);
  }catch(e){
    showToast("No se pudo conectar con PvZ2", true);
  }
}

async function saveLevel(){
  const def = (state.name || "mi_nivel").replace(/[^a-zA-Z0-9_\- ]/g, "").trim() || "mi_nivel";
  const name = prompt("Nombre del archivo .json (se guarda en userdata/sandbox/):", def);
  if(!name) return;
  const json = JSON.stringify(buildLevelJson(), null, 2);
  try{
    const r = await fetch("/api/save?name=" + encodeURIComponent(name), {
      method: "POST",
      headers: {"Content-Type":"application/json"},
      body: json
    });
    const d = await r.json();
    if(d.ok){
      showToast("Guardado como " + d.filename);
      pollStatus();
    } else showToast(d.error || "Error al guardar", true);
  }catch(e){ showToast("Error de conexión al guardar", true); }
}

function openJsonModal(){
  document.getElementById("jsonArea").value = JSON.stringify(buildLevelJson(), null, 2);
  document.getElementById("jsonModal").classList.add("open");
}

function copyJson(){
  navigator.clipboard.writeText(document.getElementById("jsonArea").value);
  showToast("JSON copiado al portapapeles");
}

function applyRawJson(){
  try{
    const doc = JSON.parse(document.getElementById("jsonArea").value);
    loadFromLevelJson(doc);
    closeModal("jsonModal");
    showToast("Nivel importado al editor");
  }catch(e){ showToast("JSON inválido: " + e.message, true); }
}

async function openLoadModal(){
  await pollStatus();
  const list = document.getElementById("savedList");
  const files = serverStatus.savedLevels || [];
  if(files.length === 0){
    list.innerHTML = `<div style="color:var(--md-on-surf-v);padding:12px 0">No hay niveles guardados en <code>userdata/sandbox/</code> todavía. Usa "Guardar .json" o abre un archivo de tu PC arriba.</div>`;
  } else {
    list.innerHTML = "";
    files.forEach(fn => {
      const row = document.createElement("div");
      row.className = "saved-item";
      row.innerHTML = `<strong>${fn}</strong><button class="btn btn-sm btn-green" onclick="loadSaved('${fn.replace(/'/g,"\\'")}')">Cargar</button>`;
      list.appendChild(row);
    });
  }
  document.getElementById("loadModal").classList.add("open");
}

async function loadSaved(fn){
  try{
    const r = await fetch("/api/load?name=" + encodeURIComponent(fn));
    const doc = await r.json();
    loadFromLevelJson(doc);
    closeModal("loadModal");
    showToast("Cargado: " + fn);
  }catch(e){ showToast("Error al cargar " + fn, true); }
}

function importLocalFile(input){
  const f = input.files && input.files[0];
  if(!f) return;
  const rd = new FileReader();
  rd.onload = () => {
    try{
      loadFromLevelJson(JSON.parse(rd.result));
      closeModal("loadModal");
      showToast("Importado: " + f.name);
    }catch(e){ showToast("JSON inválido: " + e.message, true); }
  };
  rd.readAsText(f);
  input.value = "";
}

function closeModal(id){ document.getElementById(id).classList.remove("open"); }

function toggleTheme(){
  const root = document.documentElement;
  const light = root.getAttribute("data-theme") === "light";
  root.setAttribute("data-theme", light ? "dark" : "light");
  document.getElementById("btnTheme").textContent = light ? "☀️" : "🌙";
  try{ localStorage.setItem("pvz2_sb_theme", light ? "dark" : "light"); }catch(e){}
}
try{
  if(localStorage.getItem("pvz2_sb_theme") === "light"){
    document.documentElement.setAttribute("data-theme", "light");
    document.getElementById("btnTheme").textContent = "🌙";
  }
}catch(e){}

/* Background music player (Patrice Scott Jr. lo-fi track, with user mute/volume memory) */
const bgmEl = document.getElementById("bgmAudio");
let bgmMuted = false;
try{
  const savedVol = parseFloat(localStorage.getItem("pvz2_sb_vol_v2"));
  if(!isNaN(savedVol)){
    bgmEl.volume = clamp(savedVol, 0, 1);
    document.getElementById("bgmVol").value = bgmEl.volume;
  } else {
    bgmEl.volume = 0.18;
    document.getElementById("bgmVol").value = 0.18;
  }
  bgmMuted = localStorage.getItem("pvz2_sb_muted") === "1";
}catch(e){ bgmEl.volume = 0.18; }

function syncBgmBtn(){
  document.getElementById("bgmBtn").textContent = bgmEl.paused ? "▶" : "⏸";
}
function toggleBgm(){
  if(bgmEl.paused){
    bgmMuted = false;
    try{ localStorage.setItem("pvz2_sb_muted", "0"); }catch(e){}
    bgmEl.play().then(syncBgmBtn).catch(()=>{});
  } else {
    bgmMuted = true;
    try{ localStorage.setItem("pvz2_sb_muted", "1"); }catch(e){}
    bgmEl.pause();
    syncBgmBtn();
  }
}
function setBgmVol(v){
  bgmEl.volume = clamp(parseFloat(v)||0, 0, 1);
  try{ localStorage.setItem("pvz2_sb_vol_v2", String(bgmEl.volume)); }catch(e){}
}
bgmEl.addEventListener("play", syncBgmBtn);
bgmEl.addEventListener("pause", syncBgmBtn);
function tryAutoplay(){
  if(bgmMuted || !bgmEl.paused) return;
  bgmEl.play().then(syncBgmBtn).catch(() => {
    const startOnce = () => {
      if(!bgmMuted && bgmEl.paused) bgmEl.play().then(syncBgmBtn).catch(()=>{});
      window.removeEventListener("pointerdown", startOnce);
      window.removeEventListener("keydown", startOnce);
      window.removeEventListener("click", startOnce);
    };
    window.addEventListener("pointerdown", startOnce, {once:true});
    window.addEventListener("keydown", startOnce, {once:true});
    window.addEventListener("click", startOnce, {once:true});
  });
}
bgmEl.addEventListener("canplay", tryAutoplay, {once:true});
tryAutoplay();

renderStages();
initPlantBrush();
initDefaultWaves();
syncInputsFromState();
syncModsToUI();
renderCatalog();
renderAll();
renderBoard();
pollStatus();
setInterval(pollStatus, 2500);
</script>
</body>
</html>
)SBHTML";

}  // namespace pvz2native
