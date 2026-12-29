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
/* Material 3 colour roles, generated from a lawn-green seed (dark scheme first). */
:root{
  /* Material 3 roles from a dusk-violet seed, peach tertiary: quiet and warm, like the lo-fi track. */
  --md-bg:#141218;
  --md-surf:#141218;
  --md-surf-low:#1d1a22;
  --md-surf-mid:#221f27;
  --md-surf-high:#2c2932;
  --md-surf-highest:#37343d;
  --md-primary:#d0bcff;
  --md-on-primary:#381e72;
  --md-primary-c:#4f378b;
  --md-on-primary-c:#eaddff;
  --md-sec-c:#4a4458;
  --md-on-sec-c:#e8def8;
  --md-tert:#ffb59a;
  --md-tert-c:#6b3a26;
  --md-on-tert-c:#ffdbcd;
  --md-err:#ffb4ab;
  --md-err-c:#8c1d18;
  --md-on-err-c:#ffdad6;
  --md-on-surf:#e8e0ea;
  --md-on-surf-v:#cbc3d0;
  --md-outline:#948f99;
  --md-outline-v:#49454f;
  --md-inv-surf:#e8e0ea;
  --md-inv-on-surf:#322f35;
  --md-scrim:rgba(8,6,12,.55);
  --md-elev-1:0 1px 2px rgba(0,0,0,.3),0 1px 3px 1px rgba(0,0,0,.15);
  --md-elev-3:0 1px 3px rgba(0,0,0,.3),0 4px 8px 3px rgba(0,0,0,.15);
  --st-hover:.08;--st-press:.12;
  --dusk:radial-gradient(1200px 420px at 85% -120px,rgba(255,181,154,.10),transparent 70%),
         radial-gradient(900px 380px at 10% -140px,rgba(208,188,255,.10),transparent 70%);
  color-scheme:dark;
}
[data-theme="light"]{
  --md-bg:#fdf8fd;
  --md-surf:#fdf8fd;
  --md-surf-low:#f8f1f8;
  --md-surf-mid:#f3ecf3;
  --md-surf-high:#ede6ee;
  --md-surf-highest:#e7e0e8;
  --md-primary:#65558f;
  --md-on-primary:#ffffff;
  --md-primary-c:#e9ddff;
  --md-on-primary-c:#22005d;
  --md-sec-c:#e8def8;
  --md-on-sec-c:#1d192b;
  --md-tert:#8c4a32;
  --md-tert-c:#ffdbcd;
  --md-on-tert-c:#360f00;
  --md-err:#b3261e;
  --md-err-c:#f9dedc;
  --md-on-err-c:#410e0b;
  --md-on-surf:#1d1b20;
  --md-on-surf-v:#49454f;
  --md-outline:#79747e;
  --md-outline-v:#cac4d0;
  --md-inv-surf:#322f35;
  --md-inv-on-surf:#f5eff7;
  --md-elev-1:0 1px 2px rgba(0,0,0,.16),0 1px 3px 1px rgba(0,0,0,.08);
  --md-elev-3:0 1px 3px rgba(0,0,0,.16),0 4px 8px 3px rgba(0,0,0,.08);
  --dusk:radial-gradient(1200px 420px at 85% -120px,rgba(255,181,154,.22),transparent 70%),
         radial-gradient(900px 380px at 10% -140px,rgba(208,188,255,.25),transparent 70%);
  color-scheme:light;
}
*{box-sizing:border-box}
html,body{
  margin:0;height:100%;background:var(--dusk),var(--md-bg);color:var(--md-on-surf);
  font-family:Roboto,"Segoe UI",system-ui,-apple-system,sans-serif;
  font-size:14px;line-height:20px;letter-spacing:.25px;-webkit-font-smoothing:antialiased;overflow:hidden;
}
button,input,select,textarea{font:inherit;color:inherit;letter-spacing:inherit}
:focus-visible{outline:2px solid var(--md-primary);outline-offset:2px}
::-webkit-scrollbar{width:10px;height:10px}
::-webkit-scrollbar-track{background:transparent}
::-webkit-scrollbar-thumb{background:var(--md-outline-v);border-radius:5px;border:2px solid transparent;background-clip:padding-box}
.ic{width:20px;height:20px;flex-shrink:0;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.btn-sm .ic{width:18px;height:18px}

.app{display:flex;flex-direction:column;height:100vh;position:relative}
body::after{content:"";position:fixed;inset:0;pointer-events:none;z-index:60;opacity:.05;mix-blend-mode:overlay;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='160' height='160'%3E%3Cfilter id='n'%3E%3CfeTurbulence type='fractalNoise' baseFrequency='.85' numOctaves='2' stitchTiles='stitch'/%3E%3C/filter%3E%3Crect width='100%25' height='100%25' filter='url(%23n)'/%3E%3C/svg%3E")}

/* Top app bar */
.topbar{
  display:flex;align-items:center;gap:8px;min-height:64px;padding:8px 16px;
  background:transparent;flex-shrink:0;flex-wrap:wrap;
}
.brand{display:flex;align-items:center;gap:12px;margin-right:auto;min-width:0}
.brand-icon{width:40px;height:40px;border-radius:12px;overflow:hidden;flex-shrink:0;background:var(--md-surf-high)}
.brand-icon img{width:100%;height:100%;object-fit:cover;display:block}
.brand h1{margin:0;font-size:22px;line-height:28px;font-weight:400;letter-spacing:0;color:var(--md-on-surf);white-space:nowrap}
.pill{
  display:inline-flex;align-items:center;gap:8px;height:32px;padding:0 12px;border-radius:8px;
  border:1px solid var(--md-outline-v);font-size:13px;font-weight:500;letter-spacing:.1px;color:var(--md-on-surf-v);
}
.dot{width:8px;height:8px;border-radius:50%;background:var(--md-err)}
.dot.ok{background:var(--md-primary)}
.dot.warn{background:#e2c35c}

/* Buttons: filled tonal by default, filled primary for the main action, text-style icon buttons */
.btn{
  position:relative;overflow:hidden;border:none;border-radius:20px;height:40px;padding:0 24px 0 16px;
  font-size:14px;font-weight:500;letter-spacing:.1px;cursor:pointer;
  display:inline-flex;align-items:center;justify-content:center;gap:8px;white-space:nowrap;
  background:var(--md-sec-c);color:var(--md-on-sec-c);
}
.btn::after{content:"";position:absolute;inset:0;background:currentColor;opacity:0;transition:opacity .15s}
.btn:hover::after{opacity:var(--st-hover)}
.btn:active::after{opacity:var(--st-press)}
.btn-icon{width:40px;padding:0;background:transparent;color:var(--md-on-surf-v)}
.btn-play{background:var(--md-tert);color:#3c1400;padding:0 24px 0 16px}
[data-theme="light"] .btn-play{color:#ffffff}
.btn-play:hover{box-shadow:var(--md-elev-1)}
.btn-green{background:var(--md-primary-c);color:var(--md-on-primary-c)}
.btn-red{background:transparent;color:var(--md-err);box-shadow:inset 0 0 0 1px var(--md-outline-v)}
.btn-sm{height:32px;padding:0 12px;font-size:13px;border-radius:16px;gap:6px}
.btn-sm.btn-red,.btn-sm.btn-green{padding:0 12px}
.btn-ic{width:32px;padding:0!important;gap:0}
.btn-ic .ic{display:block;margin:0}
.btn-quiet{background:transparent;color:var(--md-on-surf-v)}
.btn-quiet:hover{color:var(--md-err)}

/* Music player: small and quiet */
.bgm-pill{display:inline-flex;align-items:center;gap:8px;height:40px;padding:0 12px 0 4px;color:var(--md-on-surf-v);font-size:12px}
.bgm-btn{
  width:32px;height:32px;border-radius:16px;border:1px solid var(--md-outline-v);cursor:pointer;
  background:transparent;color:var(--md-on-surf-v);display:grid;place-items:center;font-size:11px;
}
.bgm-btn:hover{background:var(--md-surf-high)}
.bgm-vol{width:72px;accent-color:var(--md-primary);cursor:pointer}
.bgm-credit{color:var(--md-on-surf-v);text-decoration:none;white-space:nowrap}
.bgm-credit:hover{text-decoration:underline}

/* Primary tabs */
.tabs{display:flex;gap:0;padding:0 16px;background:transparent;border-bottom:1px solid var(--md-outline-v);flex-shrink:0}
.tab{
  position:relative;height:48px;padding:0 20px;display:inline-flex;align-items:center;gap:6px;cursor:pointer;
  color:var(--md-on-surf-v);font-weight:500;font-size:14px;letter-spacing:.1px;user-select:none;
}
.tab:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}
.tab.active{color:var(--md-primary)}
.tab.active::after{content:"";position:absolute;left:16px;right:16px;bottom:0;height:3px;border-radius:3px 3px 0 0;background:var(--md-primary)}
.tab.soon{opacity:.38;cursor:default}
.tab .badge{font-size:11px;font-weight:500;padding:0 6px;border-radius:8px;background:var(--md-surf-highest)}

/* Workspace panes (filled cards) */
.workspace{display:grid;grid-template-columns:296px 312px 1fr;gap:12px;padding:12px 16px 16px;flex:1;min-height:0}
.col{background:color-mix(in srgb,var(--md-surf-low) 92%,transparent);border-radius:12px;display:flex;flex-direction:column;min-height:0;overflow:hidden}
.col-head{
  min-height:56px;padding:8px 12px 8px 16px;display:flex;align-items:center;justify-content:space-between;gap:8px;flex-shrink:0;
}
.col-head h2{margin:0;font-size:16px;line-height:24px;font-weight:500;letter-spacing:.15px;color:var(--md-on-surf)}
.col-body{padding:4px 16px 16px;overflow-y:auto;flex:1;min-height:0}

/* Outlined text fields, label above */
.field{margin-bottom:16px}
.field label{display:block;font-size:12px;line-height:16px;font-weight:500;letter-spacing:.4px;color:var(--md-on-surf-v);margin:0 0 4px 4px}
.field input[type="text"],.field input[type="number"],.field select,
.cat-bar input,.cat-bar select,.lane-sel,.event-controls select,.event-controls input,.mod-params input,.mod-params select,
#presetSearch,#banSearch,#newEventType,#inWavePF{
  height:40px;background:transparent;border:1px solid var(--md-outline);border-radius:4px;padding:0 12px;
  color:var(--md-on-surf);transition:border-color .15s,box-shadow .15s;
}
.field input[type="text"],.field input[type="number"],.field select{width:100%;height:48px;padding:0 14px}
.field input:hover,.field select:hover,.cat-bar input:hover,.mod-params input:hover{border-color:var(--md-on-surf)}
.field input:focus,.field select:focus,.cat-bar input:focus,.cat-bar select:focus,.lane-sel:focus,
.event-controls select:focus,.event-controls input:focus,.mod-params input:focus,.mod-params select:focus,
#presetSearch:focus,#banSearch:focus,#newEventType:focus,#inWavePF:focus{
  outline:none;border-color:var(--md-primary);box-shadow:inset 0 0 0 1px var(--md-primary);
}
/* The browser's own arrow is glued to the edge: draw ours, inset like the text on the other side. */
select{
  appearance:none;-webkit-appearance:none;text-overflow:ellipsis;cursor:pointer;
  background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23cbc3d0' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M7 10l5 5 5-5'/%3E%3C/svg%3E")!important;
  background-repeat:no-repeat!important;background-position:right 10px center!important;background-size:18px 18px!important;
  padding-right:36px!important;
}
[data-theme="light"] select{
  background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%2349454f' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M7 10l5 5 5-5'/%3E%3C/svg%3E")!important;
}
select option{background:var(--md-surf-high);color:var(--md-on-surf)}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:12px}

/* Suggestion chips */
.chips{display:flex;flex-wrap:wrap;gap:8px;margin-top:8px}
.chip{
  height:32px;padding:0 12px;display:inline-flex;align-items:center;border-radius:8px;cursor:pointer;
  border:1px solid var(--md-outline-v);font-size:13px;font-weight:500;letter-spacing:.1px;color:var(--md-on-surf-v);
}
.chip:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}

/* Switch (52 x 32) */
.toggle-row{display:flex;align-items:center;justify-content:space-between;gap:12px;min-height:48px;padding:0 4px;margin-bottom:8px}
.m3-switch{position:relative;display:inline-block;width:52px;height:32px;flex-shrink:0}
.m3-switch input{position:absolute;opacity:0;width:0;height:0}
.m3-slider{
  position:absolute;inset:0;cursor:pointer;border-radius:16px;
  background:var(--md-surf-highest);border:2px solid var(--md-outline);transition:background .2s,border-color .2s;
}
.m3-slider::before{
  content:"";position:absolute;width:16px;height:16px;left:6px;top:6px;border-radius:50%;
  background:var(--md-outline);transition:transform .2s,width .2s,height .2s,left .2s,top .2s,background .2s;
}
.m3-switch input:checked + .m3-slider{background:var(--md-primary);border-color:var(--md-primary)}
.m3-switch input:checked + .m3-slider::before{width:24px;height:24px;left:2px;top:2px;transform:translateX(20px);background:var(--md-on-primary)}
.m3-switch input:focus-visible + .m3-slider{outline:2px solid var(--md-primary);outline-offset:2px}

.summary-box{background:var(--md-surf-mid);border-radius:8px;padding:12px 16px;font-size:13px;color:var(--md-on-surf-v);line-height:20px}
.summary-box strong{color:var(--md-on-surf);font-weight:500}

/* Wave list (list items) */
.wave-card{
  position:relative;display:flex;align-items:center;justify-content:space-between;gap:8px;
  min-height:56px;padding:8px 16px;border-radius:12px;margin-bottom:2px;cursor:pointer;
}
.wave-card:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}
.wave-card.selected{background:var(--md-sec-c);color:var(--md-on-sec-c)}
.wave-card.selected .wave-meta{color:var(--md-on-sec-c)}
.wave-title{font-weight:500;font-size:14px;letter-spacing:.1px;display:flex;align-items:center;gap:8px;flex-wrap:wrap}
.wave-meta{font-size:12px;line-height:16px;color:var(--md-on-surf-v);margin-top:2px}
.flag-tag,.ev-tag{font-size:11px;line-height:16px;font-weight:500;padding:0 6px;border-radius:4px}
.flag-tag{background:var(--md-tert-c);color:var(--md-on-tert-c)}
.ev-tag{background:var(--md-sec-c);color:var(--md-on-sec-c)}

/* Wave inspector */
.section-title{
  font-size:14px;line-height:20px;font-weight:500;letter-spacing:.1px;color:var(--md-on-surf);
  margin:24px 0 8px;display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap;
}
.section-title:first-child{margin-top:4px}
.z-entry{
  display:grid;grid-template-columns:1fr auto auto auto;align-items:center;gap:8px;
  padding:8px 8px 8px 16px;border-radius:12px;background:var(--md-surf-mid);margin-bottom:4px;
}
.z-entry .zname{font-weight:500;font-size:14px}
.z-entry .zid{font-size:12px;color:var(--md-on-surf-v)}
.qty-box{display:inline-flex;align-items:center;gap:2px;border:1px solid var(--md-outline-v);border-radius:20px;height:36px;padding:0 2px}
.qty-box button{width:30px;height:30px;border-radius:15px;border:none;background:transparent;cursor:pointer;font-size:16px;color:var(--md-on-surf-v)}
.qty-box button:hover{background:var(--md-surf-highest)}
.qty-box span{min-width:22px;text-align:center;font-weight:500}
.lane-sel{height:36px;padding:0 8px;font-size:13px}

/* Zombie catalogue */
.cat-bar{display:flex;gap:8px;margin-bottom:8px;flex-wrap:wrap}
.cat-bar input{flex:1;min-width:150px}
.catalog-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:4px;max-height:248px;overflow-y:auto}
.cat-item{
  display:flex;align-items:center;justify-content:space-between;gap:8px;min-height:48px;
  padding:6px 8px 6px 12px;border-radius:8px;background:transparent;border:1px solid var(--md-outline-v);
  cursor:pointer;text-align:left;color:var(--md-on-surf);
}
.cat-item:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}
.cat-item .cn{font-size:13px;font-weight:500;line-height:18px}
.cat-item .cw{font-size:11px;line-height:16px;color:var(--md-on-surf-v)}
.cat-item .plus{width:28px;height:28px;border-radius:14px;display:grid;place-items:center;font-size:18px;color:var(--md-primary);flex-shrink:0}

/* Events */
.event-card{
  background:var(--md-surf-mid);border-radius:12px;padding:12px 12px 12px 16px;margin-bottom:4px;
  display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap;
}
.event-card strong{font-weight:500}
.event-controls{display:flex;align-items:center;gap:8px;flex-wrap:wrap;font-size:13px;color:var(--md-on-surf-v)}
.event-controls select,.event-controls input{height:36px;padding:0 8px;font-size:13px}

/* Snackbar */
.toast{
  position:fixed;left:50%;bottom:24px;transform:translate(-50%,12px);max-width:min(560px,calc(100vw - 32px));
  min-height:48px;padding:14px 16px;border-radius:4px;background:var(--md-inv-surf);color:var(--md-inv-on-surf);
  font-size:14px;box-shadow:var(--md-elev-3);opacity:0;pointer-events:none;transition:opacity .15s,transform .15s;z-index:50;
}
.toast.show{opacity:1;transform:translate(-50%,0)}
.toast.err{background:var(--md-err-c);color:var(--md-on-err-c)}

/* Dialogs */
.modal-bg{position:fixed;inset:0;background:var(--md-scrim);display:none;align-items:center;justify-content:center;z-index:40}
.modal-bg.open{display:flex}
.modal{
  width:min(760px,calc(100vw - 48px));max-height:85vh;background:var(--md-surf-high);border-radius:28px;
  box-shadow:var(--md-elev-3);display:flex;flex-direction:column;overflow:hidden;
}
.modal-head{padding:24px 24px 16px;display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap}
.modal-head strong{font-size:24px;line-height:32px;font-weight:400;color:var(--md-on-surf)}
.modal-body{padding:0 24px 24px;overflow:auto;flex:1}
.modal textarea{
  width:100%;height:420px;background:var(--md-surf);color:var(--md-on-surf);resize:vertical;
  border:1px solid var(--md-outline);border-radius:4px;padding:12px;
  font-family:"Cascadia Mono",Consolas,"Roboto Mono",monospace;font-size:12px;line-height:18px;letter-spacing:0;
}
.modal textarea:focus{outline:none;border-color:var(--md-primary);box-shadow:inset 0 0 0 1px var(--md-primary)}
.saved-item{display:flex;align-items:center;justify-content:space-between;gap:8px;min-height:56px;padding:8px 8px 8px 16px;border-radius:12px;background:var(--md-surf-mid);margin-bottom:4px}

/* Lawn tile editor */
.workspace-tiles{display:grid;grid-template-columns:332px 1fr;gap:12px;padding:12px 16px 16px;flex:1;min-height:0}
.workspace-mods{display:grid;grid-template-columns:1fr 1fr;gap:12px;padding:12px 16px 16px;flex:1;min-height:0}
.mod-card{background:var(--md-surf-mid);border-radius:12px;padding:16px;margin-bottom:8px}
.mod-head{display:flex;align-items:center;justify-content:space-between;gap:12px}
.mod-title{font-weight:500;font-size:14px;letter-spacing:.1px;color:var(--md-on-surf)}
.mod-desc{font-size:13px;color:var(--md-on-surf-v);margin-top:2px}
.mod-params{display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-top:12px;font-size:13px;color:var(--md-on-surf-v)}
.mod-params input{width:88px}
.talk-hint{margin:4px 0 12px}
.talk-line .mod-params{margin-top:0}
.talk-line textarea{width:100%;box-sizing:border-box;margin-top:10px;min-height:56px;resize:vertical;font:inherit;font-size:14px;padding:8px 10px;border-radius:8px;border:1px solid var(--md-outline);background:var(--md-surf-low);color:var(--md-on-surf)}
.talk-line .talk-spacer{flex:1}
#presetSearch,#banSearch{border-radius:4px!important;padding:0 12px!important;height:40px}
.ban-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:6px;max-height:292px;overflow-y:auto;margin-top:8px}
.ban-chip{
  display:flex;align-items:center;justify-content:space-between;gap:6px;height:32px;padding:0 10px;
  border-radius:8px;cursor:pointer;font-size:13px;font-weight:500;background:transparent;
  border:1px solid var(--md-outline-v);color:var(--md-on-surf-v);text-align:left;
}
.ban-chip:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}
.ban-chip.banned{background:var(--md-err-c);color:var(--md-on-err-c);border-color:transparent}
.ban-chip.forced{background:var(--md-sec-c);color:var(--md-on-sec-c);border-color:transparent}
.conv-row{display:grid;grid-template-columns:1fr auto auto;align-items:center;gap:8px;min-height:48px;padding:4px 4px 4px 12px;border-radius:8px;border:1px solid var(--md-outline-v);margin-bottom:4px}
.hidden{display:none!important}
.tool-group{margin-bottom:16px}
.tool-group-title{font-size:12px;line-height:16px;font-weight:500;letter-spacing:.5px;color:var(--md-on-surf-v);margin:0 0 8px 4px}
.tool-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:6px}
.tool-btn{
  display:flex;align-items:center;gap:8px;min-height:36px;padding:0 12px;border-radius:8px;cursor:pointer;
  background:transparent;border:1px solid var(--md-outline-v);color:var(--md-on-surf-v);
  font-size:13px;font-weight:500;text-align:left;
}
.tool-btn:hover{background:color-mix(in srgb,var(--md-on-surf) 8%,transparent)}
.tool-btn.active{background:var(--md-sec-c);color:var(--md-on-sec-c);border-color:transparent}
.swatch{width:12px;height:12px;border-radius:3px;flex-shrink:0;background:var(--md-outline)}
.lawn-wrap{display:flex;flex-direction:column;gap:12px;height:100%;min-height:0}
.lawn-board{display:grid;grid-template-columns:28px repeat(9,1fr);gap:4px;user-select:none;align-items:center;max-width:960px;width:100%;margin:auto 0}
.lawn-hdr{text-align:center;font-size:12px;font-weight:500;color:var(--md-on-surf-v)}
.lawn-row-lbl{text-align:center;font-size:12px;font-weight:500;color:var(--md-on-surf-v)}
.tile-cell{
  aspect-ratio:1/1;border-radius:8px;position:relative;cursor:pointer;
  display:flex;flex-direction:column;align-items:center;justify-content:center;gap:4px;
  outline:2px solid transparent;outline-offset:-2px;overflow:hidden;padding:4px;text-align:center;
}
.tile-cell.even{background:#34492e}
.tile-cell.odd{background:#2d4128}
[data-theme="light"] .tile-cell.even{background:#8fbf68}
[data-theme="light"] .tile-cell.odd{background:#82b45c}
.tile-cell:hover{outline-color:var(--md-primary)}
.tile-cell.pt-alpha{box-shadow:inset 0 0 0 3px #6fcf73}
.tile-cell.pt-beta{box-shadow:inset 0 0 0 3px #ef6f6c}
.tile-cell.pt-gamma{box-shadow:inset 0 0 0 3px #6aa9f0}
.tile-cell.pt-delta{box-shadow:inset 0 0 0 3px #e6c35a}
.tile-cell>.tile-icon,.tile-cell>.tile-sub{position:relative;z-index:2}
/* Rail: two lines and thin ties, closed at each end of the stretch. Cart: a plain box on it. */
.rail{
  position:absolute;top:0;bottom:0;left:30%;right:30%;z-index:0;pointer-events:none;
  border:0 solid rgba(255,255,255,.5);border-width:0 2px;
  background:repeating-linear-gradient(180deg,transparent 0 11px,rgba(255,255,255,.22) 11px 13px);
}
.rail.top{top:8px;border-top-width:2px}
.rail.bottom{bottom:8px;border-bottom-width:2px}
.cart{position:absolute;inset:18%;z-index:1;pointer-events:none;border-radius:6px;background:#8a6a4a}
/* Mold colony: a rough patch over the whole tile. */
.mold{position:absolute;inset:7%;z-index:0;pointer-events:none;background:#6f7f5a;border-radius:46% 54% 40% 60%/55% 42% 58% 45%}
.mold::after{content:"";position:absolute;inset:20% 24% 26% 18%;background:#8b9a70;border-radius:58% 42% 55% 45%/45% 60% 40% 55%}
.flowers{
  position:absolute;top:0;bottom:0;right:0;width:10px;z-index:2;pointer-events:none;
  background:radial-gradient(circle at center,#f4a6c6 0 3.5px,transparent 4px) center top/10px 12px repeat-y;
}
.flowers.mid{right:calc(50% - 5px)}
/* Where two rail tiles touch: joins them into one stretch or keeps them as two. */
.rail-joint{
  position:absolute;top:3px;right:3px;z-index:3;width:24px;height:24px;padding:0;border:0;border-radius:50%;cursor:pointer;
  display:grid;place-items:center;background:rgba(20,18,24,.72);color:#fff;opacity:.6;
}
.rail-joint .ic{width:14px;height:14px}
.tile-cell:hover .rail-joint,.rail-joint:focus-visible,.rail-joint.cut{opacity:1}
.rail-joint.cut{background:var(--md-sec-c);color:var(--md-on-sec-c)}
/* With the game's own pictures (served from the player's .obb): the lawn is one picture behind the tiles, which
 * take its proportions, and a piece is drawn on a canvas of one and a half tiles, as the game places it. */
.lawn-board.art{gap:0;isolation:isolate;max-width:min(960px,calc((100vh - 276px)*1.5 + 28px))}
.lawn-board.art.planks{max-width:min(960px,calc((100vh - 356px)*1.5 + 28px))}
.lawn-board.art.rows{max-width:min(960px,calc((100vh - 422px)*1.5 + 28px))}
.lawn-board.art .lawn-hdr{padding:26px 0 6px}   /* room for the heads of the first row */
.lawn-back{grid-area:2/2/7/11;align-self:stretch;background-size:100% 100%;border-radius:4px;box-shadow:0 0 0 2px rgba(0,0,0,.35)}
.lawn-plank{grid-column:7/11;align-self:stretch;background-size:100% 100%}
.tile-cell.bare{background:#8a6442!important;cursor:not-allowed}
.art .tile-cell{aspect-ratio:82/98;border-radius:0;overflow:visible;padding:0;outline:none}
.lawn-board.has-lawn .tile-cell{background:none!important}
.art .tile-cell:hover{z-index:auto}
.art .tile-cell:hover::after{content:"";position:absolute;inset:0;z-index:8;pointer-events:none;border-radius:4px;box-shadow:inset 0 0 0 2px #fff,0 0 0 1px rgba(0,0,0,.55)}
.art .tile-cell.moldy::before{content:"";position:absolute;inset:0;z-index:0;pointer-events:none;background:rgba(18,48,0,.38)}
.pic{position:absolute;left:-25%;top:-37.25%;width:150%;height:149%;max-width:none;z-index:1;pointer-events:none}
.pic.on{z-index:3}
.pic.flower-line{left:25%;z-index:4}
.pic.flower-line.mid{left:-25%}
.pic.ice{z-index:5}
.pic.ice.front{opacity:.5}
.pic-plant{position:absolute;left:-75%;top:-74.85%;width:250%;height:249.7%;max-width:none;z-index:5;pointer-events:none}
.pic-under{position:absolute;right:2%;bottom:2%;width:38%;height:38%;z-index:6;pointer-events:none;object-fit:contain;object-position:100% 100%;filter:drop-shadow(0 0 2px rgba(0,0,0,.9))}
.art .rail-joint{z-index:9}
.tool-pic{width:30px;height:30px;flex-shrink:0;margin:3px 0 3px -4px;object-fit:contain}
#viewTiles .tool-btn{padding:0 5px 0 10px;overflow-wrap:anywhere}
.plant-picker input{width:100%;height:40px!important;margin-bottom:8px}
.plant-grid{display:grid;grid-template-columns:repeat(5,1fr);gap:4px;max-height:264px;overflow-y:auto;padding:2px}
.plant-chip{
  aspect-ratio:1/1;min-width:0;padding:3px;border-radius:8px;cursor:pointer;display:grid;place-items:center;overflow:hidden;
  background:var(--md-surf-mid);border:1px solid var(--md-outline-v);color:var(--md-on-surf-v);font-size:9px;line-height:11px;text-align:center;
}
.plant-chip img{width:100%;height:100%;min-height:0;object-fit:contain}
.plant-chip:hover{background:var(--md-surf-highest)}
.plant-chip.active{background:var(--md-sec-c);color:var(--md-on-sec-c);border-color:var(--md-primary);box-shadow:inset 0 0 0 1px var(--md-primary)}
.tool-hint{font-size:12px;line-height:16px;color:var(--md-on-surf-v);margin:8px 4px 0}
.tile-icon{width:10px;height:10px;border-radius:50%;background:rgba(255,255,255,.85)}
.tile-icon:empty{display:block}
.tile-sub{
  font-size:10px;line-height:14px;font-weight:500;color:#fff;background:rgba(0,0,0,.45);
  padding:0 6px;border-radius:4px;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
}
.tile-badge-tl,.tile-badge-br{
  position:absolute;font-size:9px;line-height:14px;font-weight:500;padding:0 4px;border-radius:4px;background:rgba(0,0,0,.55);color:#fff;
}
.tile-badge-tl{top:4px;left:4px}
.tile-badge-br{bottom:4px;right:4px}
.plank-bar{display:flex;align-items:center;gap:12px;flex-wrap:wrap;background:var(--md-surf-mid);border-radius:12px;padding:12px 16px}
.plank-bar label{display:inline-flex;align-items:center;gap:6px}
.sod-rows{display:flex;flex-wrap:wrap;gap:8px 12px;width:100%}
.sod-rows label{flex:1 1 130px;flex-direction:column;align-items:stretch;gap:4px}
.sod-rows select{padding:6px 8px;font-size:12px;width:100%;min-width:0}
.sod-line{grid-column:2/11;align-self:stretch;position:relative;pointer-events:none;z-index:3}
.sod-earth{position:absolute;inset:0;background-size:100% 500%;animation:sod-earth 2s linear both}
.sod-roll{position:absolute;top:-6%;height:112%;left:100%;transform:translateX(-35%);filter:drop-shadow(0 2px 3px rgba(0,0,0,.4))}
.sod-line.plain .sod-roll{top:0;height:auto;font-size:28px}
.sod-roll.play{animation:sod-roll 2s linear both}
@keyframes sod-earth{from{clip-path:inset(0 0 0 0)}to{clip-path:inset(0 0 0 100%)}}
@keyframes sod-roll{from{left:0}to{left:100%}}
input[type="checkbox"]{accent-color:var(--md-primary)}
@media (max-width:1100px){
  .workspace,.workspace-tiles,.workspace-mods{grid-template-columns:1fr;overflow-y:auto}
  html,body{overflow:auto}
}
</style>
</head>
<body>
<svg width="0" height="0" style="position:absolute" aria-hidden="true">
  <symbol id="i-play" viewBox="0 0 24 24"><path d="M8 5.5v13l10-6.5z" fill="currentColor" stroke="none"/></symbol>
  <symbol id="i-save" viewBox="0 0 24 24"><path d="M5 4h11l3 3v13H5z"/><path d="M8 4v5h7V4"/><rect x="8" y="13" width="8" height="5"/></symbol>
  <symbol id="i-open" viewBox="0 0 24 24"><path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/></symbol>
  <symbol id="i-code" viewBox="0 0 24 24"><path d="M9 7l-5 5 5 5M15 7l5 5-5 5"/></symbol>
  <symbol id="i-sun" viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"/></symbol>
  <symbol id="i-moon" viewBox="0 0 24 24"><path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"/></symbol>
  <symbol id="i-add" viewBox="0 0 24 24"><path d="M12 5v14M5 12h14"/></symbol>
  <symbol id="i-up" viewBox="0 0 24 24"><path d="M12 19V5M6 11l6-6 6 6"/></symbol>
  <symbol id="i-down" viewBox="0 0 24 24"><path d="M12 5v14M6 13l6 6 6-6"/></symbol>
  <symbol id="i-close" viewBox="0 0 24 24"><path d="M6 6l12 12M18 6L6 18"/></symbol>
  <symbol id="i-cut" viewBox="0 0 24 24"><path d="M12 3v5M12 16v5M5 10h14M5 14h14"/></symbol>
  <symbol id="i-link" viewBox="0 0 24 24"><path d="M12 4v16M7 8l5-5 5 5M7 16l5 5 5-5"/></symbol>
  <symbol id="i-auto" viewBox="0 0 24 24"><path d="M10 3.5l1.6 4.4 4.4 1.6-4.4 1.6L10 15.5l-1.6-4.4L4 9.5l4.4-1.6z"/><path d="M17.5 13.5l.8 2.2 2.2.8-2.2.8-.8 2.2-.8-2.2-2.2-.8 2.2-.8z"/></symbol>
</svg>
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
      <a class="bgm-credit" href="https://www.youtube.com/@Patriice" target="_blank" rel="noopener">Música: Patrice Scott Jr.</a>
    </div>
    <button class="btn btn-icon" id="btnTheme" onclick="toggleTheme()" title="Cambiar tema claro/oscuro"><svg class="ic"><use href="#i-sun"/></svg></button>
    <button class="btn" id="btnLoad" onclick="openLoadModal()"><svg class="ic"><use href="#i-open"/></svg>Cargar</button>
    <button class="btn" id="btnSave" onclick="saveLevel()"><svg class="ic"><use href="#i-save"/></svg>Guardar</button>
    <button class="btn" id="btnJson" onclick="openJsonModal()"><svg class="ic"><use href="#i-code"/></svg>JSON</button>
    <button class="btn btn-play" id="btnPlay" onclick="playInPvz2()"><svg class="ic"><use href="#i-play"/></svg>Probar en el juego</button>
  </div>

  <div class="tabs">
    <div class="tab active" id="tabWaves" onclick="switchTab('waves')">Oleadas</div>
    <div class="tab" id="tabTiles" onclick="switchTab('tiles')">Jardín</div>
    <div class="tab" id="tabMods" onclick="switchTab('mods')">Reglas y retos</div>
    <div class="tab" id="tabTalk" onclick="switchTab('talk')">Diálogos</div>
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
            <option value="last_stand">El último batallón (plantas antes)</option>
            <option value="conveyor">Cinta transportadora</option>
          </select>
        </div>
        <div class="field">
          <label id="lSun">Sol inicial</label>
          <input type="number" id="inSun" min="0" max="9990" step="25" value="0" oninput="state.sun=Math.max(0,parseInt(this.value||0,10))">
          <div class="chips">
            <span class="chip" onclick="setSun(0)">0</span>
            <span class="chip" onclick="setSun(50)">50</span>
            <span class="chip" onclick="setSun(500)">500</span>
            <span class="chip" onclick="setSun(2000)">2000</span>
            <span class="chip" onclick="setSun(5000)">5000</span>
            <span class="chip" onclick="setSun(9900)">9900</span>
          </div>
        </div>
        <div class="field">
          <label id="lPF">Nutrientes iniciales (0–5)</label>
          <input type="number" id="inPF" min="0" max="5" value="0" oninput="state.plantfood=clamp(parseInt(this.value||0,10),0,5)">
        </div>
        <div class="toggle-row">
          <span id="lMowers">Cortadoras de césped</span>
          <label class="m3-switch">
            <input type="checkbox" id="inMowers" checked onchange="state.mowers=this.checked">
            <span class="m3-slider"></span>
          </label>
        </div>
        <div class="field">
          <label id="lReward">Recompensa al ganar</label>
          <select id="inReward" onchange="state.reward=this.value">
            <option value="coins">Bolsa de monedas</option>
            <option value="big_coins">Bolsa de monedas grande</option>
            <option value="none">Sin recompensa</option>
          </select>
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
          <button class="btn btn-sm btn-green" onclick="autoFillWaves()" title="Generar oleadas automáticamente"><svg class="ic"><use href="#i-auto"/></svg>Generar</button>
          <button class="btn btn-sm" onclick="addWave()" title="Añadir oleada"><svg class="ic"><use href="#i-add"/></svg>Oleada</button>
        </div>
      </div>
      <div class="col-body" id="waveList"></div>
    </div>

    <!-- Column 3: Selected Wave Inspector -->
    <div class="col">
      <div class="col-head">
        <h2 id="inspectorTitle">Oleada 1</h2>
        <div style="display:flex;gap:6px;flex-wrap:wrap">
          <button class="btn btn-sm btn-ic" onclick="moveWave(-1)" title="Subir oleada"><svg class="ic"><use href="#i-up"/></svg></button>
          <button class="btn btn-sm btn-ic" onclick="moveWave(1)" title="Bajar oleada"><svg class="ic"><use href="#i-down"/></svg></button>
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
            <option value="pirate">Mares piratas</option>
            <option value="west">Salvaje Oeste</option>
            <option value="future">Futuro lejano</option>
            <option value="dark">Edad Oscura</option>
            <option value="beach">Playa de la gran ola</option>
            <option value="iceage">Cuevas congeladas</option>
            <option value="lostcity">Ciudad Perdida</option>
            <option value="eighties">Vueltacasete de neón</option>
            <option value="dino">Pantano del jurásico</option>
          </select>
        </div>
        <div class="catalog-grid" id="zombieCatalog"></div>

        <div class="section-title">
          <span id="hEvents">Eventos especiales en esta oleada</span>
          <div style="display:flex;gap:6px;align-items:center">
            <select id="newEventType">
              <option value="sandstorm">Tormenta de arena</option>
              <option value="raiding">Incursión</option>
              <option value="botrain">Enjambre de robots</option>
              <option value="parachute">Lluvia de paracaídas</option>
              <option value="portal">Portal temporal</option>
              <option value="dino">Dinosaurio</option>
              <option value="tide">Cambio de marea</option>
              <option value="jam">Cambiar música (Neón)</option>
            </select>
            <button class="btn btn-sm btn-green" onclick="addWaveEvent()"><svg class="ic"><use href="#i-add"/></svg>Añadir</button>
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
            <button class="tool-btn active" id="tool_eraser" onclick="selectTool('eraser')"><span class="swatch" style="background:transparent;border:1px dashed currentColor"></span>Borrador</button>
            
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Vías y carros</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_rail" onclick="selectTool('rail')"><span class="swatch" style="background:#a9a6b0"></span>Vía</button>
            <button class="tool-btn" id="tool_cart" onclick="selectTool('cart')"><span class="swatch" style="background:#8a6a4a"></span>Carro de mina</button>
          </div>
          <p class="tool-hint">Cada vía lleva un carro como mucho. El botón redondo entre dos casillas separa o une las vías.</p>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Lápidas</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_gravestone_egypt" onclick="selectTool('gravestone_egypt')"><span class="swatch" style="background:#c9b48a"></span>Egipto</button>
            <button class="tool-btn" id="tool_gravestone_dark" onclick="selectTool('gravestone_dark')"><span class="swatch" style="background:#8a8f99"></span>Edad Oscura</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Casillas especiales</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_goldtile" onclick="selectTool('goldtile')"><span class="swatch" style="background:#e6c35a"></span>Casilla de oro</button>
            <button class="tool-btn" id="tool_slider_up" onclick="selectTool('slider_up')"><span class="swatch" style="background:#9fd4ec"></span>Hielo arriba</button>
            <button class="tool-btn" id="tool_slider_down" onclick="selectTool('slider_down')"><span class="swatch" style="background:#7fb8d8"></span>Hielo abajo</button>
            <button class="tool-btn" id="tool_zombiepotion_speed" onclick="selectTool('zombiepotion_speed')"><span class="swatch" style="background:#7fd36a"></span>Poción de velocidad</button>
            <button class="tool-btn" id="tool_zombiepotion_toughness" onclick="selectTool('zombiepotion_toughness')"><span class="swatch" style="background:#b07ad6"></span>Poción de dureza</button>
            <button class="tool-btn" id="tool_flame_spreader_trap" onclick="selectTool('flame_spreader_trap')"><span class="swatch" style="background:#ef8a4c"></span>Trampa de fuego</button>
            <button class="tool-btn" id="tool_zomboss_boulder_trap_falling_forward" onclick="selectTool('zomboss_boulder_trap_falling_forward')"><span class="swatch" style="background:#9a8f84"></span>Trampa de roca</button>
            <button class="tool-btn" id="tool_mold" onclick="selectTool('mold')"><span class="swatch" style="background:#6f7f5a"></span>Colonia de moho</button>
          </div>
          <p class="tool-hint">En las casillas con moho no se puede plantar durante la partida.</p>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Casillas potenciadoras</div>
          <div class="tool-grid">
            <button class="tool-btn" id="tool_pt_alpha" onclick="selectTool('pt_alpha')"><span class="swatch" style="background:#6fcf73"></span>Potenciadora verde</button>
            <button class="tool-btn" id="tool_pt_beta" onclick="selectTool('pt_beta')"><span class="swatch" style="background:#ef6f6c"></span>Potenciadora roja</button>
            <button class="tool-btn" id="tool_pt_gamma" onclick="selectTool('pt_gamma')"><span class="swatch" style="background:#6aa9f0"></span>Potenciadora azul</button>
            <button class="tool-btn" id="tool_pt_delta" onclick="selectTool('pt_delta')"><span class="swatch" style="background:#e6c35a"></span>Potenciadora amarilla</button>
          </div>
        </div>

        <div class="tool-group">
          <div class="tool-group-title">Planta pre-colocada</div>
          <button class="tool-btn" id="tool_plant" onclick="selectTool('plant')" style="width:100%;margin-bottom:8px">Pintar planta en casilla</button>
          <div class="field" style="margin-bottom:8px">
            <select id="inBrushPlant" onchange="pickBrushPlant(this.value)"></select>
            <div class="plant-picker hidden" id="plantPicker">
              <input type="text" id="plantSearch" placeholder="Buscar planta..." oninput="renderPlantPicker()">
              <div class="plant-grid" id="plantGrid"></div>
            </div>
          </div>
          <div class="toggle-row" style="margin-bottom:0">
            <span>Congelada en hielo</span>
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
          <div class="plank-bar hidden" id="sodRowBar">
            <strong style="font-weight:500">Césped de Tiempos modernos (filas donde se planta):</strong>
            <div class="sod-rows">
              <label>Fila 1 <select onchange="setSod(0,this)"><option value="laid">Con césped</option><option value="roll">Se desenrolla</option><option value="bare">Tierra</option><option value="walk">Tierra con zombis</option></select></label>
              <label>Fila 2 <select onchange="setSod(1,this)"><option value="laid">Con césped</option><option value="roll">Se desenrolla</option><option value="bare">Tierra</option><option value="walk">Tierra con zombis</option></select></label>
              <label>Fila 3 <select onchange="setSod(2,this)"><option value="laid">Con césped</option><option value="roll">Se desenrolla</option><option value="bare">Tierra</option><option value="walk">Tierra con zombis</option></select></label>
              <label>Fila 4 <select onchange="setSod(3,this)"><option value="laid">Con césped</option><option value="roll">Se desenrolla</option><option value="bare">Tierra</option><option value="walk">Tierra con zombis</option></select></label>
              <label>Fila 5 <select onchange="setSod(4,this)"><option value="laid">Con césped</option><option value="roll">Se desenrolla</option><option value="bare">Tierra</option><option value="walk">Tierra con zombis</option></select></label>
            </div>
          </div>
          <div class="plank-bar hidden" id="piratePlankBar">
            <strong style="font-weight:500">Tablones de Mares piratas (filas con puente):</strong>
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
              <div class="mod-title">Pociones de Edad Oscura</div>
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
              <div class="mod-title">Bombas solares (Futuro lejano)</div>
              <div class="mod-desc">El sol que cae del cielo llega cargado y explota si lo tocas mientras está morado.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="modSunBomb" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">Cinta transportadora (<span id="convCountLbl">0</span> plantas)</div>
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
            <select id="convPlantPick"></select>
            <button class="btn btn-sm btn-green" onclick="addConveyorPlant()"><svg class="ic"><use href="#i-add"/></svg>Añadir</button>
          </div>
          <div id="convList" style="margin-top:8px"></div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">Plantas forzadas (<span id="presetCountLbl">0</span>/8)</div>
              <div class="mod-desc">Fija plantas en el banco de semillas (o bloquea la selección para jugar solo con ellas).</div>
            </div>
            <button class="btn btn-sm btn-red" onclick="clearPresetPlants()">Limpiar</button>
          </div>
          <div class="mod-params">
            <span>Selección:</span>
            <select id="presetMethod" onchange="state.mods.presetOnly=(this.value==='preset')">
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
              <div class="mod-title">Plantas bloqueadas (<span id="banCountLbl">0</span>)</div>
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
              <div class="mod-title">Cama de flores</div>
              <div class="mod-desc">Pierdes si algún zombi pisa las flores. La línea se ve en la pestaña Jardín.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chFlower" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
          <div class="mod-params">
            <span>Posición:</span><select id="chFlowerCol" onchange="syncModsFromUI()"></select>
          </div>
        </div>

        <div class="mod-card">
          <div class="mod-head">
            <div>
              <div class="mod-title">No perder más de X plantas</div>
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
              <div class="mod-title">Límite de plantas simultáneas</div>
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
              <div class="mod-title">Producir al menos X sol</div>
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
              <div class="mod-title">No gastar más de X sol</div>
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
              <div class="mod-title">No gastar sol durante X segundos</div>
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
              <div class="mod-title">No perder ninguna cortadora de césped</div>
              <div class="mod-desc">Pierdes en cuanto se active una cortadora de césped.</div>
            </div>
            <label class="m3-switch"><input type="checkbox" id="chMowers" onchange="syncModsFromUI()"><span class="m3-slider"></span></label>
          </div>
        </div>
      </div>
    </div>
  </div>

  <div class="workspace-mods hidden" id="viewTalk">
    <div class="col">
      <div class="col-head">
        <h2>Al empezar el nivel</h2>
        <button class="btn btn-sm" onclick="addTalkLine('intro')" title="Añadir línea"><svg class="ic"><use href="#i-add"/></svg>Línea</button>
      </div>
      <div class="col-body">
        <div class="mod-desc talk-hint">Hablan antes de la primera oleada. Sin líneas, no hay diálogo.</div>
        <div id="talkIntro"></div>
      </div>
    </div>
    <div class="col">
      <div class="col-head">
        <h2>Al ganar el nivel</h2>
        <button class="btn btn-sm" onclick="addTalkLine('outro')" title="Añadir línea"><svg class="ic"><use href="#i-add"/></svg>Línea</button>
      </div>
      <div class="col-body">
        <div class="mod-desc talk-hint">Hablan después de recoger el premio, antes de su pantalla.</div>
        <div id="talkOutro"></div>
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
          <svg class="ic"><use href="#i-open"/></svg>Abrir archivo del PC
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
  {id:"PirateStage",     mower:"PirateMowers",     name:"Mares piratas",          world:"pirate"},
  {id:"WestStage",       mower:"WestMowers",       name:"Salvaje Oeste",          world:"west"},
  {id:"FutureStage",     mower:"FutureMowers",     name:"Futuro lejano",          world:"future"},
  {id:"DarkStage",       mower:"DarkMowers",       name:"Edad Oscura",            world:"dark"},
  {id:"BeachStage",      mower:"BeachMowers",      name:"Playa de la gran ola",   world:"beach"},
  {id:"IceageStage",     mower:"IceageMowers",     name:"Cuevas congeladas",      world:"iceage"},
  {id:"LostCityStage",   mower:"LostCityMowers",   name:"Ciudad Perdida",         world:"lostcity"},
  {id:"EightiesStage",   mower:"EightiesMowers",   name:"Vueltacasete de neón",   world:"eighties"},
  {id:"DinoStage",       mower:"DinoMowers",       name:"Pantano del jurásico",   world:"dino"},
  {id:"ModernStage",     mower:"ModernMowers",     name:"Tiempos modernos",       world:"modern"},
  {id:"TutorialStage",   mower:"FrontLawnMowers",  name:"Jardín delantero",       world:"modern"},
  {id:"JoustStage",      mower:"ModernMowers",     name:"Arena Batallaz (6.6.1)", world:"modern", v661:true}
];

const ZOMBIES = [
  // Modern / Basic (official LawnStrings-es names, verified in 4.5.2 & 6.6.1 OBB)
  {id:"tutorial",                 n:"Zombi básico",                            w:"modern"},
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

/* ---- Language: the game's own (the server sets <html lang>), its names from the game's text tables ---- */
const LANG = (function(){
  const l = (document.documentElement.lang || "es").slice(0, 2).toLowerCase();
  return ["es","en","fr","de","pt","it"].includes(l) ? l : "en";
})();
const NAMES = {"en":{"z":{"tutorial":"Basic Zombie","tutorial_armor1":"Conehead Zombie","tutorial_armor2":"Buckethead Zombie","tutorial_imp":"Imp","modern_newspaper":"Newspaper Zombie","modern_balloon":"Balloon Zombie","modern_allstar":"All-Star Zombie","modern_superfanimp":"Super-Fan Imp","tutorial_gargantuar":"Gargantuar","mummy":"Mummy Zombie","mummy_armor1":"Conehead Mummy","mummy_armor2":"Buckethead Mummy","egypt_imp":"Imp Mummy","ra":"Ra Zombie","camel_onehump":"Camel Zombie","explorer":"Explorer Zombie","tomb_raiser":"Tomb Raiser Zombie","pharaoh":"Pharaoh Zombie","egypt_gargantuar":"Mummified Gargantuar","pirate":"Pirate Zombie","pirate_armor1":"Conehead Pirate","pirate_armor2":"Buckethead Pirate","swashbuckler":"Swashbuckler Zombie","seagull":"Seagull Zombie","barrelroller":"Barrel Roller Zombie","cannon":"Imp Cannon","pirate_captain":"Pirate Captain Zombie","pirate_gargantuar":"Gargantuar Pirate","cowboy":"Cowboy Zombie","cowboy_armor1":"Conehead Cowboy","cowboy_armor2":"Buckethead Cowboy","piano":"Pianist Zombie","poncho":"Poncho Zombie","chicken_farmer":"Chicken Wrangler Zombie","west_bull":"Zombie Bull","west_bullrider":"Zombie Bull Rider","cowboy_gargantuar":"Wild West Gargantuar","future":"Future Zombie","future_armor1":"Future Conehead Zombie","future_armor2":"Future Buckethead Zombie","future_jetpack":"Jetpack Zombie","future_protector":"Shield Zombie","mech_cone":"Robo-Cone Zombie","football_mech":"Mecha-Football Zombie","future_gargantuar":"Gargantuar Prime","dark":"Peasant Zombie","dark_armor1":"Conehead Peasant","dark_armor2":"Buckethead Peasant","dark_armor3":"Knight Zombie","dark_juggler":"Jester Zombie","dark_wizard":"Wizard Zombie","dark_king":"Zombie King","dark_imp":"Imp Monk Zombie","dark_imp_dragon":"Imp Dragon Zombie","dark_gargantuar":"Dark Ages Gargantuar","beach":"Pompadour Zombie","beach_armor1":"Pompadour Conehead","beach_armor2":"Pompadour Buckethead","beach_fem":"Bikini Zombie","beach_imp":"Imp Mermaid Zombie","beach_snorkel":"Snorkel Zombie","beach_surfer":"Surfer Zombie","beach_octopus":"Octo Zombie","beach_fisherman":"Fisherman Zombie","beach_gargantuar":"Deep Sea Gargantuar","iceage":"Cave Zombie","iceage_armor1":"Cave Conehead Zombie","iceage_armor2":"Cave Buckethead Zombie","iceage_armor3":"Blockhead Zombie","iceage_hunter":"Hunter Zombie","iceage_dodo":"Dodo Rider Zombie","iceage_troglobite":"Troglobite","iceage_weaselhoarder":"Weasel Hoarder","iceage_gargantuar":"Sloth Gargantuar","lostcity":"Adventurer Zombie","lostcity_armor1":"Conehead Adventurer Zombie","lostcity_armor2":"Buckethead Adventurer Zombie","lostcity_imp":"Lost City Imp Zombie","lostcity_excavator":"Excavator Zombie","lostcity_jane":"Parasol Zombie","lostcity_bug":"Bug Zombie","lostcity_impporter":"Imp Porter","lostcity_relichunter":"Relic Hunter Zombie","lostcity_crystalskull":"Turquoise Skull Zombie","lostcity_gargantuar":"Porter Gargantuar","eighties":"Neon Zombie","eighties_armor1":"Neon Conehead","eighties_armor2":"Neon Buckethead","eighties_imp":"Impunk","eighties_punk":"Punk Zombie","eighties_glitter":"Glitter Zombie","eighties_mc":"MC Zom-B","eighties_breakdancer":"Breakdancer Zombie","eighties_arcade":"Arcade Zombie","eighties_boombox":"Boombox Zombie","eighties_gargantuar":"Hair Metal Gargantuar","dino":"Jurassic Zombie","dino_armor1":"Jurassic Conehead","dino_armor2":"Jurassic Buckethead","dino_armor3":"Jurassic Fossilhead","dino_imp":"Jurassic Imp","dino_gargantuar":"Jurassic Gargantuar"},"p":{"akee":"A.K.E.E.","banana":"Banana Launcher","bloominghearts":"Blooming Heart","blover":"Blover","bonkchoy":"Bonk Choy","bowlingbulb":"Bowling Bulb","cabbagepult":"Cabbage-pult","cactus":"Cactus","celerystalker":"Celery Stalker","cherry_bomb":"Cherry Bomb","chilibean":"Chili Bean","chomper":"Chomper","citron":"Citron","coconutcannon":"Coconut Cannon","coldsnapdragon":"Cold Snapdragon","dandelion":"Dandelion","dusklobber":"Dusk Lobber","electricblueberry":"Electric Blueberry","empea":"E.M.Peach","endurian":"Endurian","firepeashooter":"Fire Peashooter","fumeshroom":"Fume-shroom","garlic":"Garlic","ghostpepper":"Ghost Pepper","goldbloom":"Gold Bloom","goldleaf":"Gold Leaf","grapeshot":"Grapeshot","gravebuster":"Grave Buster","grimrose":"Grimrose","guacodile":"Guacodile","holonut":"Infi-nut","homingthistle":"Homing Thistle","hotpotato":"Hot Potato","hurrikale":"Hurrikale","hypnoshroom":"Hypno-shroom","iceburg":"Iceberg Lettuce","imitater":"Imitater","intensivecarrot":"Intensive Carrot","jackolantern":"Jack O’ Lantern","jalapeno":"Jalapeno","kernelpult":"Kernel-pult","lavaguava":"Lava Guava","lightningreed":"Lightning Reed","lilypad":"Lily Pad","magnetshroom":"Magnet-shroom","magnifyinggrass":"Magnifying Grass","melonpult":"Melon-pult","moonflower":"Moonflower","peanut":"Pea-nut","peapod":"Pea Pod","peashooter":"Peashooter","perfumeshroom":"Perfume-shroom","phatbeet":"Phat Beet","potatomine":"Potato Mine","powerlily":"Power Lily","primalpeashooter":"Primal Peashooter","primalpotatomine":"Primal Potato Mine","primalsunflower":"Primal Sunflower","primalwallnut":"Primal Wall-nut","puffshroom":"Puff-shroom","repeater":"Repeater","sapfling":"Sap-fling","shadowshroom":"Shadow-shroom","shrinkingviolet":"Shrinking Violet","snapdragon":"Snapdragon","snowpea":"Snow Pea","spikerock":"Spikerock","spikeweed":"Spikeweed","splitpea":"Split Pea","sporeshroom":"Spore-shroom","squash":"Squash","stallia":"Stallia","starfruit":"Starfruit","stunion":"Stunion","sunbean":"Sun Bean","sunflower":"Sunflower","sunshroom":"Sun-shroom","sweetpotato":"Sweet Potato","tallnut":"Tall-nut","threepeater":"Threepeater","thymewarp":"Thyme Warp","toadstool":"Toadstool","torchwood":"Torchwood","twinsunflower":"Twin Sunflower","wallnut":"Wall-nut","wintermelon":"Winter Melon","xshot":"Rotobaga"}},"fr":{"z":{"tutorial":"Zombie standard","tutorial_armor1":"Zombie cône","tutorial_armor2":"Zombie seau","tutorial_imp":"Diablotin","modern_newspaper":"Zombie journal","modern_balloon":"Zombie ballon","modern_allstar":"Zombie sportif","modern_superfanimp":"Diablotin supporter","tutorial_gargantuar":"Gargantua","mummy":"Zombie momie","mummy_armor1":"Momie cône","mummy_armor2":"Momie seau","egypt_imp":"Momie démon","ra":"Zombie Râ","camel_onehump":"Zombie chamelier","explorer":"Zombie explorateur","tomb_raiser":"Zombie pilleur de tombes","pharaoh":"Zombie pharaon","egypt_gargantuar":"Gargantua momifié","pirate":"Zombie pirate","pirate_armor1":"Pirate cône","pirate_armor2":"Pirate seau","swashbuckler":"Zombie spadassin","seagull":"Zombie mouette","barrelroller":"Zombie pousseur de tonneaux","cannon":"Canon démon","pirate_captain":"Zombie capitaine pirate","pirate_gargantuar":"Gargantua pirate","cowboy":"Zombie cow-boy","cowboy_armor1":"Cow-boy cône","cowboy_armor2":"Cow-boy seau","piano":"Zombie pianiste","poncho":"Zombie poncho","chicken_farmer":"Zombie fermier","west_bull":"Zombie taureau","west_bullrider":"Cavalier taureau zombie","cowboy_gargantuar":"Gargantua du Far West","future":"Zombie du futur","future_armor1":"Zombie cône du futur","future_armor2":"Zombie seau du futur","future_jetpack":"Zombie jet-pack","future_protector":"Zombie bouclier","mech_cone":"Zombie robo-cône","football_mech":"Zombie mécha-quarterback","future_gargantuar":"Gargantua Prime","dark":"Zombie paysan","dark_armor1":"Paysan cône","dark_armor2":"Paysan seau","dark_armor3":"Zombie chevalier","dark_juggler":"Zombie bouffon","dark_wizard":"Zombie sorcier","dark_king":"Roi zombie","dark_imp":"Zombie moine diablotin","dark_imp_dragon":"Zombie diablotin dragon","dark_gargantuar":"Gargantua Âge des tén.","beach":"Zombie pompadour","beach_armor1":"Pompadour cône","beach_armor2":"Pompadour seau","beach_fem":"Zombie en bikini","beach_imp":"Zombie diablotin sirène","beach_snorkel":"Zombie tuba","beach_surfer":"Zombie surfeur","beach_octopus":"Poulpo-zombie","beach_fisherman":"Zombie pêcheur","beach_gargantuar":"Gargantua marin","iceage":"Zombie des cavernes","iceage_armor1":"Zombie cône des cavernes","iceage_armor2":"Zombie seau des cavernes","iceage_armor3":"Zombie iceberg","iceage_hunter":"Zombie chasseur","iceage_dodo":"Zombie cavalier dodo","iceage_troglobite":"Troglobrute","iceage_weaselhoarder":"Dresseuse de belettes","iceage_gargantuar":"Gargantua paresseux","lostcity":"Zombie aventurier","lostcity_armor1":"Zombie aventurier cône","lostcity_armor2":"Zombie aventurier seau","lostcity_imp":"Zombie diablotin de la Cité perdue","lostcity_excavator":"Zombie excavateur","lostcity_jane":"Zombie parasol","lostcity_bug":"Zombinsecte","lostcity_impporter":"Diablotin porteur","lostcity_relichunter":"Zombie archéologue","lostcity_crystalskull":"Zombie crâne bleu","lostcity_gargantuar":"Gargantua porteur","eighties":"Zombie fluo","eighties_armor1":"Zombie cône fluo","eighties_armor2":"Zombie seau fluo","eighties_imp":"Diablopunk","eighties_punk":"Zompunk","eighties_glitter":"Phospho-zombie","eighties_mc":"MC Zom-Bee","eighties_breakdancer":"Zombie breakdancer","eighties_arcade":"Zombie d'arcade","eighties_boombox":"Zombie radio k7","eighties_gargantuar":"Gargantua métalleux","dino":"Zombie jurassique","dino_armor1":"Zombie cône jurassique","dino_armor2":"Zombie seau jurassique","dino_armor3":"Zombie fossile jurassique","dino_imp":"Diablotin jurassique","dino_gargantuar":"Gargantua jurassique"},"p":{"akee":"AKI","banana":"Lance-bananes","bloominghearts":"Cœur en fleur","blover":"Trouffle","bonkchoy":"Tape choï","bowlingbulb":"Bulbe de bowling","cabbagepult":"Cata-chou","cactus":"Cactus","celerystalker":"Harcéleri","cherry_bomb":"Bombe cerise","chilibean":"Fayot péteur","chomper":"Mordeur","citron":"Cédrat","coconutcannon":"Coco-canon","coldsnapdragon":"Gueule-de-dragon froide","dandelion":"Puissenlit","dusklobber":"Bulbe à bombes","electricblueberry":"Myrtille survoltée","empea":"Pêche IEM","endurian":"Endurian","firepeashooter":"Pyro-pisto-pois","fumeshroom":"Champi-fumée","garlic":"Aïe-aïe ail","ghostpepper":"Piment fantôme","goldbloom":"Phosflorescent","goldleaf":"Feuille d'or","grapeshot":"Raisin de la colère","gravebuster":"Éclateur de tombes","grimrose":"NécRose","guacodile":"Guacacroco","holonut":"Infini-noix","homingthistle":"Chardon guidé","hotpotato":"Patate chaude","hurrikale":"Chouragan","hypnoshroom":"Champi-hypno","iceburg":"Salade glaciaire","imitater":"Imitateur","intensivecarrot":"Médicarotte","jackolantern":"Citrouille-lanterne","jalapeno":"Jalapeño","kernelpult":"Cata-graine","lavaguava":"Goyelave","lightningreed":"Arc électrique","lilypad":"Nénuphar","magnetshroom":"Champi-aimant","magnifyinggrass":"Loupe végétale","melonpult":"Cata-melon","moonflower":"Herbe aux fous","peanut":"Noix à pois","peapod":"Cosse de pois","peashooter":"Pisto-pois","perfumeshroom":"Champi-parfum","phatbeet":"BetteGrave","potatomine":"Mine patate","powerlily":"Nénu-puissant","primalpeashooter":"Primo-pisto-pois","primalpotatomine":"Mine patate préhistorique","primalsunflower":"Tournesol préhistorique","primalwallnut":"Noix préhistorique","puffshroom":"Champi-gnon","repeater":"Double pisto-pois","sapfling":"Lance-sève","shadowshroom":"Champi-noir","shrinkingviolet":"Violette rétrécissante","snapdragon":"Gueule-de-dragon","snowpea":"Pois geleur","spikerock":"Pierre épineuse","spikeweed":"Ortie","splitpea":"Double pois","sporeshroom":"Champi-spore","squash":"Écraseur","stallia":"Malodoplante","starfruit":"Carambole","stunion":"Chlingognion","sunbean":"Fayot soleil","sunflower":"Tournesol","sunshroom":"Champi-soleil","sweetpotato":"Patate douce","tallnut":"Grande noix","threepeater":"Triple pisto-pois","thymewarp":"Intermi-thym","toadstool":"Grenouille tue-mouches","torchwood":"Torche","twinsunflower":"Double tournesol","wallnut":"Noix","wintermelon":"Courge","xshot":"Rotobaga"}},"de":{"z":{"tutorial":"Einfacher Zombie","tutorial_armor1":"Pylonen-Zombie","tutorial_armor2":"Eimer-Zombie","tutorial_imp":"Wicht","modern_newspaper":"Zeitung-Zombie","modern_balloon":"Ballon-Zombie","modern_allstar":"All-Star-Zombie","modern_superfanimp":"Superfan-Wicht","tutorial_gargantuar":"Gargantua","mummy":"Mumien-Zombie","mummy_armor1":"Pylonen-Mumie","mummy_armor2":"Eimer-Mumie","egypt_imp":"Wicht-Mumie","ra":"Ra-Zombie","camel_onehump":"Kamelzombie","explorer":"Zombie-Entdecker","tomb_raiser":"Grab-Beschwörer","pharaoh":"Pharaoh-Zombie","egypt_gargantuar":"Mumifizierter Gargantua","pirate":"Zombiepirat","pirate_armor1":"Pylonen-Pirat","pirate_armor2":"Eimer-Pirat","swashbuckler":"Haudegen-Zombie","seagull":"Möwen-Zombie","barrelroller":"Fassroller-Zombie","cannon":"Wicht-Kanone","pirate_captain":"Zombiepiraten-Kapitän","pirate_gargantuar":"Gargantua-Pirat","cowboy":"Zombiecowboy","cowboy_armor1":"Pylonen-Cowboy","cowboy_armor2":"Eimer-Cowboy","piano":"Pianisten-Zombie","poncho":"Poncho-Zombie","chicken_farmer":"Hühnerwürger-Zombie","west_bull":"Zombie-Stier","west_bullrider":"Zombie-Stierreiter","cowboy_gargantuar":"Wildwest-Gargantua","future":"Zukunftszombie","future_armor1":"Pylonen-Zukunftszombie","future_armor2":"Eimer-Zukunftszombie","future_jetpack":"Raketenrucksack-Zombie","future_protector":"Schild-Zombie","mech_cone":"Robo-Pylonen-Zombie","football_mech":"Mecha-Football-Zombie","future_gargantuar":"Gargantua Prima","dark":"Bauernzombie","dark_armor1":"Pylonen-Bauer","dark_armor2":"Eimer-Bauer","dark_armor3":"Zombieritter","dark_juggler":"Hofnarr-Zombie","dark_wizard":"Zombie-Zauberer","dark_king":"Zombiekönig","dark_imp":"Mönchswicht-Zombie","dark_imp_dragon":"Drachenwicht-Zombie","dark_gargantuar":"Mittelalter-Gargantua","beach":"Schmalzlocken-Zombie","beach_armor1":"Schmalzlocken-Pylonenzombie","beach_armor2":"Schmalzlocken-Eimerzombie","beach_fem":"Bikinizombie","beach_imp":"Meerjungfrau-Wicht","beach_snorkel":"Schnorchel-Zombie","beach_surfer":"Surfer-Zombie","beach_octopus":"Okto-Zombie","beach_fisherman":"Fischer-Zombie","beach_gargantuar":"Tiefsee-Gargantua","iceage":"Der Höhlenzombie","iceage_armor1":"Der Pylon-Höhlenzombie","iceage_armor2":"Der Eimer-Höhlenzombie","iceage_armor3":"Blockbirnen-Zombie","iceage_hunter":"Zombie-Jäger","iceage_dodo":"Dodo-Reiter-Zombie","iceage_troglobite":"Troglobit","iceage_weaselhoarder":"Wiesel-Horder","iceage_gargantuar":"Faultier-Gargantua","lostcity":"Abenteurer-Zombie","lostcity_armor1":"Pylonen-Abenteurer-Zombie","lostcity_armor2":"Eimer-Abenteurer-Zombie","lostcity_imp":"Verlorene-Stadt-Wicht-Zombie","lostcity_excavator":"Gräber-Zombie","lostcity_jane":"Sonnenschirm-Zombie","lostcity_bug":"Käfer-Zombie","lostcity_impporter":"Wicht-Träger","lostcity_relichunter":"Reliktjäger-Zombie","lostcity_crystalskull":"Türkis-Schädel-Zombie","lostcity_gargantuar":"Träger-Gargantua","eighties":"Neon-Zombie","eighties_armor1":"Neon-Pylonen-Zombie","eighties_armor2":"Neon-Eimer-Zombie","eighties_imp":"Punk-Wicht","eighties_punk":"Punk-Zombie","eighties_glitter":"Glitter-Zombie","eighties_mc":"MC Zom-B","eighties_breakdancer":"Breakdance-Zombie","eighties_arcade":"Arcade-Zombie","eighties_boombox":"Ghettoblaster-Zombie","eighties_gargantuar":"Hair-Metal-Gargantua","dino":"Jurassischer Zombie","dino_armor1":"Jurassischer Pylonenkopf","dino_armor2":"Jurassischer Eimerkopf","dino_armor3":"Jurassischer Fossilienkopf","dino_imp":"Jurassischer Wicht","dino_gargantuar":"Jurassischer Gargantua"},"p":{"akee":"A.K.E.E.","banana":"Bananenwerfer","bloominghearts":"Blühendes Herz","blover":"Wehblatt","bonkchoy":"Pack Choi","bowlingbulb":"Bowlingknolle","cabbagepult":"Kohlapult","cactus":"Kaktee","celerystalker":"Lauer-Sellerie","cherry_bomb":"Kirschbombe","chilibean":"Chilibohne","chomper":"Schnapper","citron":"Zedrate","coconutcannon":"Kokosnusskanone","coldsnapdragon":"Eis-Drachenmäulchen","dandelion":"Pusteblume","dusklobber":"Schattenlupfer","electricblueberry":"Elektro-Blaubeere","empea":"E.M.Pfirsich","endurian":"Endurian","firepeashooter":"Feuer-Erbsenkanone","fumeshroom":"Stinkpilz","garlic":"Knoblauch","ghostpepper":"Geist-Peperoni","goldbloom":"Goldblüte","goldleaf":"Goldblatt","grapeshot":"Traubenschuss","gravebuster":"Grabfresser","grimrose":"Friemel","guacodile":"Guakodil","holonut":"Unend-Nuss","homingthistle":"Lenkdistel","hotpotato":"Heiße Kartoffel","hurrikale":"Hurrikohl","hypnoshroom":"Hypnopilz","iceburg":"Eisbergsalat","imitater":"Imitator","intensivecarrot":"Intensiv-Karotte","jackolantern":"Kürbislaterne","jalapeno":"Jalapeño","kernelpult":"Kornapult","lavaguava":"Lava-Guave","lightningreed":"Blitzschilf","lilypad":"Seerosenblatt","magnetshroom":"Magnetpilz","magnifyinggrass":"Vergrößerungsgras","melonpult":"Melonapult","moonflower":"Mondblume","peanut":"Erbs-Nuss","peapod":"Erbsenhülse","peashooter":"Erbsenkanone","perfumeshroom":"Parfümpilz","phatbeet":"Fette Bete","potatomine":"Kartoffelmine","powerlily":"Powerlilie","primalpeashooter":"Urzeit-Erbsenkanone","primalpotatomine":"Urzeit-Kartoffelmine","primalsunflower":"Urzeit-Sonnenblume","primalwallnut":"Urzeit-Wall-Nuss","puffshroom":"Pustepilz","repeater":"Duplinator","sapfling":"Saftling","shadowshroom":"Schattenpilz","shrinkingviolet":"Schrumpf-Veilchen","snapdragon":"Drachenmäulchen","snowpea":"Hagelzuckererbse","spikerock":"Stachelstein","spikeweed":"Stachelkraut","splitpea":"Knallerbse","sporeshroom":"Sporenpilz","squash":"Matschkürbis","stallia":"Stinkeblüte","starfruit":"Sternfrucht","stunion":"Zwierbel","sunbean":"Sonnenbohne","sunflower":"Sonnenblume","sunshroom":"Sonnenpilz","sweetpotato":"Süßkartoffel","tallnut":"Hochwall-Nuss","threepeater":"Triplinator","thymewarp":"Eigenthymian","toadstool":"Krötenpilz","torchwood":"Zunderholz","twinsunflower":"Doppelsonnenblume","wallnut":"Wall-Nuss","wintermelon":"Wintermelone","xshot":"Rotorübe"}},"pt":{"z":{"tutorial":"Zumbi básico","tutorial_armor1":"Zumbi cabeça-de-cone","tutorial_armor2":"Zumbi cabeça-de-balde","tutorial_imp":"Zumbinho","modern_newspaper":"Zumbi Informado","modern_balloon":"Zumbalão","modern_allstar":"Zumbi All-Star","modern_superfanimp":"Zumbinho Superfã","tutorial_gargantuar":"Zumbi Devorador","mummy":"Zumbi múmia","mummy_armor1":"Múmia cabeça-de-cone","mummy_armor2":"Múmia cabeça-de-balde","egypt_imp":"Múmia Zumbinho","ra":"Zumbi Rá","camel_onehump":"Zumbi-camelo","explorer":"Zumbi explorador","tomb_raiser":"Zumbi Levanta-covas","pharaoh":"Zumbi faraó","egypt_gargantuar":"Zumbi Devorador Mumificado","pirate":"Zumbi pirata","pirate_armor1":"Pirata cabeça-de-cone","pirate_armor2":"Pirata cabeça-de-balde","swashbuckler":"Zumbi corsário","seagull":"Gaivota zumbi","barrelroller":"Zumbi rolador de barril","cannon":"Canhão de zumbinho","pirate_captain":"Zumbi Capitão Pirata","pirate_gargantuar":"Zumbi Devorador Pirata","cowboy":"Zumbi caubói","cowboy_armor1":"Caubói cabeça-de-cone","cowboy_armor2":"Caubói cabeça-de-panela","piano":"Zumbi pianista","poncho":"Zumbi de poncho","chicken_farmer":"Zumbi-galinheiro","west_bull":"Touro zumbi","west_bullrider":"Peão do touro zumbi","cowboy_gargantuar":"Zumbi Devorador do Velho Oeste","future":"Zumbi do Futuro","future_armor1":"Zumbi Cabeça-de-Cone do Futuro","future_armor2":"Zumbi Cabeça-de-Balde do Futuro","future_jetpack":"Zumbi Propulsado","future_protector":"Zumbi de Escudo","mech_cone":"Zumbi Robô-Cone","football_mech":"Jogador de Futebol Robótico","future_gargantuar":"Zumbi Devorador Primordial","dark":"Zumbi Camponês","dark_armor1":"Camponês Cabeça-de-Cone","dark_armor2":"Camponês Cabeça-de-Balde","dark_armor3":"Zumbi Cavaleiro","dark_juggler":"Zumbi Bobo","dark_wizard":"Zumbi Bruxo","dark_king":"Zumbi Rei","dark_imp":"Zumbinho Monge","dark_imp_dragon":"Zumbinho Dragão","dark_gargantuar":"Zumbi Devorador das Trevas","beach":"Zumbi Topetudo","beach_armor1":"Cabeça-de-Cone Topetudo","beach_armor2":"Cabeça-de-Balde Topetudo","beach_fem":"Zumbi de Biquíni","beach_imp":"Zumbinho-Sereia","beach_snorkel":"Zumbi Mergulhador","beach_surfer":"Zumbi Surfista","beach_octopus":"Octozumbi","beach_fisherman":"Zumbi Pescador","beach_gargantuar":"Devorador das Profundezas","iceage":"O Zumbi das Cavernas","iceage_armor1":"O Zumbi Cabeça-de-Cone das Cavernas","iceage_armor2":"O Zumbi Cabeça-de-Balde das Cavernas","iceage_armor3":"Zumbi Cabeça-de-Bloco","iceage_hunter":"Zumbi Caçador","iceage_dodo":"Zumbi Cavaleiro de Dodô","iceage_troglobite":"Troglozumbi","iceage_weaselhoarder":"Acumuladora de Doninhas","iceage_gargantuar":"Preguiça Devoradora","lostcity":"Zumbi Aventureiro","lostcity_armor1":"Zumbi Aventureiro Cabeça-de-cone","lostcity_armor2":"Zumbi Aventureiro Cabeça-de-balde","lostcity_imp":"Zumbinho da Cidade Perdida","lostcity_excavator":"Zumbi Escavador","lostcity_jane":"Zumbi Guarda-sol","lostcity_bug":"Zumbinseto","lostcity_impporter":"Zumbinho Mochileiro","lostcity_relichunter":"Zumbi Caçador de Relíquias","lostcity_crystalskull":"Zumbi da Caveira Turquesa","lostcity_gargantuar":"Devorador Carregador","eighties":"Zumbi Néon","eighties_armor1":"Cabeça-de-cone Néon","eighties_armor2":"Cabeça-de-balde Néon","eighties_imp":"Zumbinho Punk","eighties_punk":"Zumbi Punk","eighties_glitter":"Zumbi da Purpurina","eighties_mc":"MC Zum-B","eighties_breakdancer":"Zumbi Breakdancer","eighties_arcade":"Zumbi do Fliperama","eighties_boombox":"Zumbi do Som","eighties_gargantuar":"Devorador Metaleiro","dino":"Zumbi Jurássico","dino_armor1":"Cabeça-de-Cone Jurássico","dino_armor2":"Cabeça-de-Balde Jurássico","dino_armor3":"Cabeça-de-Fóssil Jurássico","dino_imp":"Zumbinho Jurássico","dino_gargantuar":"Devorador Jurássico"},"p":{"akee":"A.K.E.E.","banana":"Lança-bananas","bloominghearts":"Flor-coração","blover":"Turbinada","bonkchoy":"Repolho-boxeador","bowlingbulb":"Bulboliche","cabbagepult":"Repolhopulta","cactus":"Cacto","celerystalker":"Aipo Algoz","cherry_bomb":"Cerejas-bomba","chilibean":"Feijão Picante","chomper":"Carnívora","citron":"Cidra","coconutcannon":"Canhão de Coco","coldsnapdragon":"Boca-de-Dragão Gelado","dandelion":"Dente-de-leão","dusklobber":"Morteira","electricblueberry":"Amora Elétrica","empea":"Pêss.E.M.","endurian":"Cendurião","firepeashooter":"Disparervilha de Fogo","fumeshroom":"Gasogumelo","garlic":"Alho","ghostpepper":"Pimenta-fantasma","goldbloom":"Broto Dourado","goldleaf":"Folha de Ouro","grapeshot":"Tiruvão","gravebuster":"Come-cova","grimrose":"Coveirosa","guacodile":"Guacodilo","holonut":"Infinoz","homingthistle":"Espinho Guiado","hotpotato":"Batata Quente","hurrikale":"Furacouve","hypnoshroom":"Hipnogumelo","iceburg":"Alfaiceberg","imitater":"Imitadora","intensivecarrot":"Cenoura do Poder","jackolantern":"Lanterror","jalapeno":"Pimenta","kernelpult":"Milhopulta","lavaguava":"Goialava","lightningreed":"Junco-relâmpago","lilypad":"Vitória-régia","magnetshroom":"Ímãgumelo","magnifyinggrass":"Lente de Grama","melonpult":"Melancipulta","moonflower":"Dama-da-noite","peanut":"Nozervilha","peapod":"Vagem","peashooter":"Disparervilha","perfumeshroom":"Perfugumelo","phatbeet":"Beat Rhaba","potatomine":"Batatamina","powerlily":"Lírio-fertilizante","primalpeashooter":"Disparaervilha Primitiva","primalpotatomine":"Batatamina Primitiva","primalsunflower":"Girassol Primitivo","primalwallnut":"Noz-obstáculo Primitiva","puffshroom":"Soprogumelo","repeater":"Duplervilha","sapfling":"Lança-seiva","shadowshroom":"Sombragumelo","shrinkingviolet":"Violeta Encolhedora","snapdragon":"Boca-de-dragão","snowpea":"Gelervilha","spikerock":"Pedra-espinho","spikeweed":"Erva-espinho","splitpea":"Bidisparervilha","sporeshroom":"Esporogumelos","squash":"Esmagadora","stallia":"Atordália","starfruit":"Carambola","stunion":"Cebafão","sunbean":"Feijão Solar","sunflower":"Girassol","sunshroom":"Solargumelo","sweetpotato":"Batata-doce","tallnut":"Noz gigante","threepeater":"Triplervilha","thymewarp":"Cronotomilho","toadstool":"Rãgumelo","torchwood":"Tronco flamejante","twinsunflower":"Girassóis gêmeos","wallnut":"Noz-obstáculo","wintermelon":"Gelancia","xshot":"Nabolhadora"}},"it":{"z":{"tutorial":"Zombi ordinario","tutorial_armor1":"Zombi segnaletico","tutorial_armor2":"Zombi secchione","tutorial_imp":"Zombolino","modern_newspaper":"Zombi informato","modern_balloon":"Zombi aerostatico","modern_allstar":"Zombi fuoriclasse","modern_superfanimp":"Zombolino ultrà","tutorial_gargantuar":"Zombi orco","mummy":"Zombi mummia","mummy_armor1":"Mummia segnaletica","mummy_armor2":"Mummia secchiona","egypt_imp":"Zombolino mummia","ra":"Zombi Ra","camel_onehump":"Zombi cammello","explorer":"Zombi esploratore","tomb_raiser":"Zombi profanatore di tombe","pharaoh":"Zombi faraone","egypt_gargantuar":"Zombi orco mummificato","pirate":"Zombi pirata","pirate_armor1":"Pirata segnaletico","pirate_armor2":"Pirata secchione","swashbuckler":"Zombi cappa e spada","seagull":"Zombi gabbiano","barrelroller":"Zombi ruotabarile","cannon":"Sparazombolino","pirate_captain":"Zombi capitano pirata","pirate_gargantuar":"Zombi orco pirata","cowboy":"Zombi cowboy","cowboy_armor1":"Cowboy segnaletico","cowboy_armor2":"Cowboy secchione","piano":"Zombi pianista","poncho":"Zombi poncho","chicken_farmer":"Zombi polli da combattimento","west_bull":"Toro zombi","west_bullrider":"Zombi da rodeo","cowboy_gargantuar":"Zombi orco del Selvaggio west","future":"Zombi del futuro","future_armor1":"Zombi segnaletico del futuro","future_armor2":"Zombi secchione del futuro","future_jetpack":"Zombi jet pack","future_protector":"Zombi scudo","mech_cone":"Zombi robo-cono","football_mech":"Zombi mecca-football","future_gargantuar":"Zombi orco originario","dark":"Zombi villano","dark_armor1":"Villano segnaletico","dark_armor2":"Villano secchione","dark_armor3":"Zombi cavaliere","dark_juggler":"Zombi giullare","dark_wizard":"Zombi mago","dark_king":"Re Zombi","dark_imp":"Zombolino monaco","dark_imp_dragon":"Zombolino drago","dark_gargantuar":"Orco dei Secoli bui","beach":"Zombi Pompadour","beach_armor1":"Zombi segnaletico Pompadour","beach_armor2":"Zombi secchione Pompadour","beach_fem":"Zombi in bikini","beach_imp":"Zombolino sirena","beach_snorkel":"Zombi sommozzatore","beach_surfer":"Zombi surfista","beach_octopus":"Zombi poliparo","beach_fisherman":"Zombi pescatore","beach_gargantuar":"Zombi orco degli abissi","iceage":"Zombi cavernicolo","iceage_armor1":"Zombi segnaletico cavernicolo","iceage_armor2":"Zombi secchione cavernicolo","iceage_armor3":"Zombi testone","iceage_hunter":"Zombi cacciatore","iceage_dodo":"Zombi dodollerizzo","iceage_troglobite":"Troglobile","iceage_weaselhoarder":"Raccattadonnole","iceage_gargantuar":"Orco bradipo","lostcity":"Zombi avventuriero","lostcity_armor1":"Zombi avventuriero segnaletico","lostcity_armor2":"Zombi avventuriero secchione","lostcity_imp":"Zombolino Città perduta","lostcity_excavator":"Zombi scavatore","lostcity_jane":"Zombi parasole","lostcity_bug":"Zombi insetto","lostcity_impporter":"Facchino zombolino","lostcity_relichunter":"Zombi cacciatore di reliquie","lostcity_crystalskull":"Zombi teschio turchese","lostcity_gargantuar":"Zombi orco facchino","eighties":"Zombi neon","eighties_armor1":"Zombi segnaletico neon","eighties_armor2":"Zombi secchione neon","eighties_imp":"Zombolino punk","eighties_punk":"Zombi punk","eighties_glitter":"Zombi glitterato","eighties_mc":"Zom-B MC","eighties_breakdancer":"Zombi breakdance","eighties_arcade":"Zombi arcade","eighties_boombox":"Zombi stereo","eighties_gargantuar":"Orco capellone metallaro","dino":"Zombi giurassico","dino_armor1":"Zombi segnaletico giurassico","dino_armor2":"Zombi secchione giurassico","dino_armor3":"Fossiltesta giurassica","dino_imp":"Zombolino giurassico","dino_gargantuar":"Zombi orco giurassico"},"p":{"akee":"A.K.E.E.","banana":"Lanciabanane","bloominghearts":"Cuore in fiore","blover":"Trifogliatore","bonkchoy":"Cavolbotto","bowlingbulb":"Bulbo da bowling","cabbagepult":"Cavolpulta","cactus":"Cactus","celerystalker":"Sedano stalker","cherry_bomb":"Ciliegie esplosive","chilibean":"Fagiolotto","chomper":"Masticazombi","citron":"Cedro","coconutcannon":"Cannone sparacocco","coldsnapdragon":"Bocca di drago fredda","dandelion":"Dente di leone","dusklobber":"Alzatrice crepuscolare","electricblueberry":"Mirtillo elettrico","empea":"E.M.Pesca","endurian":"Durione","firepeashooter":"Sparasemi focosa","fumeshroom":"Fumporcino","garlic":"Aglio","ghostpepper":"Peperoncino fantasma","goldbloom":"Fiore d'oro","goldleaf":"Foglia d'oro","grapeshot":"Uva esplosiva","gravebuster":"Mangiatombe","grimrose":"Rosarcigna","guacodile":"Guacodrillo","holonut":"Infi-noce","homingthistle":"Cardo casalingo","hotpotato":"Tubero ardente","hurrikale":"Uracavolo","hypnoshroom":"Ipnofungo","iceburg":"Lattuga iceberg","imitater":"Clone","intensivecarrot":"Carota intensiva","jackolantern":"Jack O’ Lantern","jalapeno":"Jalapeño","kernelpult":"Chiccopulta","lavaguava":"Guava lava","lightningreed":"Canna fulminante","lilypad":"Foglia di ninfea","magnetshroom":"Calamifungo","magnifyinggrass":"Superba","melonpult":"Cocopulta","moonflower":"Fiore di luna","peanut":"Seme di noce","peapod":"Baccello","peashooter":"Sparasemi","perfumeshroom":"Profumporcino","phatbeet":"Barbanvedi","potatomine":"Tubero esplosivo","powerlily":"Ninfea guerriera","primalpeashooter":"Sparasemi cavernicola","primalpotatomine":"Tubero esplosivo cavernicolo","primalsunflower":"Girasole cavernicolo","primalwallnut":"Muro di noce cavernicolo","puffshroom":"Malporcino","repeater":"Super sparasemi","sapfling":"Lancialinfa","shadowshroom":"Ombraporcino","shrinkingviolet":"Viola restringente","snapdragon":"Bocca di drago","snowpea":"Sparabrina","spikerock":"Rovo di pietra","spikeweed":"Rovo","splitpea":"Sparasemi bidirezioni","sporeshroom":"Sporporcino","squash":"Schiacciazombi","stallia":"Dalia","starfruit":"Frutto a stella","stunion":"Pesticipolla","sunbean":"Fagiolo solare","sunflower":"Girasole","sunshroom":"Buonporcino","sweetpotato":"Patata dolce","tallnut":"Barriera di noce","threepeater":"Tripla sparasemi","thymewarp":"Timotrasportatore","toadstool":"Fungo-rospo","torchwood":"Tronco in fiamme","twinsunflower":"Girasoli gemelli","wallnut":"Muro di noce","wintermelon":"Cocomero invernale","xshot":"Rotorabaga"}}};
const I18N = {"Tierra con zombis":{"en":"Earth with zombies","fr":"Terre avec zombies","de":"Erde mit Zombies","pt":"Terra com zumbis","it":"Terra con zombi"},"Con césped":{"en":"Grass","fr":"Avec pelouse","de":"Mit Rasen","pt":"Com grama","it":"Con prato"},"Se desenrolla":{"en":"Rolls out","fr":"Se déroule","de":"Wird ausgerollt","pt":"Desenrola","it":"Si srotola"},"Tierra":{"en":"Bare earth","fr":"Terre","de":"Erde","pt":"Terra","it":"Terra"},"Césped de Tiempos modernos (filas donde se planta):":{"en":"Modern Day lawn (rows you can plant in):","fr":"Pelouse de Temps modernes (lignes où planter) :","de":"Rasen von Moderne (Reihen zum Bepflanzen):","pt":"Gramado de Vida Moderna (linhas onde se planta):","it":"Prato di Tempi moderni (righe in cui piantare):"},"Tiene que quedar al menos una fila con césped":{"en":"At least one row must keep its grass","fr":"Il doit rester au moins une ligne avec de la pelouse","de":"Mindestens eine Reihe muss Rasen haben","pt":"Pelo menos uma linha precisa ter grama","it":"Deve restare almeno una riga con il prato"},"Esta fila no tiene césped":{"en":"This row has no grass","fr":"Cette ligne n'a pas de pelouse","de":"Diese Reihe hat keinen Rasen","pt":"Esta linha não tem grama","it":"Questa riga non ha il prato"},"Antiguo Egipto":{"en":"Ancient Egypt","fr":"Égypte antique","de":"Altes Ägypten","pt":"Egito Antigo","it":"Antico Egitto"},"Mares piratas":{"en":"Pirate Seas","fr":"Mers pirates","de":"Die Piratensee","pt":"Mar dos Piratas","it":"Mari dei pirati"},"Salvaje Oeste":{"en":"Wild West","fr":"Far West","de":"Wilder Westen","pt":"Velho Oeste","it":"Selvaggio west"},"Cuevas congeladas":{"en":"Frostbite Caves","fr":"Grottes glaciaires","de":"Frostbeulen-Höhlen","pt":"Cavernas da Geladura","it":"Grotte congelate"},"Ciudad Perdida":{"en":"Lost City","fr":"Cité perdue","de":"Verlorene Stadt","pt":"Cidade Perdida","it":"Città perduta"},"Futuro lejano":{"en":"Far Future","fr":"Futur éloigné","de":"Die ferne Zukunft","pt":"Futuro Distante","it":"Futuro lontano"},"Edad Oscura":{"en":"Dark Ages","fr":"L'Âge des ténèbres","de":"Mittelalter","pt":"Idade das Trevas","it":"Secoli bui"},"Vueltacasete de neón":{"en":"Neon Mixtape Tour","fr":"Tournée Fluotonik","de":"Neon-Mixtape-Tour","pt":"Turnê Idade da Juba","it":"Neon Discomix Tour"},"Pantano del jurásico":{"en":"Jurassic Marsh","fr":"Jurassic Mare","de":"Jurassisches Moor","pt":"Pântano Jurássico","it":"Pantano giurassico"},"Playa de la gran ola":{"en":"Big Wave Beach","fr":"Plage des déferlantes","de":"Riesenwellen-Strand","pt":"Praia da Boa Onda","it":"Grande orda sulla spiaggia"},"Tiempos modernos":{"en":"Modern Day","fr":"Temps modernes","de":"Moderne","pt":"Vida Moderna","it":"Tempi moderni"},"Tormenta de arena":{"en":"Sandstorm","fr":"Tempête de sable ","de":"Sandsturm","pt":"Tempestade de areia","it":"Tempesta di sabbia"},"Incursión":{"en":"Raiding Party","fr":"Un groupe de maraudeurs ","de":"Überfall","pt":"Grupo invasor","it":"Abbordaggio"},"Enjambre de robots":{"en":"Bot Swarm","fr":"Essaim de robots ","de":"Roboterschwarm","pt":"Enxame de Insetobôs","it":"Sciame robotico"},"Lluvia de paracaídas":{"en":"Parachute Rain","fr":"Pluie de parachutes ","de":"Es regnet Fallschirme","pt":"Chuva de paraquedas","it":"Pioggia di paracaduti"},"Bombas solares":{"en":"Sun Bombs","fr":"Bombes solaires","de":"Sonnenbomben","pt":"Bombas Solares","it":"Bombe solari"},"Sandbox Editor":{"en":"Sandbox Editor","fr":"Éditeur Sandbox","de":"Sandbox-Editor","pt":"Editor Sandbox","it":"Editor Sandbox"},"Conectando con PvZ2...":{"en":"Connecting to PvZ2...","fr":"Connexion à PvZ2...","de":"Verbinde mit PvZ2...","pt":"Conectando ao PvZ2...","it":"Connessione a PvZ2..."},"Música: Patrice Scott Jr.":{"en":"Music: Patrice Scott Jr.","fr":"Musique : Patrice Scott Jr.","de":"Musik: Patrice Scott Jr.","pt":"Música: Patrice Scott Jr.","it":"Musica: Patrice Scott Jr."},"Cargar":{"en":"Open","fr":"Ouvrir","de":"Öffnen","pt":"Abrir","it":"Apri"},"Guardar":{"en":"Save","fr":"Enregistrer","de":"Speichern","pt":"Salvar","it":"Salva"},"Probar en el juego":{"en":"Play in game","fr":"Jouer en jeu","de":"Im Spiel testen","pt":"Jogar no jogo","it":"Prova nel gioco"},"Oleadas":{"en":"Waves","fr":"Vagues","de":"Wellen","pt":"Ondas","it":"Ondate"},"Jardín":{"en":"Lawn","fr":"Pelouse","de":"Rasen","pt":"Gramado","it":"Prato"},"Reglas y retos":{"en":"Rules & challenges","fr":"Règles et défis","de":"Regeln & Herausforderungen","pt":"Regras e desafios","it":"Regole e sfide"},"Ajustes del nivel":{"en":"Level settings","fr":"Réglages du niveau","de":"Level-Einstellungen","pt":"Ajustes do nível","it":"Impostazioni livello"},"Nombre del nivel":{"en":"Level name","fr":"Nom du niveau","de":"Levelname","pt":"Nome do nível","it":"Nome del livello"},"Descripción":{"en":"Description","fr":"Description","de":"Beschreibung","pt":"Descrição","it":"Descrizione"},"Mundo / Escenario":{"en":"World / stage","fr":"Monde / décor","de":"Welt / Kulisse","pt":"Mundo / cenário","it":"Mondo / scenario"},"Modo de juego":{"en":"Game mode","fr":"Mode de jeu","de":"Spielmodus","pt":"Modo de jogo","it":"Modalità"},"Normal (cae sol del cielo)":{"en":"Normal (sun falls from the sky)","fr":"Normal (le soleil tombe du ciel)","de":"Normal (Sonne fällt vom Himmel)","pt":"Normal (o sol cai do céu)","it":"Normale (il sole cade dal cielo)"},"Cinta transportadora":{"en":"Conveyor belt","fr":"Tapis roulant","de":"Förderband","pt":"Esteira","it":"Nastro trasportatore"},"Sol inicial":{"en":"Starting sun","fr":"Soleil de départ","de":"Start-Sonne","pt":"Sol inicial","it":"Sole iniziale"},"Cortadoras de césped":{"en":"Lawn mowers","fr":"Tondeuses à gazon","de":"Rasenmäher","pt":"Cortadores de grama","it":"Tosaerba"},"Banderas":{"en":"Flags","fr":"Drapeaux","de":"Flaggen","pt":"Bandeiras","it":"Bandiere"},"Oleadas / bandera":{"en":"Waves per flag","fr":"Vagues par drapeau","de":"Wellen pro Flagge","pt":"Ondas por bandeira","it":"Ondate per bandiera"},"Oleadas (":{"en":"Waves (","fr":"Vagues (","de":"Wellen (","pt":"Ondas (","it":"Ondate ("},"Generar":{"en":"Generate","fr":"Générer","de":"Erzeugen","pt":"Gerar","it":"Genera"},"Oleada":{"en":"Wave","fr":"Vague","de":"Welle","pt":"Onda","it":"Ondata"},"Duplicar":{"en":"Duplicate","fr":"Dupliquer","de":"Duplizieren","pt":"Duplicar","it":"Duplica"},"Limpiar":{"en":"Clear","fr":"Vider","de":"Leeren","pt":"Limpar","it":"Svuota"},"Eliminar":{"en":"Delete","fr":"Supprimer","de":"Löschen","pt":"Excluir","it":"Elimina"},"Zombis de esta oleada":{"en":"Zombies in this wave","fr":"Zombies de cette vague","de":"Zombies dieser Welle","pt":"Zumbis desta onda","it":"Zombi di questa ondata"},"Añadir zombi específico":{"en":"Add a zombie","fr":"Ajouter un zombie","de":"Zombie hinzufügen","pt":"Adicionar zumbi","it":"Aggiungi zombi"},"Todos los mundos":{"en":"All worlds","fr":"Tous les mondes","de":"Alle Welten","pt":"Todos os mundos","it":"Tutti i mondi"},"Básicos / Modernos":{"en":"Basic / Modern Day","fr":"Base / Temps modernes","de":"Einfach / Moderne","pt":"Básicos / Vida Moderna","it":"Base / Tempi moderni"},"Eventos especiales en esta oleada":{"en":"Special events in this wave","fr":"Événements de cette vague","de":"Ereignisse dieser Welle","pt":"Eventos desta onda","it":"Eventi di questa ondata"},"Portal temporal":{"en":"Time portal","fr":"Portail temporel","de":"Zeitportal","pt":"Portal do tempo","it":"Portale temporale"},"Dinosaurio":{"en":"Dinosaur","fr":"Dinosaure","de":"Dinosaurier","pt":"Dinossauro","it":"Dinosauro"},"Cambio de marea":{"en":"Tide change","fr":"Changement de marée","de":"Gezeitenwechsel","pt":"Mudança de maré","it":"Cambio di marea"},"Cambiar música (Neón)":{"en":"Change music (Neon)","fr":"Changer de musique (néon)","de":"Musik wechseln (Neon)","pt":"Trocar música (neon)","it":"Cambia musica (neon)"},"Añadir":{"en":"Add","fr":"Ajouter","de":"Hinzufügen","pt":"Adicionar","it":"Aggiungi"},"Pinceles de casillas":{"en":"Tile brushes","fr":"Pinceaux de cases","de":"Feld-Pinsel","pt":"Pincéis de casas","it":"Pennelli caselle"},"Vaciar":{"en":"Clear","fr":"Vider","de":"Leeren","pt":"Esvaziar","it":"Svuota"},"Básico":{"en":"Basic","fr":"Base","de":"Grundlegend","pt":"Básico","it":"Base"},"Borrador":{"en":"Eraser","fr":"Gomme","de":"Radierer","pt":"Borracha","it":"Gomma"},"Lápidas":{"en":"Gravestones","fr":"Tombes","de":"Grabsteine","pt":"Lápides","it":"Lapidi"},"Egipto":{"en":"Egypt","fr":"Égypte","de":"Ägypten","pt":"Egito","it":"Egitto"},"Casillas especiales":{"en":"Special tiles","fr":"Cases spéciales","de":"Spezialfelder","pt":"Casas especiais","it":"Caselle speciali"},"Casilla de oro":{"en":"Gold tile","fr":"Case dorée","de":"Gold-Feld","pt":"Quadrado dourado","it":"Zolla d'oro"},"Hielo arriba":{"en":"Ice slider up","fr":"Glissière vers le haut","de":"Eisrutsche hoch","pt":"Gelo para cima","it":"Ghiaccio su"},"Hielo abajo":{"en":"Ice slider down","fr":"Glissière vers le bas","de":"Eisrutsche runter","pt":"Gelo para baixo","it":"Ghiaccio giù"},"Poción de velocidad":{"en":"Speed potion","fr":"Potion de vitesse","de":"Tempotrank","pt":"Poção de velocidade","it":"Pozione velocità"},"Poción de dureza":{"en":"Toughness potion","fr":"Potion de résistance","de":"Härtetrank","pt":"Poção de resistência","it":"Pozione resistenza"},"Trampa de fuego":{"en":"Fire trap","fr":"Piège de feu","de":"Feuerfalle","pt":"Armadilha de fogo","it":"Trappola di fuoco"},"Trampa de roca":{"en":"Boulder trap","fr":"Piège à rocher","de":"Felsfalle","pt":"Armadilha de pedra","it":"Trappola di roccia"},"Casillas potenciadoras":{"en":"Power tiles","fr":"Cases de puissance","de":"Power-Felder","pt":"Quadrados do Poder","it":"Zolle poderose"},"Potenciadora verde":{"en":"Green power tile","fr":"Case de puissance verte","de":"Grünes Power-Feld","pt":"Quadrado do Poder verde","it":"Zolla poderosa verde"},"Potenciadora roja":{"en":"Red power tile","fr":"Case de puissance rouge","de":"Rotes Power-Feld","pt":"Quadrado do Poder vermelho","it":"Zolla poderosa rossa"},"Potenciadora azul":{"en":"Blue power tile","fr":"Case de puissance bleue","de":"Blaues Power-Feld","pt":"Quadrado do Poder azul","it":"Zolla poderosa blu"},"Potenciadora amarilla":{"en":"Yellow power tile","fr":"Case de puissance jaune","de":"Gelbes Power-Feld","pt":"Quadrado do Poder amarelo","it":"Zolla poderosa gialla"},"Planta pre-colocada":{"en":"Pre-placed plant","fr":"Plante déjà posée","de":"Vorgesetzte Pflanze","pt":"Planta já plantada","it":"Pianta già piantata"},"Pintar planta en casilla":{"en":"Paint plant on tile","fr":"Poser la plante","de":"Pflanze setzen","pt":"Pintar planta na casa","it":"Metti pianta"},"Congelada en hielo":{"en":"Frozen in ice","fr":"Prise dans la glace","de":"Im Eis gefroren","pt":"Congelada no gelo","it":"Congelata nel ghiaccio"},"Tablero del jardín (9 columnas × 5 filas)":{"en":"Lawn (9 columns × 5 rows)","fr":"Pelouse (9 colonnes × 5 lignes)","de":"Rasen (9 Spalten × 5 Reihen)","pt":"Gramado (9 colunas × 5 linhas)","it":"Prato (9 colonne × 5 righe)"},"Clic o arrastra para pintar · Clic derecho borra":{"en":"Click or drag to paint · Right-click erases","fr":"Clic ou glisser pour peindre · Clic droit efface","de":"Klicken oder ziehen zum Malen · Rechtsklick löscht","pt":"Clique ou arraste para pintar · Botão direito apaga","it":"Clic o trascina per dipingere · Clic destro cancella"},"Fila 1":{"en":"Row 1","fr":"Ligne 1","de":"Reihe 1","pt":"Linha 1","it":"Riga 1"},"Fila 2":{"en":"Row 2","fr":"Ligne 2","de":"Reihe 2","pt":"Linha 2","it":"Riga 2"},"Fila 3":{"en":"Row 3","fr":"Ligne 3","de":"Reihe 3","pt":"Linha 3","it":"Riga 3"},"Fila 4":{"en":"Row 4","fr":"Ligne 4","de":"Reihe 4","pt":"Linha 4","it":"Riga 4"},"Fila 5":{"en":"Row 5","fr":"Ligne 5","de":"Reihe 5","pt":"Linha 5","it":"Riga 5"},"Modificadores de partida":{"en":"Level modifiers","fr":"Modificateurs de partie","de":"Spielmodifikatoren","pt":"Modificadores","it":"Modificatori"},"Restablecer":{"en":"Reset","fr":"Réinitialiser","de":"Zurücksetzen","pt":"Redefinir","it":"Ripristina"},"Aparecen pociones de velocidad y dureza periódicamente en el jardín.":{"en":"Speed and toughness potions keep appearing on the lawn.","fr":"Des potions de vitesse et de résistance apparaissent sur la pelouse.","de":"Tempo- und Härtetränke erscheinen regelmäßig auf dem Rasen.","pt":"Poções de velocidade e resistência aparecem no gramado de tempos em tempos.","it":"Pozioni di velocità e resistenza compaiono sul prato di tanto in tanto."},"Iniciales:":{"en":"Starting:","fr":"Au départ :","de":"Anfangs:","pt":"Iniciais:","it":"Iniziali:"},"Máx.:":{"en":"Max:","fr":"Max. :","de":"Max.:","pt":"Máx.:","it":"Max:"},"Cada (seg):":{"en":"Every (s):","fr":"Toutes les (s) :","de":"Alle (s):","pt":"A cada (s):","it":"Ogni (s):"},"El sol que cae del cielo llega cargado y explota si lo tocas mientras está morado.":{"en":"Falling sun comes charged and explodes if you tap it while it is purple.","fr":"Le soleil qui tombe est chargé et explose si vous le touchez quand il est violet.","de":"Fallende Sonne ist geladen und explodiert, wenn du sie antippst, solange sie lila ist.","pt":"O sol que cai vem carregado e explode se você tocar enquanto estiver roxo.","it":"Il sole che cade è carico ed esplode se lo tocchi mentre è viola."},"Cinta transportadora (":{"en":"Conveyor belt (","fr":"Tapis roulant (","de":"Förderband (","pt":"Esteira (","it":"Nastro trasportatore ("},"plantas)":{"en":"plants)","fr":"plantes)","de":"Pflanzen)","pt":"plantas)","it":"piante)"},"Activa el modo \"Cinta transportadora\" en Ajustes del nivel y elige qué plantas salen y con qué frecuencia.":{"en":"Turns on \"Conveyor belt\" in Level settings; choose which plants come and how often.","fr":"Active le mode « Tapis roulant » dans Réglages du niveau ; choisissez les plantes et leur fréquence.","de":"Schaltet „Förderband“ in den Level-Einstellungen ein; wähle Pflanzen und Häufigkeit.","pt":"Ativa o modo \"Esteira\" em Ajustes do nível; escolha quais plantas vêm e com que frequência.","it":"Attiva \"Nastro trasportatore\" nelle impostazioni; scegli quali piante arrivano e quanto spesso."},"Usar cinta":{"en":"Use belt","fr":"Utiliser le tapis","de":"Band nutzen","pt":"Usar esteira","it":"Usa nastro"},"Velocidad cinta:":{"en":"Belt speed:","fr":"Vitesse du tapis :","de":"Bandtempo:","pt":"Velocidade da esteira:","it":"Velocità nastro:"},"Añadir planta:":{"en":"Add plant:","fr":"Ajouter une plante :","de":"Pflanze hinzufügen:","pt":"Adicionar planta:","it":"Aggiungi pianta:"},"Plantas forzadas (":{"en":"Locked-in plants (","fr":"Plantes imposées (","de":"Feste Pflanzen (","pt":"Plantas fixas (","it":"Piante imposte ("},"Fija plantas en el banco de semillas (o bloquea la selección para jugar solo con ellas).":{"en":"Puts plants in the seed bank (or locks the choice so you play with only these).","fr":"Place des plantes dans la réserve de graines (ou bloque le choix pour ne jouer qu'avec elles).","de":"Legt Pflanzen in die Samenbank (oder sperrt die Auswahl, sodass nur sie spielbar sind).","pt":"Coloca plantas no banco de sementes (ou trava a escolha para jogar só com elas).","it":"Mette piante nella riserva di semi (o blocca la scelta per giocare solo con quelle)."},"Selección:":{"en":"Choice:","fr":"Choix :","de":"Auswahl:","pt":"Seleção:","it":"Scelta:"},"Forzar estas y elegir el resto":{"en":"These, then pick the rest","fr":"Celles-ci, puis choisir le reste","de":"Diese, Rest selbst wählen","pt":"Estas e escolher o resto","it":"Queste, poi scegli il resto"},"Solo estas plantas (sin selector)":{"en":"Only these plants (no seed chooser)","fr":"Seulement ces plantes (sans choix)","de":"Nur diese Pflanzen (ohne Auswahl)","pt":"Só estas plantas (sem seleção)","it":"Solo queste piante (senza scelta)"},"Plantas bloqueadas (":{"en":"Banned plants (","fr":"Plantes interdites (","de":"Verbotene Pflanzen (","pt":"Plantas proibidas (","it":"Piante vietate ("},"Las plantas marcadas en rojo no se podrán elegir en el banco de semillas.":{"en":"Plants marked in red can't be picked for the seed bank.","fr":"Les plantes en rouge ne pourront pas être choisies.","de":"Rot markierte Pflanzen können nicht gewählt werden.","pt":"As plantas em vermelho não poderão ser escolhidas.","it":"Le piante in rosso non si potranno scegliere."},"Sin sol":{"en":"No sun plants","fr":"Sans soleil","de":"Ohne Sonne","pt":"Sem sol","it":"Senza sole"},"Retos y condiciones de derrota":{"en":"Challenges and lose conditions","fr":"Défis et conditions de défaite","de":"Herausforderungen und Niederlagen","pt":"Desafios e condições de derrota","it":"Sfide e condizioni di sconfitta"},"No perder más de X plantas":{"en":"Don't lose more than X plants","fr":"Ne pas perdre plus de X plantes","de":"Nicht mehr als X Pflanzen verlieren","pt":"Não perder mais de X plantas","it":"Non perdere più di X piante"},"Pierdes si mueren más plantas que el máximo indicado.":{"en":"You lose if more plants die than the maximum.","fr":"Vous perdez si plus de plantes meurent que le maximum.","de":"Du verlierst, wenn mehr Pflanzen sterben als erlaubt.","pt":"Você perde se morrerem mais plantas que o máximo.","it":"Perdi se muoiono più piante del massimo."},"Máx. perdidas:":{"en":"Max lost:","fr":"Pertes max. :","de":"Max. verloren:","pt":"Máx. perdidas:","it":"Max perse:"},"Límite de plantas simultáneas":{"en":"Plant limit on the lawn","fr":"Limite de plantes en même temps","de":"Pflanzenlimit gleichzeitig","pt":"Limite de plantas ao mesmo tempo","it":"Limite di piante insieme"},"No puedes tener más de X plantas a la vez en el tablero.":{"en":"You can't have more than X plants on the lawn at once.","fr":"Pas plus de X plantes à la fois sur la pelouse.","de":"Nicht mehr als X Pflanzen gleichzeitig auf dem Rasen.","pt":"Não pode ter mais de X plantas ao mesmo tempo no gramado.","it":"Non puoi avere più di X piante insieme sul prato."},"Máx. plantas:":{"en":"Max plants:","fr":"Plantes max. :","de":"Max. Pflanzen:","pt":"Máx. plantas:","it":"Max piante:"},"Producir al menos X sol":{"en":"Produce at least X sun","fr":"Produire au moins X soleil","de":"Mindestens X Sonne erzeugen","pt":"Produzir pelo menos X de sol","it":"Produrre almeno X sole"},"Debes generar esa cantidad total de sol antes de acabar el nivel.":{"en":"You must produce that much sun before the level ends.","fr":"Vous devez produire autant de soleil avant la fin du niveau.","de":"Du musst so viel Sonne erzeugen, bevor das Level endet.","pt":"Você deve gerar esse total de sol antes do fim do nível.","it":"Devi produrre tanto sole prima della fine del livello."},"Objetivo de sol:":{"en":"Sun goal:","fr":"Objectif de soleil :","de":"Sonnenziel:","pt":"Meta de sol:","it":"Obiettivo sole:"},"No gastar más de X sol":{"en":"Don't spend more than X sun","fr":"Ne pas dépenser plus de X soleil","de":"Nicht mehr als X Sonne ausgeben","pt":"Não gastar mais de X de sol","it":"Non spendere più di X sole"},"Tope total de sol que puedes gastar durante toda la partida.":{"en":"Total sun you may spend in the whole level.","fr":"Total de soleil que vous pouvez dépenser dans le niveau.","de":"Gesamte Sonne, die du im Level ausgeben darfst.","pt":"Total de sol que você pode gastar no nível inteiro.","it":"Sole totale che puoi spendere nel livello."},"Máx. sol gastado:":{"en":"Max sun spent:","fr":"Soleil dépensé max. :","de":"Max. Sonne ausgegeben:","pt":"Máx. sol gasto:","it":"Max sole speso:"},"No gastar sol durante X segundos":{"en":"Spend no sun for X seconds","fr":"Aucun soleil pendant X secondes","de":"X Sekunden keine Sonne ausgeben","pt":"Não gastar sol por X segundos","it":"Niente sole per X secondi"},"Debes aguantar ese tiempo seguido sin plantar nada que cueste sol.":{"en":"Hold out that long without planting anything that costs sun.","fr":"Tenez ce temps sans planter quoi que ce soit qui coûte du soleil.","de":"Halte so lange durch, ohne etwas zu pflanzen, das Sonne kostet.","pt":"Aguente esse tempo sem plantar nada que custe sol.","it":"Resisti per quel tempo senza piantare niente che costi sole."},"Segundos:":{"en":"Seconds:","fr":"Secondes :","de":"Sekunden:","pt":"Segundos:","it":"Secondi:"},"No perder ninguna cortadora de césped":{"en":"Don't lose any lawn mower","fr":"Ne perdre aucune tondeuse","de":"Keinen Rasenmäher verlieren","pt":"Não perder nenhum cortador de grama","it":"Non perdere nessun tosaerba"},"Pierdes en cuanto se active una cortadora de césped.":{"en":"You lose as soon as a lawn mower goes off.","fr":"Vous perdez dès qu'une tondeuse se déclenche.","de":"Du verlierst, sobald ein Rasenmäher losfährt.","pt":"Você perde assim que um cortador de grama for ativado.","it":"Perdi appena parte un tosaerba."},"JSON del nivel (compatible con PvZ2)":{"en":"Level JSON (PvZ2 format)","fr":"JSON du niveau (format PvZ2)","de":"Level-JSON (PvZ2-Format)","pt":"JSON do nível (formato PvZ2)","it":"JSON del livello (formato PvZ2)"},"Copiar":{"en":"Copy","fr":"Copier","de":"Kopieren","pt":"Copiar","it":"Copia"},"Importar desde texto":{"en":"Import from text","fr":"Importer le texte","de":"Aus Text importieren","pt":"Importar do texto","it":"Importa dal testo"},"Cerrar":{"en":"Close","fr":"Fermer","de":"Schließen","pt":"Fechar","it":"Chiudi"},"Cargar nivel .json":{"en":"Open a .json level","fr":"Ouvrir un niveau .json","de":".json-Level öffnen","pt":"Abrir nível .json","it":"Apri livello .json"},"Abrir archivo del PC":{"en":"Open file from PC","fr":"Ouvrir un fichier du PC","de":"Datei vom PC öffnen","pt":"Abrir arquivo do PC","it":"Apri file dal PC"},"Música de fondo del editor (clic para reproducir/pausar)":{"en":"Editor background music (click to play/pause)","fr":"Musique de l'éditeur (clic pour lire/pause)","de":"Editor-Musik (Klick: Abspielen/Pause)","pt":"Música do editor (clique para tocar/pausar)","it":"Musica dell'editor (clic per play/pausa)"},"Cambiar tema claro/oscuro":{"en":"Light/dark theme","fr":"Thème clair/sombre","de":"Helles/dunkles Design","pt":"Tema claro/escuro","it":"Tema chiaro/scuro"},"Generar oleadas automáticamente":{"en":"Generate waves automatically","fr":"Générer les vagues automatiquement","de":"Wellen automatisch erzeugen","pt":"Gerar ondas automaticamente","it":"Genera ondate automaticamente"},"Añadir oleada":{"en":"Add wave","fr":"Ajouter une vague","de":"Welle hinzufügen","pt":"Adicionar onda","it":"Aggiungi ondata"},"Subir oleada":{"en":"Move wave up","fr":"Monter la vague","de":"Welle nach oben","pt":"Subir onda","it":"Sposta su"},"Bajar oleada":{"en":"Move wave down","fr":"Descendre la vague","de":"Welle nach unten","pt":"Descer onda","it":"Sposta giù"},"Buscar zombi (ej. Zombistein, Pianista, Mago...)":{"en":"Search zombies (e.g. Gargantuar, Pianist, Wizard...)","fr":"Chercher un zombie (ex. Gargantua, Pianiste, Sorcier...)","de":"Zombie suchen (z. B. Gargantua, Pianist, Zauberer...)","pt":"Buscar zumbi (ex. Devorador, Pianista, Mago...)","it":"Cerca zombi (es. Zombi orco, Pianista, Mago...)"},"Buscar planta...":{"en":"Search a plant...","fr":"Chercher une plante...","de":"Pflanze suchen...","pt":"Buscar planta...","it":"Cerca una pianta..."},"Buscar planta para forzar...":{"en":"Search a plant to lock in...","fr":"Chercher une plante à imposer...","de":"Pflanze zum Festlegen suchen...","pt":"Buscar planta para fixar...","it":"Cerca una pianta da imporre..."},"Buscar planta para bloquear...":{"en":"Search a plant to ban...","fr":"Chercher une plante à interdire...","de":"Pflanze zum Verbieten suchen...","pt":"Buscar planta para proibir...","it":"Cerca una pianta da vietare..."},"Lápida Egipto":{"en":"Egypt grave","fr":"Tombe Égypte","de":"Grab Ägypten","pt":"Lápide Egito","it":"Lapide Egitto"},"Lápida Oscura":{"en":"Dark Ages grave","fr":"Tombe ténèbres","de":"Grab Mittelalter","pt":"Lápide Trevas","it":"Lapide Secoli bui"},"Oro":{"en":"Gold","fr":"Or","de":"Gold","pt":"Ouro","it":"Oro"},"Hielo ↑":{"en":"Ice ↑","fr":"Glace ↑","de":"Eis ↑","pt":"Gelo ↑","it":"Ghiaccio ↑"},"Hielo ↓":{"en":"Ice ↓","fr":"Glace ↓","de":"Eis ↓","pt":"Gelo ↓","it":"Ghiaccio ↓"},"Poción Vel.":{"en":"Speed","fr":"Vitesse","de":"Tempo","pt":"Veloc.","it":"Velocità"},"Poción Dur.":{"en":"Tough","fr":"Résist.","de":"Härte","pt":"Resist.","it":"Resist."},"Fuego":{"en":"Fire","fr":"Feu","de":"Feuer","pt":"Fogo","it":"Fuoco"},"Roca":{"en":"Boulder","fr":"Rocher","de":"Fels","pt":"Pedra","it":"Roccia"},"Vía":{"en":"Track","fr":"Rail","de":"Gleis","pt":"Trilho","it":"Binario"},"(hielo)":{"en":"(ice)","fr":"(glace)","de":"(Eis)","pt":"(gelo)","it":"(ghiaccio)"},"Mi Nivel Sandbox":{"en":"My Sandbox Level","fr":"Mon niveau Sandbox","de":"Mein Sandbox-Level","pt":"Meu nível Sandbox","it":"Il mio livello Sandbox"},"Nivel Cargado":{"en":"Loaded level","fr":"Niveau chargé","de":"Geladenes Level","pt":"Nível carregado","it":"Livello caricato"},"Cinta transportadora activada. Elige sus plantas en Reglas y retos.":{"en":"Conveyor belt on. Pick its plants in Rules & challenges.","fr":"Tapis roulant activé. Choisissez ses plantes dans Règles et défis.","de":"Förderband an. Wähle die Pflanzen unter Regeln & Herausforderungen.","pt":"Esteira ativada. Escolha as plantas em Regras e desafios.","it":"Nastro attivato. Scegli le piante in Regole e sfide."},"Modo cambiado a Cinta transportadora":{"en":"Mode set to Conveyor belt","fr":"Mode changé : Tapis roulant","de":"Modus: Förderband","pt":"Modo alterado para Esteira","it":"Modalità: nastro trasportatore"},"Peso / frecuencia":{"en":"Weight / frequency","fr":"Poids / fréquence","de":"Gewicht / Häufigkeit","pt":"Peso / frequência","it":"Peso / frequenza"},"Máximo 8 plantas forzadas":{"en":"8 locked-in plants at most","fr":"8 plantes imposées au maximum","de":"Höchstens 8 feste Pflanzen","pt":"No máximo 8 plantas fixas","it":"Al massimo 8 piante imposte"},"Fija":{"en":"Locked","fr":"Imposée","de":"Fest","pt":"Fixa","it":"Imposta"},"Productoras de sol bloqueadas":{"en":"Sun producers banned","fr":"Producteurs de soleil interdits","de":"Sonnenproduzenten verboten","pt":"Produtoras de sol proibidas","it":"Produttori di sole vietati"},"Bloqueada":{"en":"Banned","fr":"Interdite","de":"Verboten","pt":"Proibida","it":"Vietata"},"Modificadores restablecidos":{"en":"Modifiers reset","fr":"Modificateurs réinitialisés","de":"Modifikatoren zurückgesetzt","pt":"Modificadores redefinidos","it":"Modificatori ripristinati"},"Tablero 9×5 limpiado":{"en":"Lawn cleared","fr":"Pelouse vidée","de":"Rasen geleert","pt":"Gramado limpo","it":"Prato svuotato"},"El nivel necesita al menos 1 oleada":{"en":"The level needs at least 1 wave","fr":"Le niveau doit avoir au moins 1 vague","de":"Das Level braucht mindestens 1 Welle","pt":"O nível precisa de pelo menos 1 onda","it":"Il livello ha bisogno di almeno 1 ondata"},"Oleadas generadas según el mundo elegido":{"en":"Waves generated for the chosen world","fr":"Vagues générées pour le monde choisi","de":"Wellen für die gewählte Welt erzeugt","pt":"Ondas geradas para o mundo escolhido","it":"Ondate generate per il mondo scelto"},"JSON sin array objects":{"en":"JSON has no \"objects\" array","fr":"JSON sans tableau \"objects\"","de":"JSON ohne \"objects\"-Array","pt":"JSON sem array \"objects\"","it":"JSON senza array \"objects\""},"No contiene LevelDefinition":{"en":"No LevelDefinition in it","fr":"Aucun LevelDefinition","de":"Keine LevelDefinition enthalten","pt":"Não contém LevelDefinition","it":"Nessun LevelDefinition"},"Quitar":{"en":"Remove","fr":"Retirer","de":"Entfernen","pt":"Remover","it":"Rimuovi"},"Balada":{"en":"Ballad","fr":"Ballade","de":"Ballade","pt":"Balada","it":"Ballata"},"Desconectado de PvZ2":{"en":"Not connected to PvZ2","fr":"Déconnecté de PvZ2","de":"Nicht mit PvZ2 verbunden","pt":"Desconectado do PvZ2","it":"Non connesso a PvZ2"},"No se pudo lanzar el nivel":{"en":"Couldn't start the level","fr":"Impossible de lancer le niveau","de":"Level konnte nicht gestartet werden","pt":"Não foi possível iniciar o nível","it":"Impossibile avviare il livello"},"No se pudo conectar con PvZ2":{"en":"Couldn't reach PvZ2","fr":"Impossible de joindre PvZ2","de":"PvZ2 nicht erreichbar","pt":"Não foi possível conectar ao PvZ2","it":"Impossibile raggiungere PvZ2"},"Error al guardar":{"en":"Couldn't save","fr":"Échec de l'enregistrement","de":"Speichern fehlgeschlagen","pt":"Erro ao salvar","it":"Salvataggio non riuscito"},"Error de conexión al guardar":{"en":"Connection error while saving","fr":"Erreur de connexion à l'enregistrement","de":"Verbindungsfehler beim Speichern","pt":"Erro de conexão ao salvar","it":"Errore di connessione nel salvataggio"},"JSON copiado al portapapeles":{"en":"JSON copied","fr":"JSON copié","de":"JSON kopiert","pt":"JSON copiado","it":"JSON copiato"},"Nivel importado al editor":{"en":"Level imported","fr":"Niveau importé","de":"Level importiert","pt":"Nível importado","it":"Livello importato"},"Abre el mapa de mundos en PvZ2 primero":{"en":"Open the world map in PvZ2 first","fr":"Ouvrez d'abord la carte du monde dans PvZ2","de":"Öffne zuerst die Weltkarte in PvZ2","pt":"Abra o mapa de mundos no PvZ2 primeiro","it":"Apri prima la mappa del mondo in PvZ2"},"No se pudo escribir el archivo":{"en":"Couldn't write the file","fr":"Impossible d'écrire le fichier","de":"Datei konnte nicht geschrieben werden","pt":"Não foi possível gravar o arquivo","it":"Impossibile scrivere il file"},"Sin plantas en la cinta. Añade al menos una arriba.":{"en":"No plants on the belt yet. Add at least one above.","fr":"Aucune plante sur le tapis. Ajoutez-en au moins une.","de":"Keine Pflanzen auf dem Band. Füge oben mindestens eine hinzu.","pt":"Nenhuma planta na esteira. Adicione pelo menos uma acima.","it":"Nessuna pianta sul nastro. Aggiungine almeno una sopra."},"Sin zombis todavía. Haz clic en cualquier zombi del catálogo de abajo para añadirlo.":{"en":"No zombies yet. Click any zombie in the list below to add it.","fr":"Pas encore de zombies. Cliquez sur un zombie de la liste ci-dessous.","de":"Noch keine Zombies. Klicke unten auf einen Zombie, um ihn hinzuzufügen.","pt":"Nenhum zumbi ainda. Clique em um zumbi da lista abaixo para adicioná-lo.","it":"Ancora nessuno zombi. Clicca uno zombi qui sotto per aggiungerlo."},"Fila aleatoria":{"en":"Random row","fr":"Ligne au hasard","de":"Zufällige Reihe","pt":"Linha aleatória","it":"Riga casuale"},"Fila 1 (arriba)":{"en":"Row 1 (top)","fr":"Ligne 1 (haut)","de":"Reihe 1 (oben)","pt":"Linha 1 (topo)","it":"Riga 1 (in alto)"},"Fila 3 (centro)":{"en":"Row 3 (middle)","fr":"Ligne 3 (milieu)","de":"Reihe 3 (Mitte)","pt":"Linha 3 (meio)","it":"Riga 3 (centro)"},"Fila 5 (abajo)":{"en":"Row 5 (bottom)","fr":"Ligne 5 (bas)","de":"Reihe 5 (unten)","pt":"Linha 5 (baixo)","it":"Riga 5 (in basso)"},"Sin eventos especiales en esta oleada.":{"en":"No special events in this wave.","fr":"Aucun événement dans cette vague.","de":"Keine Ereignisse in dieser Welle.","pt":"Nenhum evento nesta onda.","it":"Nessun evento in questa ondata."},"Zombi:":{"en":"Zombie:","fr":"Zombie :","de":"Zombie:","pt":"Zumbi:","it":"Zombi:"},"Cant:":{"en":"Qty:","fr":"Qté :","de":"Anz.:","pt":"Qtd:","it":"Q.tà:"},"Espadachines:":{"en":"Swashbucklers:","fr":"Bretteurs :","de":"Säbelrassler:","pt":"Espadachins:","it":"Spadaccini:"},"Cantidad:":{"en":"Amount:","fr":"Nombre :","de":"Anzahl:","pt":"Quantidade:","it":"Quantità:"},"Tipo:":{"en":"Type:","fr":"Type :","de":"Typ:","pt":"Tipo:","it":"Tipo:"},"Col:":{"en":"Col:","fr":"Col. :","de":"Sp.:","pt":"Col:","it":"Col:"},"Fila:":{"en":"Row:","fr":"Ligne :","de":"Reihe:","pt":"Linha:","it":"Riga:"},"Columna agua (0–9):":{"en":"Water column (0–9):","fr":"Colonne d'eau (0–9) :","de":"Wasserspalte (0–9):","pt":"Coluna da água (0–9):","it":"Colonna acqua (0–9):"},"Pista:":{"en":"Track:","fr":"Piste :","de":"Titel:","pt":"Faixa:","it":"Brano:"},"Oleada {n}":{"en":"Wave {n}","fr":"Vague {n}","de":"Welle {n}","pt":"Onda {n}","it":"Ondata {n}"},"Bandera {n}":{"en":"Flag {n}","fr":"Drapeau {n}","de":"Flagge {n}","pt":"Bandeira {n}","it":"Bandiera {n}"},"Oleada {n} · bandera {f}":{"en":"Wave {n} · flag {f}","fr":"Vague {n} · drapeau {f}","de":"Welle {n} · Flagge {f}","pt":"Onda {n} · bandeira {f}","it":"Ondata {n} · bandiera {f}"},"{n} zombi(s)":{"en":"{n} zombie(s)","fr":"{n} zombie(s)","de":"{n} Zombie(s)","pt":"{n} zumbi(s)","it":"{n} zombi"},"+{n} de nutrientes":{"en":"+{n} Plant Food","fr":"+{n} engrais","de":"+{n} Spezialdünger","pt":"+{n} adubo","it":"+{n} ricostituente"},"{n} evento":{"en":"{n} event","fr":"{n} événement","de":"{n} Ereignis","pt":"{n} evento","it":"{n} evento"},"{n} eventos":{"en":"{n} events","fr":"{n} événements","de":"{n} Ereignisse","pt":"{n} eventos","it":"{n} eventi"},"Total: <strong>{w} oleadas</strong> · <strong>{f} bandera(s)</strong><br>":{"en":"Total: <strong>{w} waves</strong> · <strong>{f} flag(s)</strong><br>","fr":"Total : <strong>{w} vagues</strong> · <strong>{f} drapeau(x)</strong><br>","de":"Gesamt: <strong>{w} Wellen</strong> · <strong>{f} Flagge(n)</strong><br>","pt":"Total: <strong>{w} ondas</strong> · <strong>{f} bandeira(s)</strong><br>","it":"Totale: <strong>{w} ondate</strong> · <strong>{f} bandiera/e</strong><br>"},"Cada <strong>{n}</strong> oleadas aparece una gran oleada con bandera.":{"en":"Every <strong>{n}</strong> waves comes a huge wave with a flag.","fr":"Toutes les <strong>{n}</strong> vagues arrive une énorme vague avec drapeau.","de":"Alle <strong>{n}</strong> Wellen kommt eine riesige Welle mit Flagge.","pt":"A cada <strong>{n}</strong> ondas vem uma onda enorme com bandeira.","it":"Ogni <strong>{n}</strong> ondate arriva un'ondata enorme con bandiera."},"Col {n}":{"en":"Col {n}","fr":"Col. {n}","de":"Sp. {n}","pt":"Col {n}","it":"Col {n}"},"F{n}":{"en":"R{n}","fr":"L{n}","de":"R{n}","pt":"L{n}","it":"R{n}"},"PvZ2 {v} · En el mapa (listo para probar)":{"en":"PvZ2 {v} · On the map (ready to play)","fr":"PvZ2 {v} · Sur la carte (prêt à jouer)","de":"PvZ2 {v} · Auf der Karte (bereit)","pt":"PvZ2 {v} · No mapa (pronto para jogar)","it":"PvZ2 {v} · Sulla mappa (pronto)"},"PvZ2 {v} · En partida (sal al mapa para probar)":{"en":"PvZ2 {v} · In a level (go back to the map to play)","fr":"PvZ2 {v} · En partie (revenez à la carte)","de":"PvZ2 {v} · Im Level (zurück zur Karte)","pt":"PvZ2 {v} · Em uma fase (volte ao mapa)","it":"PvZ2 {v} · In partita (torna alla mappa)"},"PvZ2 {v} · Abre el mapa de mundos":{"en":"PvZ2 {v} · Open the world map","fr":"PvZ2 {v} · Ouvrez la carte du monde","de":"PvZ2 {v} · Öffne die Weltkarte","pt":"PvZ2 {v} · Abra o mapa de mundos","it":"PvZ2 {v} · Apri la mappa del mondo"},"¡Nivel lanzado en PvZ2! ({n} bytes RTON)":{"en":"Level started in PvZ2! ({n} bytes RTON)","fr":"Niveau lancé dans PvZ2 ! ({n} octets RTON)","de":"Level in PvZ2 gestartet! ({n} Byte RTON)","pt":"Nível iniciado no PvZ2! ({n} bytes RTON)","it":"Livello avviato in PvZ2! ({n} byte RTON)"},"Nombre del archivo .json (se guarda en userdata/sandbox/):":{"en":"File name (.json, saved in userdata/sandbox/):","fr":"Nom du fichier .json (dans userdata/sandbox/) :","de":"Dateiname .json (in userdata/sandbox/):","pt":"Nome do arquivo .json (salvo em userdata/sandbox/):","it":"Nome del file .json (in userdata/sandbox/):"},"Guardado como {f}":{"en":"Saved as {f}","fr":"Enregistré sous {f}","de":"Gespeichert als {f}","pt":"Salvo como {f}","it":"Salvato come {f}"},"Cargado: {f}":{"en":"Opened: {f}","fr":"Ouvert : {f}","de":"Geöffnet: {f}","pt":"Aberto: {f}","it":"Aperto: {f}"},"Error al cargar {f}":{"en":"Couldn't open {f}","fr":"Impossible d'ouvrir {f}","de":"{f} konnte nicht geöffnet werden","pt":"Erro ao abrir {f}","it":"Impossibile aprire {f}"},"Importado: {f}":{"en":"Imported: {f}","fr":"Importé : {f}","de":"Importiert: {f}","pt":"Importado: {f}","it":"Importato: {f}"},"JSON inválido: {e}":{"en":"Invalid JSON: {e}","fr":"JSON invalide : {e}","de":"Ungültiges JSON: {e}","pt":"JSON inválido: {e}","it":"JSON non valido: {e}"},"JSON no válido: {e}":{"en":"Invalid JSON: {e}","fr":"JSON invalide : {e}","de":"Ungültiges JSON: {e}","pt":"JSON inválido: {e}","it":"JSON non valido: {e}"},"No hay niveles guardados en <code>userdata/sandbox/</code> todavía. Usa \"Guardar .json\" o abre un archivo de tu PC arriba.":{"en":"No saved levels in <code>userdata/sandbox/</code> yet. Use \"Save\" or open a file from your PC above.","fr":"Aucun niveau enregistré dans <code>userdata/sandbox/</code>. Utilisez « Enregistrer » ou ouvrez un fichier du PC.","de":"Noch keine Level in <code>userdata/sandbox/</code>. Nutze „Speichern“ oder öffne oben eine Datei vom PC.","pt":"Nenhum nível salvo em <code>userdata/sandbox/</code> ainda. Use \"Salvar\" ou abra um arquivo do PC acima.","it":"Nessun livello salvato in <code>userdata/sandbox/</code>. Usa \"Salva\" o apri un file dal PC qui sopra."},"El último batallón (plantas antes)":{"en":"Last Stand","fr":"Dernier rempart","de":"Das letzte Gefecht","pt":"Última Defesa","it":"Resistenza estrema"},"Nutrientes iniciales (0–5)":{"en":"Plant Food (0–5)","fr":"Engrais (0–5)","de":"Spezialdünger (0–5)","pt":"Adubo (0–5)","it":"Ricostituente (0–5)"},"Nutrientes extra:":{"en":"Plant Food +:","fr":"Engrais +:","de":"Spezialdünger +:","pt":"Adubo +:","it":"Ricostituente +:"},"Pociones de Edad Oscura":{"en":"Dark Ages potions","fr":"Potions de l'Âge des ténèbres","de":"Mittelalter-Tränke","pt":"Poções da Idade das Trevas","it":"Pozioni dei Secoli bui"},"Bombas solares (Futuro lejano)":{"en":"Sun Bombs (Far Future)","fr":"Bombes solaires (Futur éloigné)","de":"Sonnenbomben (Die ferne Zukunft)","pt":"Bombas Solares (Futuro Distante)","it":"Bombe solari (Futuro lontano)"},"Tablones de Mares piratas (filas con puente):":{"en":"Pirate Seas planks (rows with a deck):","fr":"Planches de Mers pirates (lignes avec pont) :","de":"Planken der Piratensee (Reihen mit Deck):","pt":"Pranchas do Mar dos Piratas (linhas com convés):","it":"Assi dei Mari dei pirati (righe con ponte):"},"Jardín delantero":{"en":"Front Lawn","fr":"Jardin de devant","de":"Vorgarten","pt":"Jardim da frente","it":"Giardino davanti"},"Objetos: {a} · Poder: {b} · Vías: {c} · Carros: {e} · Plantas: {d} (clic der. borra)":{"en":"Objects: {a} · Power: {b} · Tracks: {c} · Carts: {e} · Plants: {d} (right-click erases)","fr":"Objets : {a} · Puissance : {b} · Rails : {c} · Wagonnets : {e} · Plantes : {d} (clic droit efface)","de":"Objekte: {a} · Kraft: {b} · Gleise: {c} · Loren: {e} · Pflanzen: {d} (Rechtsklick löscht)","pt":"Objetos: {a} · Poder: {b} · Trilhos: {c} · Carrinhos: {e} · Plantas: {d} (botão direito apaga)","it":"Oggetti: {a} · Zolle poderose: {b} · Binari: {c} · Carrelli: {e} · Piante: {d} (clic destro cancella)"},"Vías y carros":{"en":"Tracks and carts","fr":"Rails et wagonnets","de":"Gleise und Loren","pt":"Trilhos e carrinhos","it":"Binari e carrelli"},"Carro de mina":{"en":"Mine cart","fr":"Wagonnet","de":"Lore","pt":"Carrinho de mina","it":"Carrello da miniera"},"Cada vía lleva un carro como mucho. El botón redondo entre dos casillas separa o une las vías.":{"en":"Each track holds one cart at most. The round button between two tiles splits or joins the tracks.","fr":"Chaque rail porte un wagonnet au maximum. Le bouton rond entre deux cases sépare ou relie les rails.","de":"Jedes Gleis trägt höchstens eine Lore. Der runde Knopf zwischen zwei Feldern trennt oder verbindet die Gleise.","pt":"Cada trilho leva no máximo um carrinho. O botão redondo entre duas casas separa ou une os trilhos.","it":"Ogni binario porta al massimo un carrello. Il pulsante rotondo tra due caselle separa o unisce i binari."},"Separar de la vía de arriba":{"en":"Split from the track above","fr":"Séparer du rail du dessus","de":"Vom Gleis darüber trennen","pt":"Separar do trilho de cima","it":"Separa dal binario sopra"},"Unir con la vía de arriba":{"en":"Join to the track above","fr":"Relier au rail du dessus","de":"Mit dem Gleis darüber verbinden","pt":"Unir ao trilho de cima","it":"Unisci al binario sopra"},"{p} no se puede plantar en un carro de mina":{"en":"{p} can't be planted on a mine cart","fr":"{p} : impossible à planter sur un wagonnet","de":"{p}: kann nicht auf eine Lore gepflanzt werden","pt":"{p} não pode ser plantada em um carrinho de mina","it":"{p}: non si può piantare su un carrello da miniera"},"Carro":{"en":"Cart","fr":"Wagonnet","de":"Lore","pt":"Carrinho","it":"Carrello"},"Cama de flores":{"en":"Flower Bed","fr":"Parterre de fleurs","de":"Blumenbeet","pt":"Canteiro de Flores","it":"Letto di fiori"},"Posición:":{"en":"Position:","fr":"Position :","de":"Position:","pt":"Posição:","it":"Posizione:"},"Pierdes si algún zombi pisa las flores. La línea se ve en la pestaña Jardín.":{"en":"You lose if a zombie steps on the flowers. The line shows in the Lawn tab.","fr":"Vous perdez si un zombie marche sur les fleurs. La ligne s'affiche dans l'onglet Pelouse.","de":"Du verlierst, wenn ein Zombie die Blumen betritt. Die Linie siehst du im Tab „Rasen“.","pt":"Você perde se um zumbi pisar nas flores. A linha aparece na aba Gramado.","it":"Perdi se uno zombi calpesta i fiori. La linea si vede nella scheda Prato."},"En medio de la columna {a}":{"en":"Middle of column {a}","fr":"Au milieu de la colonne {a}","de":"Mitte von Spalte {a}","pt":"No meio da coluna {a}","it":"Al centro della colonna {a}"},"Entre las columnas {a} y {b}":{"en":"Between columns {a} and {b}","fr":"Entre les colonnes {a} et {b}","de":"Zwischen Spalte {a} und {b}","pt":"Entre as colunas {a} e {b}","it":"Tra le colonne {a} e {b}"},"En una vía solo se puede plantar sobre el carro":{"en":"On a track you can only plant on the cart","fr":"Sur un rail, on ne peut planter que sur le wagonnet","de":"Auf einem Gleis kannst du nur auf der Lore pflanzen","pt":"Em um trilho só dá para plantar no carrinho","it":"Su un binario si può piantare solo sul carrello"},"PvZ2 {v} · En el menú principal (listo para probar)":{"en":"PvZ2 {v} · On the main menu (ready to play)","fr":"PvZ2 {v} · Dans le menu principal (prêt à jouer)","de":"PvZ2 {v} · Im Hauptmenü (bereit)","pt":"PvZ2 {v} · No menu principal (pronto para jogar)","it":"PvZ2 {v} · Nel menu principale (pronto)"},"Colonia de moho":{"en":"Mold colony","fr":"Parterre de mousses","de":"Schimmelpilz-Kolonie","pt":"Colônia de fungos","it":"Colonia di muffe"},"Moho":{"en":"Mold","fr":"Mousses","de":"Schimmel","pt":"Fungos","it":"Muffa"},"En las casillas con moho no se puede plantar durante la partida.":{"en":"You can't plant on mold tiles during the level.","fr":"Impossible de planter sur les cases de mousses pendant le niveau.","de":"Auf Schimmelfeldern kann im Level nicht gepflanzt werden.","pt":"Não é possível plantar nas casas com fungos durante a partida.","it":"Durante il livello non si può piantare sulle caselle con la muffa."},"Recompensa al ganar":{"en":"Reward for winning","fr":"Récompense de victoire","de":"Belohnung für den Sieg","pt":"Recompensa pela vitória","it":"Ricompensa per la vittoria"},"Bolsa de monedas":{"en":"Bag of Coins","fr":"Sac de pièces","de":"Sack Münzen","pt":"Saco de moedas","it":"Borsa di monete"},"Bolsa de monedas grande":{"en":"Big Bag of Coins","fr":"Grand sac de pièces","de":"Großer Sack Münzen","pt":"Saco de moedas grande","it":"Borsa di monete grande"},"Sin recompensa":{"en":"No reward","fr":"Aucune récompense","de":"Keine Belohnung","pt":"Sem recompensa","it":"Nessuna ricompensa"},"Diálogos":{"en":"Dialogues","fr":"Dialogues","de":"Dialoge","pt":"Diálogos","it":"Dialoghi"},"Al empezar el nivel":{"en":"When the level starts","fr":"Au début du niveau","de":"Zu Beginn des Levels","pt":"No início da fase","it":"All'inizio del livello"},"Al ganar el nivel":{"en":"When the level is won","fr":"Quand le niveau est gagné","de":"Wenn das Level gewonnen ist","pt":"Ao vencer a fase","it":"Quando vinci il livello"},"Línea":{"en":"Line","fr":"Ligne","de":"Zeile","pt":"Linha","it":"Riga"},"Añadir línea":{"en":"Add line","fr":"Ajouter une ligne","de":"Zeile hinzufügen","pt":"Adicionar linha","it":"Aggiungi riga"},"Hablan antes de la primera oleada. Sin líneas, no hay diálogo.":{"en":"They talk before the first wave. No lines, no dialogue.","fr":"Ils parlent avant la première vague. Sans lignes, pas de dialogue.","de":"Sie reden vor der ersten Welle. Ohne Zeilen kein Dialog.","pt":"Eles falam antes da primeira onda. Sem linhas, sem diálogo.","it":"Parlano prima della prima ondata. Senza righe, niente dialogo."},"Hablan después de recoger el premio, antes de su pantalla.":{"en":"They talk after the reward is picked up, before its screen.","fr":"Ils parlent après avoir ramassé la récompense, avant son écran.","de":"Sie reden, nachdem die Belohnung eingesammelt ist, vor ihrem Bildschirm.","pt":"Eles falam depois de pegar a recompensa, antes da tela dela.","it":"Parlano dopo aver raccolto la ricompensa, prima della sua schermata."},"Dave el loco":{"en":"Crazy Dave","fr":"Dave le Dingo","de":"Deppie Dave","pt":"Dave Doidão","it":"Dave il pazzo"},"Normal":{"en":"Normal","fr":"Normal","de":"Normal","pt":"Normal","it":"Normale"},"Emocionado":{"en":"Excited","fr":"Enthousiaste","de":"Begeistert","pt":"Empolgado","it":"Entusiasta"},"Juguetón":{"en":"Playful","fr":"Taquin","de":"Verspielt","pt":"Brincalhão","it":"Giocoso"},"Cansado":{"en":"Tired","fr":"Fatigué","de":"Müde","pt":"Cansado","it":"Stanco"},"Gritando":{"en":"Shouting","fr":"En criant","de":"Schreiend","pt":"Gritando","it":"Urlando"},"Subir":{"en":"Move up","fr":"Monter","de":"Nach oben","pt":"Subir","it":"Sposta su"},"Bajar":{"en":"Move down","fr":"Descendre","de":"Nach unten","pt":"Descer","it":"Sposta giù"},"Lo que dice…":{"en":"What they say…","fr":"Ce qu'il dit…","de":"Was gesagt wird…","pt":"O que diz…","it":"Cosa dice…"},"Máximo {n} líneas":{"en":"At most {n} lines","fr":"{n} lignes au maximum","de":"Höchstens {n} Zeilen","pt":"No máximo {n} linhas","it":"Al massimo {n} righe"}};
function t(s, vars){
  let out = (LANG !== "es" && I18N[s] && I18N[s][LANG]) ? I18N[s][LANG] : s;
  if(vars) for(const k in vars) out = out.split("{" + k + "}").join(vars[k]);
  return out;
}
function trText(raw){
  const s = raw.trim();
  if(!s || LANG === "es") return raw;
  const tr = I18N[s] && I18N[s][LANG];
  return tr ? raw.replace(s, tr) : raw;
}
function trNode(root){
  if(LANG === "es" || !root) return;
  if(root.nodeType === 3){ const v = trText(root.nodeValue); if(v !== root.nodeValue) root.nodeValue = v; return; }
  if(root.nodeType !== 1) return;
  const walk = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  const nodes = [];
  while(walk.nextNode()) nodes.push(walk.currentNode);
  nodes.forEach(n => { if(n.parentNode && n.parentNode.nodeName !== "SCRIPT" && n.parentNode.nodeName !== "TEXTAREA"){ const v = trText(n.nodeValue); if(v !== n.nodeValue) n.nodeValue = v; } });
  const els = root.querySelectorAll ? [root, ...root.querySelectorAll("[placeholder],[title]")] : [];
  els.forEach(el => {
    ["placeholder","title"].forEach(a => { if(el.getAttribute && el.getAttribute(a)){ const v = trText(el.getAttribute(a)); if(v !== el.getAttribute(a)) el.setAttribute(a, v); } });
  });
}
if(LANG !== "es"){
  document.title = t("Sandbox Editor");
  if(NAMES[LANG]){
    ZOMBIES.forEach(z => { if(NAMES[LANG].z[z.id]) z.n = NAMES[LANG].z[z.id]; });
    PLANTS.forEach(p => { if(NAMES[LANG].p[p.id]) p.n = NAMES[LANG].p[p.id]; });
  }
  STAGES.forEach(s => { s.name = t(s.name); });
  trNode(document.body);
  new MutationObserver(muts => muts.forEach(m => {
    if(m.type === "characterData") trNode(m.target);
    else m.addedNodes.forEach(n => trNode(n));
  })).observe(document.body, {childList:true, subtree:true, characterData:true});
}

const GRID_META = {
  gravestone_egypt:  {ic:"#c9b48a", lbl:"Lápida Egipto"},
  gravestone_dark:   {ic:"#8a8f99", lbl:"Lápida Oscura"},
  goldtile:          {ic:"#e6c35a", lbl:"Oro"},
  slider_up:         {ic:"#9fd4ec", lbl:"Hielo ↑"},
  slider_down:       {ic:"#7fb8d8", lbl:"Hielo ↓"},
  zombiepotion_speed:     {ic:"#7fd36a", lbl:"Poción Vel."},
  zombiepotion_toughness: {ic:"#b07ad6", lbl:"Poción Dur."},
  flame_spreader_trap:    {ic:"#ef8a4c", lbl:"Fuego"},
  zomboss_boulder_trap_falling_forward: {ic:"#9a8f84", lbl:"Roca"}
};

const ZMAP = Object.fromEntries(ZOMBIES.map(z => [z.id, z]));
let serverStatus = { version:"4.5.2", locale:"es", onWorldMap:false, inLevel:false, savedLevels:[] };

function makeEmptyTiles(){
  const arr = [];
  for(let y=0;y<5;y++){
    const row = [];
    for(let x=0;x<9;x++) row.push({gridItem:null, power:null, rail:false, railCut:false, cart:false, mold:false, plant:null, frozen:false});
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
  name: t("Mi Nivel Sandbox"),
  description: "Sandbox Editor",
  stage: "ModernStage",
  mode: "normal",
  sun: 0,
  plantfood: 0,
  mowers: true,
  reward: "coins",
  talk: {intro: [], outro: []},
  flags: 2,
  wavesPerFlag: 4,
  selectedWave: 0,
  waves: [],
  tiles: makeEmptyTiles(),
  piratePlanks: [true, true, true, true, true],
  sodRows: [true, true, true, true, true],   /* Modern Day: the rows with grass */
  sodRoll: [false, false, false, false, false],   /* and those whose grass is rolled out when the level starts */
  sodWalk: [false, false, false, false, false],   /* the rows of earth zombies come along */
  mods: makeDefaultMods()
};

let activeTool = "eraser";
let brushPlant = "sunflower";
let brushFrozen = false;
let isPainting = false;
let lastPaint = null;   /* tile the current stroke painted last */
let paintEraseMode = false;

/* ---- The game's pictures ---- they come from the player's .obb through this server, only once the lawn is
 * opened. Whatever has not arrived, or this .obb does not have, keeps the plain drawing. */
const ART_PIECES = ["gravestone_egypt","gravestone_dark","goldtile","slider_up","slider_down","zombiepotion_speed","zombiepotion_toughness",
  "flame_spreader_trap","zomboss_boulder_trap_falling_forward","mold","cart","rail_mid","rail_top","rail_bottom","rail_single",
  "pt_alpha","pt_beta","pt_gamma","pt_delta","flowers","ice_back","ice_front"];
const STANDS_UP = new Set(["gravestone_egypt","gravestone_dark","zombiepotion_speed","zombiepotion_toughness"]);   /* a plant hides these */
const artPics = {};
let artOn = false, artRedraw = 0, lastLawn = {stage: "", url: ""};
function artUrl(name){ return "/api/art/" + name + "?v=2-" + encodeURIComponent(document.documentElement.dataset.game || ""); }
/* The picture's address once it can be drawn at once, "" until then. */
function art(name){
  if(!artOn) return "";
  let p = artPics[name];
  if(!p){
    p = artPics[name] = {img: new Image(), ok: false};
    p.img.onload = () => {
      p.ok = true;
      if(!artRedraw) artRedraw = requestAnimationFrame(() => { artRedraw = 0; renderBoard(); renderToolArt(); });
    };
    p.img.src = artUrl(name);
  }
  return p.ok ? p.img.src : "";
}
function startArt(){
  if(artOn) return;
  artOn = true;
  renderBoard();
  renderToolArt();
  ART_PIECES.forEach(n => art("tile/" + n));
}
function renderToolArt(){
  document.querySelectorAll("#viewTiles .tool-btn").forEach(b => {
    const id = b.id.slice(5);
    if(id === "eraser") return;
    const url = art(id === "plant" ? "sprout/" + brushPlant : "icon/" + (id === "rail" ? "rail_mid" : id));
    if(!url) return;
    let pic = b.querySelector(".tool-pic");
    if(!pic){
      pic = document.createElement("img");
      pic.className = "tool-pic";
      pic.alt = "";
      const sw = b.querySelector(".swatch");
      if(sw) sw.replaceWith(pic); else b.prepend(pic);
    }
    if(pic.getAttribute("src") !== url) pic.src = url;
  });
  const box = document.getElementById("plantPicker");
  if(box.classList.contains("hidden") && art("sprout/" + brushPlant)){
    box.classList.remove("hidden");
    document.getElementById("inBrushPlant").classList.add("hidden");
    renderPlantPicker();
  }
}
function pickBrushPlant(id){
  brushPlant = id;
  document.getElementById("inBrushPlant").value = id;
  document.querySelectorAll("#plantGrid .plant-chip").forEach(b => b.classList.toggle("active", b.dataset.id === id));
  selectTool("plant");
  renderToolArt();
}
function renderPlantPicker(){
  const q = document.getElementById("plantSearch").value.toLowerCase().trim();
  const grid = document.getElementById("plantGrid");
  grid.innerHTML = "";
  PLANTS.forEach(p => {
    if(q && !p.n.toLowerCase().includes(q) && !p.id.includes(q)) return;
    const b = document.createElement("button");
    b.type = "button";
    b.className = "plant-chip" + (p.id === brushPlant ? " active" : "");
    b.dataset.id = p.id;
    b.title = p.n;
    b.setAttribute("aria-label", p.n);
    b.onclick = () => pickBrushPlant(p.id);
    const pic = document.createElement("img");
    pic.alt = "";
    pic.loading = "lazy";
    pic.onerror = () => { b.textContent = p.n; };
    pic.src = artUrl("sprout/" + p.id);
    b.appendChild(pic);
    grid.appendChild(b);
  });
}

function switchTab(tab){
  if(tab === "tiles") startArt();
  if(tab === "tiles") renderBoard();   /* the flower bed may have changed */
  document.getElementById("tabWaves").classList.toggle("active", tab === "waves");
  document.getElementById("tabTiles").classList.toggle("active", tab === "tiles");
  document.getElementById("tabMods").classList.toggle("active", tab === "mods");
  document.getElementById("tabTalk").classList.toggle("active", tab === "talk");
  document.getElementById("viewWaves").classList.toggle("hidden", tab !== "waves");
  document.getElementById("viewTiles").classList.toggle("hidden", tab !== "tiles");
  document.getElementById("viewMods").classList.toggle("hidden", tab !== "mods");
  document.getElementById("viewTalk").classList.toggle("hidden", tab !== "talk");
  if(tab === "tiles") renderBoard();
  if(tab === "mods") syncModsToUI();
  if(tab === "talk") renderTalk();
}

/* The game draws the flowers TargetDistance columns in from the lawn's left edge: 4 is the gap between
 * columns 4 and 5, 3.5 the middle of column 4. Its own levels use both, in steps of a half. */
function flowerSpot(v){
  const n = Math.round(Number(v) * 2) / 2;
  return isFinite(n) && n ? clamp(n, 0.5, 8.5) : 4;
}
function initFlowerSpots(){
  const sel = document.getElementById("chFlowerCol");
  for(let v=0.5;v<=8.5;v+=0.5){
    const o = document.createElement("option");
    o.value = String(v);
    o.textContent = v % 1 ? t("En medio de la columna {a}", {a: v + 0.5}) : t("Entre las columnas {a} y {b}", {a: v, b: v + 1});
    sel.appendChild(o);
  }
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
  m.flowerCol = flowerSpot(document.getElementById("chFlowerCol").value);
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
  document.getElementById("chFlowerCol").value = String(m.flowerCol);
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
    showToast("Cinta transportadora activada. Elige sus plantas en Reglas y retos.");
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
    box.innerHTML = `<div style="color:var(--md-on-surf-v);font-size:12px">${t("Sin plantas en la cinta. Añade al menos una arriba.")}</div>`;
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
    btn.innerHTML = `<span>${p.n}</span><span>${isF ? "Fija" : ""}</span>`;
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
    btn.innerHTML = `<span>${p.n}</span><span>${isB ? "Bloqueada" : ""}</span>`;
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

/* Modern Day can have rows of bare earth, as in the tutorial: no plants, zombies or mowers there, or no plants
 * only: then zombies come along it, plants of other rows can shoot at them and it has its mower. What was painted
 * on such a row stays in the editor, unseen, in case its grass comes back. */
function bareRow(y){
  return state.stage === "ModernStage" && !state.sodRows[y];
}
function emptyRow(y){
  return bareRow(y) && !state.sodWalk[y];
}
function nearestSod(y){
  for(let d=0;d<5;d++) for(const r of [y - d, y + d]) if(r >= 0 && r < 5 && !emptyRow(r)) return r;
  return y;
}
function setSod(row, box){
  const earth = box.value === "bare" || box.value === "walk";
  if(earth && !state.sodRows.some((v, r) => v && r !== row)){
    showToast("Tiene que quedar al menos una fila con césped", true);
    renderBoard();
    return;
  }
  state.sodRows[row] = !earth;
  state.sodWalk[row] = box.value === "walk";
  state.sodRoll[row] = box.value === "roll";
  if(state.sodRoll[row]) sodPlay = {row, start: performance.now()};
  renderBoard();
}
/* A row that is rolled out has its roll waiting at the end of the lawn. Choosing it shows how it goes: the picture of
 * the lawn without that row lies on top and draws back behind the roll, in the game's two seconds. */
const SOD_MS = 2000;
let sodPlay = null;
function renderSodRolls(board){
  if(state.stage !== "ModernStage") return;
  if(sodPlay && performance.now() - sodPlay.start >= SOD_MS) sodPlay = null;
  state.sodRoll.forEach((on, y) => {
    if(!on || !state.sodRows[y]) return;
    const roll = art("icon/sodroll");
    const line = document.createElement("div");
    line.className = "sod-line" + (roll ? "" : " plain");
    line.style.gridRow = String(y + 2);
    const play = sodPlay && sodPlay.row === y;
    const wait = play ? sodPlay.start - performance.now() : 0;
    const earth = play ? art("lawn/ModernRows_" + state.sodRows.map((v, r) => v && r !== y ? 1 : 0).join("")) : "";
    if(earth){
      const e = document.createElement("div");
      e.className = "sod-earth";
      e.style.backgroundImage = `url("${earth}")`;
      e.style.backgroundPosition = "0 " + y * 25 + "%";
      e.style.animationDelay = wait + "ms";
      line.appendChild(e);
    }
    const r = document.createElement(roll ? "img" : "span");
    if(roll){ r.src = roll; r.alt = ""; } else r.textContent = "\u21A0";
    r.className = "sod-roll" + (play ? " play" : "");
    if(play) r.style.animationDelay = wait + "ms";
    line.appendChild(r);
    board.appendChild(line);
  });
}
function togglePlank(row, val){
  state.piratePlanks[row] = !!val;
  renderBoard();
}

function clearBoard(){
  state.tiles = makeEmptyTiles();
  renderBoard();
  showToast("Tablero 9×5 limpiado");
}

/* Rails run down a column. railCut on a tile means its rail does not join the one above it, so two rails can
 * touch and still be separate. The game wants at most one cart per rail, always on a rail tile. */
const NOT_ON_CART = new Set(["banana", "jackolantern", "lavaguava"]);
function railSegments(x){
  const out = [];
  for(let y=0;y<5;y++){
    const c = state.tiles[y][x];
    if(!c.rail || bareRow(y)) continue;
    const last = out[out.length - 1];
    if(last && last.y1 === y - 1 && !c.railCut) last.y1 = y;
    else out.push({y0: y, y1: y});
  }
  return out;
}
function tidyRails(x, keepY){
  for(let y=0;y<5;y++){
    const c = state.tiles[y][x];
    if(!c.rail){ c.cart = false; c.railCut = false; }
    else if(y === 0 || !state.tiles[y - 1][x].rail) c.railCut = false;
  }
  railSegments(x).forEach(s => {
    let keep = (keepY >= s.y0 && keepY <= s.y1 && state.tiles[keepY][x].cart) ? keepY : -1;
    for(let y=s.y0;y<=s.y1;y++){
      if(!state.tiles[y][x].cart) continue;
      if(keep < 0) keep = y;
      else if(y !== keep){
        const from = state.tiles[y][x], to = state.tiles[keep][x];
        from.cart = false;
        if(from.plant && !to.plant){            /* its plant rides along to where the cart goes */
          to.plant = from.plant; to.frozen = from.frozen;
          from.plant = null; from.frozen = false;
        }
      }
    }
  });
}
function readMold(at){
  for(let y=0;y<5;y++) for(let x=0;x<9;x++) if(at(x, y)) state.tiles[y][x].mold = true;
}
function toggleRailCut(x, y){
  state.tiles[y][x].railCut = !state.tiles[y][x].railCut;
  tidyRails(x, -1);
  dropLoosePlants(x);
  renderBoard();
}
/* On a rail the game only lets you plant on the cart, and some plants not even there. "" = allowed. */
function plantProblem(c, plant){
  if(!c.rail) return "";
  if(!c.cart) return t("En una vía solo se puede plantar sobre el carro");
  return NOT_ON_CART.has(plant) ? t("{p} no se puede plantar en un carro de mina", {p: (PMAP[plant] || {n: plant}).n}) : "";
}
/* After a change to a column's rails or carts, take away the plants that can no longer be there. */
function dropLoosePlants(x){
  let why = "";
  for(let y=0;y<5;y++){
    const c = state.tiles[y][x], bad = c.plant ? plantProblem(c, c.plant) : "";
    if(bad){ why = bad; c.plant = null; c.frozen = false; }
  }
  if(why) showToast(why, true);
}

/* A quick drag reports only some of the tiles it crosses: paint the ones in between too. */
function dragBrush(x, y){
  const from = lastPaint || {x, y};
  const n = Math.max(Math.abs(x - from.x), Math.abs(y - from.y));
  for(let i=1;i<=n;i++)
    applyBrush(Math.round(from.x + (x - from.x) * i / n), Math.round(from.y + (y - from.y) * i / n), paintEraseMode, true);
  lastPaint = {x, y};
}

function applyBrush(x, y, forceErase, dragging){
  if(bareRow(y)){
    if(!dragging && !forceErase && activeTool !== "eraser") showToast("Esta fila no tiene césped", true);
    return;
  }
  const cell = state.tiles[y][x];
  if(forceErase || activeTool === "eraser"){
    cell.gridItem = null; cell.power = null; cell.rail = false; cell.mold = false; cell.plant = null; cell.frozen = false;
  } else if(activeTool === "mold"){
    cell.mold = true;
  } else if(activeTool === "rail"){
    cell.rail = true;
  } else if(activeTool === "cart"){
    if(dragging) return;                  /* one click, one cart; a second click takes it away */
    cell.rail = true;
    cell.cart = !cell.cart;
  } else if(activeTool.startsWith("pt_")){
    cell.power = activeTool.slice(3);
  } else if(activeTool === "plant"){
    const bad = plantProblem(cell, brushPlant);
    if(bad){ showToast(bad, true); return; }
    cell.plant = brushPlant;
    cell.frozen = brushFrozen;
  } else if(GRID_META[activeTool]){
    cell.gridItem = activeTool;
  }
  tidyRails(x, y);
  dropLoosePlants(x);
  renderBoard();
}

function renderBoard(){
  const board = document.getElementById("lawnBoard");
  board.innerHTML = "";
  const cutRows = state.stage === "ModernStage" && state.sodRows.some(v => !v);
  /* The last lawn of this world stays until the one with these rows arrives */
  const lawn = art("lawn/" + (cutRows ? "ModernRows_" + state.sodRows.map(v => v ? 1 : 0).join("") : state.stage))
    || (lastLawn.stage === state.stage ? lastLawn.url : "");
  if(lawn) lastLawn = {stage: state.stage, url: lawn};
  board.classList.toggle("art", Object.values(artPics).some(p => p.ok));
  board.classList.toggle("has-lawn", !!lawn);
  board.classList.toggle("planks", state.stage === "PirateStage");
  board.classList.toggle("rows", state.stage === "ModernStage");
  if(lawn){
    const back = document.createElement("div");
    back.className = "lawn-back";
    back.style.backgroundImage = `url("${lawn}")`;
    board.appendChild(back);
    if(state.stage === "PirateStage") state.piratePlanks.forEach((on, y) => {
      const plank = art("plank/" + (y % 2 ? 0 : 1));
      if(!on || !plank) return;
      const d = document.createElement("div");
      d.className = "lawn-plank";
      d.style.gridRow = String(y + 2);
      d.style.backgroundImage = `url("${plank}")`;
      board.appendChild(d);
    });
  }
  /* A piece as the game draws it, or `plain` without its picture. */
  const pic = (name, cls, plain) => {
    const url = art("tile/" + name);
    return url ? `<img class="pic ${cls}" src="${url}" alt="">` : plain;
  };
  for(let x=0;x<9;x++){
    const h = document.createElement("div");
    h.className = "lawn-hdr";
    h.textContent = t("Col {n}", {n: x + 1});
    h.style.gridArea = `1/${x + 2}`;
    board.appendChild(h);
  }
  let nItems = 0, nPower = 0, nRails = 0, nCarts = 0, nPlants = 0;
  const ends = {};
  for(let x=0;x<9;x++) railSegments(x).forEach(s => {
    nRails++;
    ends[x + "," + s.y0] = (ends[x + "," + s.y0] || "") + " top";
    ends[x + "," + s.y1] = (ends[x + "," + s.y1] || "") + " bottom";
  });
  for(let y=0;y<5;y++){
    const rl = document.createElement("div");
    rl.className = "lawn-row-lbl";
    rl.textContent = t("F{n}", {n: y + 1});
    rl.style.gridArea = `${y + 2}/1`;
    board.appendChild(rl);
    for(let x=0;x<9;x++){
      const c = bareRow(y) ? makeEmptyTiles()[0][0] : state.tiles[y][x];
      if(c.gridItem) nItems++;
      if(c.mold) nItems++;
      if(c.power) nPower++;
      if(c.cart) nCarts++;
      if(c.plant) nPlants++;

      const div = document.createElement("div");
      const powerPic = c.power ? pic("pt_" + c.power, "", "") : "";
      div.className = "tile-cell " + (((x + y) % 2 === 0) ? "even" : "odd") +
        (c.power && !powerPic ? (" pt-" + c.power) : "") +
        (bareRow(y) ? (lawn ? " no-sod" : " bare") : "");
      div.style.gridArea = `${y + 2}/${x + 2}`;
      div.onmousedown = (ev) => {
        ev.preventDefault();
        isPainting = true;
        lastPaint = {x, y};
        paintEraseMode = (ev.button === 2);
        applyBrush(x, y, paintEraseMode);
      };
      div.onmouseenter = () => { if(isPainting) dragBrush(x, y); };
      div.oncontextmenu = (ev) => ev.preventDefault();

      const item = GRID_META[c.gridItem], itemPic = item ? pic(c.gridItem, STANDS_UP.has(c.gridItem) ? "on" : "", "") : "";
      const moldPic = c.mold ? pic("mold", "", "") : "";
      const end = ends[x + "," + y] || "", isTop = end.includes("top"), isBottom = end.includes("bottom");
      const cartPic = c.cart ? pic("cart", "", "") : "";
      let html = powerPic;
      if(moldPic) div.classList.add("moldy");
      if(c.mold) html += moldPic || `<div class="mold"></div>`;
      if(c.rail) html += pic(isTop && isBottom ? "rail_single" : isTop ? "rail_top" : isBottom ? "rail_bottom" : "rail_mid", "", `<div class="rail${end}"></div>`);
      if(c.cart) html += cartPic || `<div class="cart"></div>`;
      if(c.rail && y > 0 && state.tiles[y - 1][x].rail){
        const label = c.railCut ? "Unir con la vía de arriba" : "Separar de la vía de arriba";
        html += `<button type="button" class="rail-joint${c.railCut ? " cut" : ""}" title="${t(label)}" aria-label="${t(label)}"><svg class="ic"><use href="#${c.railCut ? "i-link" : "i-cut"}"/></svg></button>`;
      }
      const names = [];
      if(c.plant){
        const pn = ((PMAP[c.plant] && PMAP[c.plant].n) ? PMAP[c.plant].n : c.plant) + (c.frozen ? " " + t("(hielo)") : "");
        const plantPic = art("plant/" + c.plant);
        names.push(pn);
        if(plantPic){
          const front = c.frozen ? pic("ice_front", "ice front", "") : "";
          if(front) html += pic("ice_back", "ice", "");
          html += `<img class="pic-plant" src="${plantPic}" alt="">` + front;
          if(c.frozen && !front) html += `<div class="tile-sub">${t("(hielo)")}</div>`;
        } else {
          html += `<div class="tile-icon" style="background:${c.frozen ? "#bfe6f5" : "#7fd36a"}"></div><div class="tile-sub">${pn}</div>`;
        }
      }
      if(item){
        names.push(t(item.lbl));
        const small = c.plant && STANDS_UP.has(c.gridItem) && itemPic && art("icon/" + c.gridItem);
        if(small) html += `<img class="pic-under" src="${small}" alt="">`;
        else if(itemPic) html += itemPic;
        else if(c.plant) html += `<span class="tile-badge-br">${item.lbl}</span>`;
        else html += `<div class="tile-icon" style="background:${item.ic}"></div><div class="tile-sub">${item.lbl}</div>`;
      }
      if(c.mold){
        names.push(t("Moho"));
        if(!moldPic && !c.cart && !c.plant && !c.gridItem) html += `<div class="tile-sub">${t("Moho")}</div>`;
      }
      if(c.cart){
        names.push(t("Carro"));
        if(!cartPic && !c.plant && !c.gridItem) html += `<div class="tile-sub">${t("Carro")}</div>`;
      } else if(c.rail) names.push(t("Vía"));
      if(names.length) div.title = names.join(" · ");
      if(state.mods.flower){
        const f = state.mods.flowerCol;
        if(f % 1 ? x === f - 0.5 : x === f - 1) html += pic("flowers", "flower-line" + (f % 1 ? " mid" : ""), `<div class="flowers${f % 1 ? " mid" : ""}"></div>`);
      }
      div.innerHTML = html;
      const joint = div.querySelector(".rail-joint");
      if(joint){
        joint.onmousedown = (ev) => { if(ev.button === 0) ev.stopPropagation(); };
        joint.onclick = (ev) => { ev.stopPropagation(); toggleRailCut(x, y); };
      }
      board.appendChild(div);
    }
  }
  renderSodRolls(board);
  document.getElementById("boardStats").textContent =
    t("Objetos: {a} · Poder: {b} · Vías: {c} · Carros: {e} · Plantas: {d} (clic der. borra)", {a: nItems, b: nPower, c: nRails, d: nPlants, e: nCarts});
  const sb = document.getElementById("sodRowBar");
  sb.classList.toggle("hidden", state.stage !== "ModernStage");
  sb.querySelectorAll("select").forEach((s, idx) =>
    s.value = !state.sodRows[idx] ? (state.sodWalk[idx] ? "walk" : "bare") : state.sodRoll[idx] ? "roll" : "laid");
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
    if(bareRow(y)) continue;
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
  for(let x=0;x<9;x++){
    railSegments(x).forEach(s => {
      rails.push({ Column: x, RowStart: s.y0, RowEnd: s.y1 });
      for(let y=s.y0;y<=s.y1;y++) if(state.tiles[y][x].cart) railcarts.push({ Column: x, Row: y });
    });
  }
  /* Carts before plants, so a plant placed on a cart's tile finds the cart already there */
  if(rails.length) modules.push("RTID(Railcarts@CurrentLevel)");
  const moldMap = state.tiles.map((row, y) => row.map(c => c.mold && !bareRow(y) ? 1 : 0));
  const hasMold = moldMap.some(row => row.includes(1));
  if(hasMold) modules.push("RTID(Mold@CurrentLevel)");
  if(gridPlacements.length) modules.push("RTID(InitialGridItems@CurrentLevel)");
  if(powerTiles.length) modules.push("RTID(PowerTiles@CurrentLevel)");
  if(plantPlacements.length) modules.push("RTID(InitialPlants@CurrentLevel)");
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
    challengeObjs.push({ aliases:["ChFlower"], objclass:"StarChallengeZombieDistanceProps", objdata:{ TargetDistance: flowerSpot(m.flowerCol) } });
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
  /* Read by the port: the rows of Modern Day that have grass, and those where it is rolled out. The roll is the
   * tutorial's, whose levels ask for its pictures the same way. */
  if(state.stage === "ModernStage"){
    const grass = [0, 1, 2, 3, 4].filter(r => state.sodRows[r]), rolls = grass.filter(r => state.sodRoll[r]);
    if(grass.length < 5 || rolls.length) objects[0].objdata.SandboxSodRows = grass;
    const walk = [0, 1, 2, 3, 4].filter(r => !state.sodRows[r] && state.sodWalk[r]);
    if(walk.length) objects[0].objdata.SandboxSodZombieRows = walk;
    if(rolls.length){
      objects[0].objdata.SandboxSodRollRows = rolls;
      objects[0].objdata.ResourceGroupNames = ["SodRollGroup"];
    }
  }
  /* Only coins or nothing: the game reads FirstReward* on every win of a sandbox level. */
  if(state.reward === "big_coins") objects[0].objdata.FirstRewardParam = "big_moneybag";
  else if(state.reward === "none"){ objects[0].objdata.FirstRewardType = "none"; objects[0].objdata.FirstRewardParam = "none"; }
  /* Dialogues: the port answers the PVZ2SANDBOX_* narratives' lines from these lists. */
  const introLines = talkToGameLines(talkList("intro")), outroLines = talkToGameLines(talkList("outro"));
  if(introLines.length){ objects[0].objdata.FirstIntroNarrative = "PVZ2SANDBOX_INTRO"; objects[0].objdata.SandboxIntroLines = introLines; }
  if(outroLines.length){ objects[0].objdata.FirstOutroNarrative = "PVZ2SANDBOX_OUTRO"; objects[0].objdata.SandboxOutroLines = outroLines; }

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
  if(hasMold){
    if(serverStatus.version === "6.6.1"){
      objects.push({ aliases:["Mold"], objclass:"MoldColonyChallengeProps", objdata:{ Locations:"RTID(MoldMap@CurrentLevel)" } });
      objects.push({ aliases:["MoldMap"], objclass:"BoardGridMapProps", objdata:{ Values: moldMap } });
    } else {
      /* 4.5.2 only knows mold as whole columns from the house; the port keeps it to MoldTiles */
      const last = Math.max(...moldMap.map(row => row.lastIndexOf(1)));
      objects.push({ aliases:["Mold"], objclass:"StarChallengePlantBeforeLineProps", objdata:{ CannotPlantBeforeColumn: last + 1, MoldTiles: moldMap } });
    }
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
        if(z.row >= 1 && z.row <= 5 && !emptyRow(z.row - 1)) entry.Row = String(z.row);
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
            PortalRow: nearestSod(clamp((ev.row||3) - 1, 0, 4)),
            PortalType: ev.portal || "egypt"
          }
        });
      } else if(ev.kind === "dino"){
        waveObjs.push({
          aliases: [alias],
          objclass: "DinoWaveActionProps",
          objdata: {
            DinoRow: nearestSod(clamp((ev.row||3) - 1, 0, 4)),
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
  if(!doc || !Array.isArray(doc.objects)) throw new Error(t("JSON sin array objects"));
  const byAlias = {};
  let lvl = null, wmp = null, ls = null, conv = null;
  doc.objects.forEach(o => {
    if(o.objclass === "LevelDefinition") lvl = o.objdata || {};
    if(o.objclass === "WaveManagerProperties") wmp = o.objdata || {};
    if(o.objclass === "LastStandMinigameProperties") ls = o.objdata || {};
    if(o.objclass === "ConveyorSeedBankProperties") conv = o.objdata || {};
    if(Array.isArray(o.aliases)) o.aliases.forEach(a => byAlias[a] = o);
  });
  if(!lvl) throw new Error(t("No contiene LevelDefinition"));

  state.name = lvl.Name || t("Nivel Cargado");
  state.description = (lvl.Description != null) ? String(lvl.Description) : "";
  const sm = String(lvl.StageModule || "");
  const mStage = sm.match(/RTID\(([^@]+)@/);
  if(mStage && STAGES.some(s => s.id === mStage[1])) state.stage = mStage[1];
  state.mode = conv ? "conveyor" : (ls ? "last_stand" : "normal");
  state.sun = Number((ls && ls.StartingSun != null) ? ls.StartingSun : (lvl.StartingSun != null ? lvl.StartingSun : 500));
  state.plantfood = ls && ls.StartingPlantfood != null ? Number(ls.StartingPlantfood) : 0;
  state.mowers = Array.isArray(lvl.Modules) && lvl.Modules.some(m => String(m).includes("Mowers"));
  const rwType = String(lvl.FirstRewardType || "").toLowerCase(), rwParam = String(lvl.FirstRewardParam || "").toLowerCase();
  state.reward = rwType === "none" ? "none" : ((!rwType && rwParam === "big_moneybag") ? "big_coins" : "coins");
  state.talk = {intro: talkFromGameLines(lvl.SandboxIntroLines), outro: talkFromGameLines(lvl.SandboxOutroLines)};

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
  state.sodRows = [true, true, true, true, true];
  state.sodRoll = [false, false, false, false, false];
  state.sodWalk = [false, false, false, false, false];
  sodPlay = null;
  doc.objects.forEach(o => {
    if(!o || !o.objdata) return;
    if(o.objclass === "LevelDefinition" && Array.isArray(o.objdata.SandboxSodRows)){
      const rows = o.objdata.SandboxSodRows.map(Number);
      if(rows.some(r => r >= 0 && r < 5)) state.sodRows = state.sodRows.map((v, r) => rows.includes(r));
      if(Array.isArray(o.objdata.SandboxSodZombieRows)){
        const walk = o.objdata.SandboxSodZombieRows.map(Number);
        state.sodWalk = state.sodRows.map((v, r) => !v && walk.includes(r));
      }
      if(Array.isArray(o.objdata.SandboxSodRollRows)){
        const rolls = o.objdata.SandboxSodRollRows.map(Number);
        state.sodRoll = state.sodRows.map((v, r) => v && rolls.includes(r));
      }
    }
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
        if(x>=0 && x<9){
          for(let y=y0;y<=y1;y++) state.tiles[y][x].rail = true;
          state.tiles[y0][x].railCut = true;
          if(y1 < 4) state.tiles[y1 + 1][x].railCut = true;
        }
      });
      (Array.isArray(o.objdata.Railcarts) ? o.objdata.Railcarts : []).forEach(r => {
        const x = Number(r.Column), y = Number(r.Row);
        if(x>=0 && x<9 && y>=0 && y<5) state.tiles[y][x].cart = true;
      });
      for(let x=0;x<9;x++) tidyRails(x, -1);
    } else if(o.objclass === "MoldColonyChallengeProps"){
      const ref = String(o.objdata.Locations || ""), cols = ref.match(/Column(\d)_To_Column(\d)@/);
      const map = doc.objects.find(q => q && q.objclass === "BoardGridMapProps" && (q.aliases || []).some(a => ref.startsWith("RTID(" + a + "@")));
      readMold((x, y) => map ? (((map.objdata || {}).Values || [])[y] || [])[x] : !!cols && x >= +cols[1] && x <= +cols[2]);
    } else if(o.objclass === "StarChallengePlantBeforeLineProps"){
      const map = o.objdata.MoldTiles;
      readMold((x, y) => Array.isArray(map) ? (map[y] || [])[x] : x < Number(o.objdata.CannotPlantBeforeColumn));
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
      if(d.TargetDistance != null) state.mods.flowerCol = flowerSpot(d.TargetDistance);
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
  document.getElementById("inReward").value = state.reward || "coins";
  renderTalk();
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
    t("Total: <strong>{w} oleadas</strong> · <strong>{f} bandera(s)</strong><br>", {w: state.waves.length, f: flagCount}) +
    t("Cada <strong>{n}</strong> oleadas aparece una gran oleada con bandera.", {n: state.wavesPerFlag});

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
          <span>${t("Oleada {n}", {n: num})}</span>
          ${isFlag ? `<span class="flag-tag">${t("Bandera {n}", {n: flagNum})}</span>` : ""}
          ${w.events.length ? `<span class="ev-tag">${t(w.events.length === 1 ? "{n} evento" : "{n} eventos", {n: w.events.length})}</span>` : ""}
        </div>
        <div class="wave-meta">${t("{n} zombi(s)", {n: totalZ})}${w.plantfood ? " · " + t("+{n} de nutrientes", {n: w.plantfood}) : ""}</div>
      </div>
      `;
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
    isFlag ? t("Oleada {n} · bandera {f}", {n: num, f: Math.floor(num / state.wavesPerFlag)}) : t("Oleada {n}", {n: num});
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
        <button class="btn btn-sm btn-ic btn-quiet" onclick="stepZombieCount(${zi}, -999)" title="Quitar"><svg class="ic"><use href="#i-close"/></svg></button>`;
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
        body = `<strong>Tormenta de arena</strong>
          <div class="event-controls">
            Zombi: <select onchange="state.waves[${idx}].events[${ei}].zombie=this.value">
              ${ZOMBIES.map(z=>`<option value="${z.id}" ${z.id===ev.zombie?"selected":""}>${z.n}</option>`).join("")}
            </select>
            Cant: <input type="number" min="1" max="15" value="${ev.count}" style="width:52px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)">
          </div>`;
      } else if(ev.kind === "raiding"){
        body = `<strong>Incursión</strong>
          <div class="event-controls">Espadachines: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "botrain"){
        body = `<strong>Enjambre de robots</strong>
          <div class="event-controls">Cantidad: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "parachute"){
        body = `<strong>Lluvia de paracaídas</strong>
          <div class="event-controls">Cantidad: <input type="number" min="1" max="20" value="${ev.count}" style="width:56px" onchange="state.waves[${idx}].events[${ei}].count=parseInt(this.value||1,10)"></div>`;
      } else if(ev.kind === "portal"){
        const pts = [
          {id:"egypt",    n:"Antiguo Egipto"},
          {id:"future",   n:"Futuro lejano"},
          {id:"dark",     n:"Edad Oscura"},
          {id:"beach",    n:"Playa de la gran ola"},
          {id:"iceage",   n:"Cuevas congeladas"},
          {id:"eighties", n:"Vueltacasete de neón"}
        ];
        body = `<strong>Portal temporal</strong>
          <div class="event-controls">
            Tipo: <select onchange="state.waves[${idx}].events[${ei}].portal=this.value">
              ${pts.map(p=>`<option value="${p.id}" ${p.id===ev.portal?"selected":""}>${p.n}</option>`).join("")}
            </select>
            Col: <input type="number" min="1" max="9" value="${ev.col}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].col=parseInt(this.value||6,10)">
            Fila: <input type="number" min="1" max="5" value="${ev.row}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].row=parseInt(this.value||3,10)">
          </div>`;
      } else if(ev.kind === "dino"){
        const ds = ["raptor","stego","ptero","tyranno","ankylo"];
        body = `<strong>Dinosaurio</strong>
          <div class="event-controls">
            Tipo: <select onchange="state.waves[${idx}].events[${ei}].dino=this.value">
              ${ds.map(d=>`<option value="${d}" ${d===ev.dino?"selected":""}>${d}</option>`).join("")}
            </select>
            Fila: <input type="number" min="1" max="5" value="${ev.row}" style="width:48px" onchange="state.waves[${idx}].events[${ei}].row=parseInt(this.value||3,10)">
          </div>`;
      } else if(ev.kind === "tide"){
        body = `<strong>Cambio de marea</strong>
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
        body = `<strong>Cambiar música (Neón)</strong>
          <div class="event-controls">
            Pista: <select onchange="state.waves[${idx}].events[${ei}].jam=this.value">
              ${jams.map(j=>`<option value="${j.id}" ${j.id===ev.jam?"selected":""}>${j.n}</option>`).join("")}
            </select>
          </div>`;
      }
      card.innerHTML = body + `<button class="btn btn-sm btn-ic btn-quiet" onclick="removeWaveEvent(${ei})" title="Quitar"><svg class="ic"><use href="#i-close"/></svg></button>`;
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

/* ---- Dialogues: Crazy Dave, Penny and Dr. Zomboss, written as the game's own dialogue lines ---- */
const TALK_WHO = [
  {id:"crazydave", lbl:"Dave el loco"},
  {id:"winnie", lbl:"Penny"},
  {id:"zombossicon", lbl:"Dr. Zomboss"}
];
const TALK_MOOD = [
  {id:"SAY", lbl:"Normal"},
  {id:"EXCITED", lbl:"Emocionado"},
  {id:"PLAYFUL", lbl:"Juguetón"},
  {id:"TIRED", lbl:"Cansado"},
  {id:"SHOUT", lbl:"Gritando", only:"crazydave"}
];
const TALK_MAX = 30;

function talkList(kind){
  if(!state.talk) state.talk = {intro: [], outro: []};
  return state.talk[kind] || (state.talk[kind] = []);
}
function addTalkLine(kind){
  const list = talkList(kind);
  if(list.length >= TALK_MAX) return showToast(t("Máximo {n} líneas", {n: TALK_MAX}), true);
  const prev = list[list.length - 1];
  list.push({who: prev ? (prev.who === "crazydave" ? "winnie" : "crazydave") : "crazydave", mood: "SAY", text: ""});
  renderTalk();
  const box = document.getElementById(kind === "intro" ? "talkIntro" : "talkOutro");
  const areas = box.querySelectorAll("textarea");
  if(areas.length) areas[areas.length - 1].focus();
}
function setTalk(kind, i, key, val){
  const l = talkList(kind)[i];
  if(!l) return;
  l[key] = val;
  if(key === "who"){
    const m = TALK_MOOD.find(x => x.id === l.mood);
    if(val === "zombossicon" || (m && m.only && m.only !== val)) l.mood = "SAY";
    renderTalk();
  }
}
function moveTalk(kind, i, d){
  const list = talkList(kind), j = i + d;
  if(j < 0 || j >= list.length) return;
  [list[i], list[j]] = [list[j], list[i]];
  renderTalk();
}
function delTalk(kind, i){
  talkList(kind).splice(i, 1);
  renderTalk();
}
function renderTalk(){
  ["intro", "outro"].forEach(kind => {
    const box = document.getElementById(kind === "intro" ? "talkIntro" : "talkOutro");
    if(!box) return;
    box.innerHTML = "";
    talkList(kind).forEach((l, i) => {
      const card = document.createElement("div");
      card.className = "mod-card talk-line";
      const row = document.createElement("div");
      row.className = "mod-params";
      const who = document.createElement("select");
      TALK_WHO.forEach(w => who.add(new Option(t(w.lbl), w.id)));
      who.value = l.who;
      who.onchange = () => setTalk(kind, i, "who", who.value);
      const mood = document.createElement("select");
      TALK_MOOD.filter(m => !m.only || m.only === l.who).forEach(m => mood.add(new Option(t(m.lbl), m.id)));
      mood.value = l.mood;
      mood.disabled = l.who === "zombossicon";
      mood.onchange = () => setTalk(kind, i, "mood", mood.value);
      const sp = document.createElement("span");
      sp.className = "talk-spacer";
      const mk = (icon, title, fn, red) => {
        const b = document.createElement("button");
        b.className = "btn btn-sm btn-ic" + (red ? " btn-red" : "");
        b.title = t(title);
        b.innerHTML = '<svg class="ic"><use href="#' + icon + '"/></svg>';
        b.onclick = fn;
        return b;
      };
      row.append(who, mood, sp, mk("i-up", "Subir", () => moveTalk(kind, i, -1)),
                 mk("i-down", "Bajar", () => moveTalk(kind, i, 1)), mk("i-close", "Eliminar", () => delTalk(kind, i), true));
      const ta = document.createElement("textarea");
      ta.maxLength = 200;
      ta.placeholder = t("Lo que dice…");
      ta.value = l.text || "";
      ta.oninput = () => { l.text = ta.value; };
      card.append(row, ta);
      box.append(card);
    });
  });
}

/* The game's dialogue text: tags say who comes in, who goes, who speaks and how. Dave and Penny can share the
 * screen; Dr. Zomboss speaks from his corner icon, alone, as in the game's own levels. */
function talkToGameLines(list){
  const on = new Set(), out = [];
  list.forEach(l => {
    const text = String(l.text || "").replace(/[{}\[\]]/g, "").replace(/\s+/g, " ").trim();
    if(!text) return;
    let tags = "";
    const who = TALK_WHO.some(w => w.id === l.who) ? l.who : "crazydave";
    if(who === "zombossicon"){
      ["crazydave", "winnie"].forEach(n => { if(on.has(n)){ tags += "{NPC_EXIT:" + n + "}"; on.delete(n); } });
    } else if(on.has("zombossicon")){
      tags += "{NPC_EXIT:zombossicon}"; on.delete("zombossicon");
    }
    if(!on.has(who)){ tags += "{NPC_ENTER:" + who + "}"; on.add(who); }
    const m = TALK_MOOD.find(x => x.id === l.mood && (!x.only || x.only === who));
    tags += "{" + (who === "zombossicon" || !m ? "SAY" : m.id) + ":" + who + "}";
    out.push(tags + text);
  });
  return out;
}
function talkFromGameLines(lines){
  const out = [];
  (Array.isArray(lines) ? lines : []).forEach(raw => {
    const s = String(raw);
    let who = "", mood = "SAY", m;
    const re = /\{(SAY|EXCITED|PLAYFUL|TIRED|SHOUT)(?::([a-z]+))?\}/g;
    while((m = re.exec(s))){ mood = m[1]; if(m[2]) who = m[2]; }
    if(!who){ const e = /\{NPC_ENTER:([a-z]+)\}/.exec(s); who = e ? e[1] : "crazydave"; }
    who = who.replace(/icon$/, "") === "zomboss" ? "zombossicon" : who.replace(/icon$/, "");
    if(!TALK_WHO.some(w => w.id === who)) who = "crazydave";
    if(who === "zombossicon") mood = "SAY";
    out.push({who, mood, text: s.replace(/\{[^}]*\}/g, "").trim()});
  });
  return out.slice(0, TALK_MAX);
}

function renderAll(){
  renderWaveList();
  renderInspector();
}

function showToast(msg, isErr){
  const el = document.getElementById("toast");
  const m = /^JSON no válido: (.*)$/.exec(msg);
  el.textContent = m ? t("JSON no válido: {e}", {e: m[1]}) : t(msg);
  el.className = "toast show" + (isErr ? " err" : "");
  clearTimeout(window._toastTimer);
  window._toastTimer = setTimeout(() => el.className = "toast", 3200);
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
      txt.textContent = t("PvZ2 {v} · En el mapa (listo para probar)", {v: d.version});
    } else if(d.onMainMenu){
      dot.className = "dot ok";
      txt.textContent = t("PvZ2 {v} · En el menú principal (listo para probar)", {v: d.version});
    } else if(d.inLevel){
      dot.className = "dot warn";
      txt.textContent = t("PvZ2 {v} · En partida (sal al mapa para probar)", {v: d.version});
    } else {
      dot.className = "dot warn";
      txt.textContent = t("PvZ2 {v} · Abre el mapa de mundos", {v: d.version});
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
    if(d.ok) showToast(t("¡Nivel lanzado en PvZ2! ({n} bytes RTON)", {n: d.rtonBytes}));
    else showToast(d.error || "No se pudo lanzar el nivel", true);
  }catch(e){
    showToast("No se pudo conectar con PvZ2", true);
  }
}

async function saveLevel(){
  const def = (state.name || "mi_nivel").replace(/[^a-zA-Z0-9_\- ]/g, "").trim() || "mi_nivel";
  const name = prompt(t("Nombre del archivo .json (se guarda en userdata/sandbox/):"), def);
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
      showToast(t("Guardado como {f}", {f: d.filename}));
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
  }catch(e){ showToast(t("JSON inválido: {e}", {e: e.message}), true); }
}

async function openLoadModal(){
  await pollStatus();
  const list = document.getElementById("savedList");
  const files = serverStatus.savedLevels || [];
  if(files.length === 0){
    list.innerHTML = `<div style="color:var(--md-on-surf-v);padding:12px 0">${t('No hay niveles guardados en <code>userdata/sandbox/</code> todavía. Usa "Guardar .json" o abre un archivo de tu PC arriba.')}</div>`;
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
    showToast(t("Cargado: {f}", {f: fn}));
  }catch(e){ showToast(t("Error al cargar {f}", {f: fn}), true); }
}

function importLocalFile(input){
  const f = input.files && input.files[0];
  if(!f) return;
  const rd = new FileReader();
  rd.onload = () => {
    try{
      loadFromLevelJson(JSON.parse(rd.result));
      closeModal("loadModal");
      showToast(t("Importado: {f}", {f: f.name}));
    }catch(e){ showToast(t("JSON inválido: {e}", {e: e.message}), true); }
  };
  rd.readAsText(f);
  input.value = "";
}

function closeModal(id){ document.getElementById(id).classList.remove("open"); }

function toggleTheme(){
  const root = document.documentElement;
  const light = root.getAttribute("data-theme") === "light";
  root.setAttribute("data-theme", light ? "dark" : "light");
  document.getElementById("btnTheme").innerHTML = light ? '<svg class="ic"><use href="#i-sun"/></svg>' : '<svg class="ic"><use href="#i-moon"/></svg>';
  try{ localStorage.setItem("pvz2_sb_theme", light ? "dark" : "light"); }catch(e){}
}
try{
  if(localStorage.getItem("pvz2_sb_theme") === "light"){
    document.documentElement.setAttribute("data-theme", "light");
    document.getElementById("btnTheme").innerHTML = '<svg class="ic"><use href="#i-moon"/></svg>';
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
initFlowerSpots();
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
