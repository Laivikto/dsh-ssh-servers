    const CSS = `
      .dsh-ssh-root{
        --ssh-accent:var(--dsw-alias-brand-primary);
        --ssh-tint:color-mix(in srgb,var(--ssh-accent) 10%,transparent);
        --ssh-panel:var(--dsw-alias-bg-base);
        --ssh-surface:var(--dsw-alias-bg-layer-1);
        --ssh-raised:var(--dsw-alias-bg-layer-2);
        --ssh-line:var(--dsw-alias-border-l1);
        --ssh-text:var(--dsw-alias-label-primary);
        --ssh-muted:var(--dsw-alias-label-secondary);
        --ssh-edge:clamp(10px,1vw,16px);
        --ssh-radius:12px;
        scroll-padding-block-start:7.25rem;
        scrollbar-gutter:stable;
        font-variant-numeric:tabular-nums;
        box-sizing:border-box;display:flex;flex-direction:column;gap:12px;height:100%;padding:var(--ssh-edge);
        overflow:auto;color:var(--ssh-text);background:var(--ssh-panel);font-size:13px;line-height:1.5;container-type:inline-size;
      }
      .dsh-ssh-head{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}
      .dsh-ssh-title{margin:0;font-size:18px;line-height:1.35;font-weight:650;letter-spacing:-.025em}
      .dsh-ssh-chip::before{content:"";width:6px;height:6px;border-radius:50%;background:currentColor}
      .dsh-ssh-sub{margin:0;color:var(--dsw-alias-label-secondary);font-size:12px}
      .dsh-ssh-btn{appearance:none;border:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-1);color:var(--dsw-alias-label-primary);border-radius:8px;padding:6px 10px;font:inherit;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:6px;min-height:30px}
      .dsh-ssh-btn:hover:not(:disabled){background:var(--dsw-alias-bg-layer-2)}
      .dsh-ssh-btn:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:2px}
      .dsh-ssh-btn:disabled{opacity:.5;cursor:not-allowed}
      .dsh-ssh-btn-primary{background:var(--dsw-alias-button-primary-fill,var(--dsw-alias-brand-primary));border-color:var(--dsw-alias-button-primary-fill,var(--dsw-alias-brand-primary));color:var(--dsw-alias-label-on-color,#fff)}
      .dsh-ssh-btn-primary:hover:not(:disabled){background:var(--dsw-alias-button-primary-hover,var(--dsw-alias-brand-primary));border-color:var(--dsw-alias-button-primary-hover,var(--dsw-alias-brand-primary))}
      .dsh-ssh-btn-danger{color:var(--dsw-alias-state-error-primary);border-color:color-mix(in srgb,var(--dsw-alias-state-error-primary) 40%,transparent)}
      .dsh-ssh-btn-ghost{border-color:transparent;background:transparent}
      .dsh-ssh-sr{position:absolute;width:1px;height:1px;padding:0;margin:-1px;overflow:hidden;clip:rect(0,0,0,0);white-space:nowrap;border:0}
      .dsh-ssh-empty{border:1px dashed var(--dsw-alias-border-l2);border-radius:10px;padding:16px;color:var(--dsw-alias-label-secondary);background:var(--dsw-alias-bg-layer-1)}
      .dsh-ssh-empty strong{display:block;color:var(--dsw-alias-label-primary);margin-bottom:4px}
      .dsh-ssh-note{font-size:11px;color:var(--dsw-alias-label-secondary)}
      .dsh-ssh-card{display:flex;flex-direction:column;position:relative;gap:12px;padding:14px;border:1px solid var(--ssh-line);border-radius:var(--ssh-radius);background:var(--ssh-surface)}
      .dsh-ssh-card-top{display:flex;align-items:flex-start;justify-content:space-between;flex-wrap:wrap;gap:6px}
      .dsh-ssh-name{font-weight:650;font-size:15px;line-height:1.45;overflow-wrap:anywhere;text-align:start}
      .dsh-ssh-target{color:var(--dsw-alias-label-secondary);font-size:13px;line-height:1.35;word-break:break-all;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;letter-spacing:.01em;font-variant-numeric:tabular-nums}
      .dsh-ssh-chip{display:inline-flex;align-items:center;gap:5px;border:1px solid transparent;border-radius:20px;padding:2px 8px;font-size:11px;color:var(--dsw-alias-label-secondary);background:color-mix(in srgb,currentColor 7%,transparent)}
      .dsh-ssh-chip-ok{color:var(--dsw-alias-state-success-primary);border-color:color-mix(in srgb,var(--dsw-alias-state-success-primary) 40%,transparent)}
      .dsh-ssh-chip-warn{color:var(--dsw-alias-state-warn-primary);border-color:color-mix(in srgb,var(--dsw-alias-state-warn-primary) 40%,transparent)}
      .dsh-ssh-target-row{display:inline-flex;align-items:center;gap:4px;box-sizing:border-box;min-width:0;max-width:100%;margin-top:4px}
      .dsh-ssh-eye-inline{flex:0 0 auto;display:inline-flex;align-items:center;justify-content:center;width:26px;height:26px;padding:0;min-height:0;border:none;background:none;box-shadow:none;color:var(--dsw-alias-label-secondary);cursor:pointer;opacity:.85;transition:opacity .12s,color .12s}
      .dsh-ssh-eye-inline:hover{opacity:1;color:var(--dsw-alias-label-primary)}
      .dsh-ssh-eye-inline:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:1px}
      .dsh-ssh-eye-inline[aria-pressed="true"]{color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-eye-row{display:flex;align-items:center;gap:6px;margin-bottom:2px}
      .dsh-ssh-eye{appearance:none;border:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-1);border-radius:6px;cursor:pointer;font-size:13px;line-height:1;padding:3px 6px;min-height:24px}
      .dsh-ssh-eye:hover{background:var(--dsw-alias-bg-layer-2)}
      .dsh-ssh-eye[aria-pressed="true"]{border-color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-eye-hint{font-size:11px;color:var(--dsw-alias-label-secondary)}
      .dsh-ssh-addresses{display:flex;flex-direction:column;gap:3px;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:11.5px;color:var(--dsw-alias-label-secondary);word-break:break-all}
      .dsh-ssh-address-row{display:flex;gap:6px;align-items:flex-start}
      .dsh-ssh-family{color:var(--dsw-alias-label-secondary);flex:0 0 auto;font-family:inherit}
      .dsh-ssh-actions{display:flex;flex-wrap:wrap;align-items:center;gap:6px}
      .dsh-ssh-actions .dsh-ssh-spacer{flex:1 1 auto}
      .dsh-ssh-form{border:1px solid var(--dsw-alias-border-l2);border-radius:10px;background:var(--dsw-alias-bg-layer-1);padding:10px;display:flex;flex-direction:column;gap:9px}
      .dsh-ssh-keyrow{display:flex;gap:6px;align-items:stretch}
      .dsh-ssh-keyrow input{flex:1 1 auto;min-width:0}
      .dsh-ssh-browse{flex:0 0 auto;white-space:nowrap}
      .dsh-ssh-keylist{margin-top:6px;border:1px solid var(--dsw-alias-border-l1);border-radius:8px;background:var(--dsw-alias-bg-layer-1);padding:6px;max-height:190px;overflow:auto}
      .dsh-ssh-keyhead{display:flex;justify-content:space-between;align-items:center;gap:8px;font-size:11px;color:var(--dsw-alias-label-secondary);padding:2px 4px 6px;word-break:break-all}
      .dsh-ssh-keyitems{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:2px}
      .dsh-ssh-keyitem{appearance:none;width:100%;text-align:left;border:1px solid transparent;background:transparent;color:var(--dsw-alias-label-primary);border-radius:6px;padding:5px 7px;font:inherit;font-size:12px;cursor:pointer;display:flex;justify-content:space-between;gap:10px;align-items:center}
      .dsh-ssh-keyitem:hover{background:var(--dsw-alias-bg-layer-2);border-color:var(--dsw-alias-border-l1)}
      .dsh-ssh-keyitem.is-key{font-weight:600}
      .dsh-ssh-keyname{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
      .dsh-ssh-keysize{flex:0 0 auto;font-size:11px;color:var(--dsw-alias-label-secondary)}
      .dsh-ssh-keyempty{font-size:11.5px;color:var(--dsw-alias-label-secondary);padding:6px}
      .dsh-ssh-namecheck{color:var(--dsw-alias-state-success-primary,#22c55e);font-weight:700;margin-right:2px}
      .dsh-ssh-namecross{color:var(--dsw-alias-state-error-primary,#ef4444);font-weight:700;margin-right:2px}
      .dsh-ssh-chip-error{border-color:var(--dsw-alias-state-error-primary,#ef4444);color:var(--dsw-alias-state-error-primary,#ef4444)}
      .dsh-ssh-chip-idle{border-color:var(--dsw-alias-border-l1);color:var(--dsw-alias-label-secondary)}
      /* 卡片内就地展开的文件浏览区块 */
      .dsh-fs-section{display:flex;flex-direction:column;gap:8px;min-width:0}
      .dsh-fs-section-head{display:flex;align-items:flex-start;gap:8px;justify-content:space-between;min-width:0}
      .dsh-fs-section-head>div{min-width:0}
      .dsh-fs-section-head>button{flex:none}
      .dsh-fs-section-title{margin:0;font-size:12px;font-weight:600;color:var(--dsw-alias-label-primary)}
      .dsh-fs-section-sub{margin:2px 0 0;font-size:10.5px;color:var(--dsw-alias-label-secondary);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
      .dsh-fs-pathbar{display:flex;align-items:center;gap:6px}
      .dsh-fs-path{flex:1 1 auto;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;background:var(--dsw-alias-bg-layer-1);border:1px solid var(--dsw-alias-border-l1);border-radius:7px;padding:5px 8px;font-size:11.5px;color:var(--dsw-alias-label-primary)}
      .dsh-fs-toolbar{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
      .dsh-fs-filter{flex:1 1 auto;min-width:0;border:1px solid var(--dsw-alias-border-l1);border-radius:7px;background:var(--dsw-alias-bg-base);color:var(--dsw-alias-label-primary);padding:5px 8px;font:inherit;font-size:12px;min-height:28px}
      .dsh-fs-sort{border:1px solid var(--dsw-alias-border-l1);border-radius:7px;background:var(--dsw-alias-bg-base);color:var(--dsw-alias-label-primary);padding:5px 6px;font:inherit;font-size:12px;min-height:28px}
      .dsh-fs-table{
        --file-row:40px;--file-heading:36px;
        max-block-size:calc(7 * var(--file-row) + var(--file-heading) + 2px);
        box-sizing:border-box;overflow:auto;scrollbar-width:thin;
        border:1px solid var(--ssh-line);border-radius:8px;background:var(--ssh-surface);
      }
      .dsh-fs-table:focus-visible{outline:2px solid var(--ssh-accent);outline-offset:1px}
      .dsh-fs-row{display:grid;grid-template-columns:minmax(0,1fr) 72px 110px 56px;gap:6px;align-items:center;padding:6px 8px;font-size:12px;border-top:1px solid var(--dsw-alias-border-l1);min-width:0}
      .dsh-fs-row:first-child{border-top:none}
      .dsh-fs-row-head{font-size:11px;font-weight:600;color:var(--dsw-alias-label-secondary);background:var(--dsw-alias-bg-layer-2);position:sticky;top:0;z-index:1}
      .dsh-fs-row:not(.dsh-fs-row-head):hover{background:var(--dsw-alias-bg-layer-2)}
      .dsh-fs-name{display:flex;align-items:center;gap:5px;min-width:0}
      .dsh-fs-icon{flex:0 0 auto;font-size:12px;line-height:1}
      .dsh-fs-label{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;min-width:0;cursor:default}
      .dsh-fs-row.is-dir .dsh-fs-label{cursor:pointer;color:var(--dsw-alias-brand-primary)}
      .dsh-fs-row.is-dir .dsh-fs-icon{cursor:pointer}
      .dsh-fs-label:focus-visible,.dsh-fs-icon:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:1px;border-radius:3px}
      .dsh-fs-dl{flex:0 0 auto;appearance:none;border:1px solid transparent;background:transparent;color:var(--dsw-alias-label-secondary);border-radius:5px;cursor:pointer;font-size:12px;padding:0 4px;line-height:1.4;margin-left:auto}
      .dsh-fs-dl:hover{color:var(--dsw-alias-brand-primary);border-color:var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-base)}
      .dsh-fs-size,.dsh-fs-time,.dsh-fs-type{color:var(--dsw-alias-label-secondary);overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:11px}
      .dsh-fs-time{font-variant-numeric:tabular-nums}
      .dsh-fs-label.is-file{cursor:pointer}
      .dsh-fs-label.is-file:hover{color:var(--dsw-alias-brand-primary);text-decoration:underline;text-underline-offset:2px}
      .dsh-fs-preview{display:flex;flex-direction:column;border:1px solid var(--dsw-alias-border-l1);border-radius:8px;background:var(--dsw-alias-bg-layer-1);overflow:hidden}
      .dsh-fs-preview-head{display:flex;align-items:center;gap:8px;padding:7px 9px;border-bottom:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-2);min-width:0}
      .dsh-fs-preview-name{font-size:12px;font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;min-width:0;flex:1 1 auto}
      .dsh-fs-preview-meta{font-size:10.5px;color:var(--dsw-alias-label-secondary);flex:0 0 auto;font-variant-numeric:tabular-nums}
      .dsh-fs-preview-note{padding:4px 9px;font-size:10.5px;color:var(--dsw-alias-state-warn-primary);background:color-mix(in srgb,var(--dsw-alias-state-warn-primary) 8%,transparent)}
      .dsh-fs-preview-body{margin:0;padding:9px;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:12px;line-height:1.65;white-space:pre;overflow:auto;max-height:44vh;color:var(--dsw-alias-label-primary);tab-size:4}
      .dsh-fs-preview-image{display:flex;align-items:center;justify-content:center;padding:10px;overflow:auto;max-height:44vh;background:var(--dsw-alias-bg-base)}
      .dsh-fs-preview-image img{max-width:100%;max-height:40vh;object-fit:contain;border-radius:4px}
      .dsh-fs-loading{padding:14px;text-align:center;font-size:12px;color:var(--dsw-alias-label-secondary)}
      .dsh-ssh-field{display:flex;flex-direction:column;gap:4px;min-width:0}
      .dsh-ssh-field label,.dsh-ssh-legend{font-size:11.5px;color:var(--dsw-alias-label-secondary);font-weight:600}
      .dsh-ssh-field :is(input:not([type="checkbox"],[type="radio"]),select){box-sizing:border-box;width:100%;border:1px solid var(--dsw-alias-border-l1);border-radius:7px;background:var(--dsw-alias-bg-base);color:var(--dsw-alias-label-primary);padding:6px 8px;font:inherit;font-size:12px;min-height:30px}
      .dsh-ssh-hostkey{margin:0;padding:0;border:0}
      .dsh-ssh-hostkey legend{padding:0;margin-bottom:4px}
      .dsh-ssh-hostkey label{display:flex;align-items:center;gap:8px;padding:6px 8px;border:1px solid var(--dsw-alias-border-l1);border-radius:7px;background:var(--dsw-alias-bg-base);color:var(--dsw-alias-label-primary);cursor:pointer}
      .dsh-ssh-hostkey label:has(input:checked){border-color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-hostkey input[type=radio]{width:auto;min-height:0;margin:0;accent-color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-field input:focus,.dsh-ssh-field select:focus{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:1px}
      .dsh-ssh-grid2{display:grid;grid-template-columns:minmax(0,1fr) 76px;gap:8px}
      .dsh-ssh-seg{display:flex;border:1px solid var(--dsw-alias-border-l1);border-radius:8px;overflow:hidden;background:var(--dsw-alias-bg-base)}
      .dsh-ssh-seg button{appearance:none;flex:1;border:0;border-right:1px solid var(--dsw-alias-border-l1);background:transparent;color:var(--dsw-alias-label-secondary);padding:6px 8px;font:inherit;font-size:11.5px;cursor:pointer;min-height:30px}
      .dsh-ssh-seg button:last-child{border-right:0}
      .dsh-ssh-seg button[aria-pressed="true"]{background:var(--dsw-alias-bg-layer-2);color:var(--dsw-alias-label-primary);font-weight:600}
      .dsh-ssh-seg button:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:-2px}
      .dsh-ssh-banner{display:flex;align-items:flex-start;justify-content:space-between;gap:8px;border-radius:8px;padding:8px;background:color-mix(in srgb,var(--dsw-alias-state-error-primary) 9%,transparent);color:var(--dsw-alias-state-error-primary);font-size:12px;white-space:pre-wrap;word-break:break-word}
      .dsh-ssh-ok{color:var(--dsw-alias-state-success-primary);font-size:11.5px}
      .dsh-ssh-header-btn{appearance:none;border:1px solid var(--dsw-alias-border-l1);background:var(--dsw-alias-bg-layer-1);color:var(--dsw-alias-label-secondary);border-radius:7px;height:28px;display:inline-flex;align-items:center;justify-content:center;gap:4px;cursor:pointer;padding:0 8px;font:inherit;font-size:11px;font-weight:600;letter-spacing:.02em;line-height:1;white-space:nowrap}
      .dsh-ssh-header-btn:hover{background:var(--dsw-alias-bg-layer-2);color:var(--dsw-alias-label-primary)}
      .dsh-ssh-header-btn:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:2px}
      .dsh-ssh-header-btn svg{flex:0 0 auto;display:block}
      .dsh-ssh-head>div{display:flex;flex-wrap:wrap;align-items:center;gap:4px 10px;flex:1 1 8rem;min-width:0}
      .dsh-ssh-card-top>div{min-width:0;max-width:100%}
      .dsh-ssh-btn{box-sizing:border-box;max-width:100%;min-height:32px;line-height:1.3;white-space:normal;overflow-wrap:anywhere}
      .dsh-ssh-btn[aria-pressed="true"]{color:var(--dsw-alias-brand-primary);border-color:currentColor}
      .dsh-ssh-root summary{cursor:pointer;padding:5px 0;color:var(--dsw-alias-label-secondary)}
      .dsh-ssh-root summary:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:2px}
      .dsh-ssh-utilities[open]>summary{margin-bottom:6px}
      .dsh-ssh-tools{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(150px,100%),1fr));gap:7px}
      .dsh-ssh-tools :is(input,select){min-width:0;width:100%;box-sizing:border-box}
      .dsh-ssh-card details ul{padding-inline-start:20px;max-height:14rem;overflow:auto;overflow-wrap:anywhere}
      .dsh-ssh-card .dsh-ssh-note{font-size:12px;line-height:1.55}
      .dsh-ssh-section{border-top:1px solid var(--dsw-alias-border-l1);min-width:0}
      .dsh-ssh-section>summary,.dsh-ssh-section>.dsh-ssh-fs-toggle{
        display:flex;align-items:center;gap:10px;box-sizing:border-box;width:100%;min-height:36px;
        margin:0;padding:6px 4px;list-style:none;border:0;border-radius:6px;background:transparent;
        font:inherit;font-size:13px;font-weight:650;line-height:20px;text-align:start;
        color:var(--dsw-alias-label-primary);cursor:pointer;overflow-wrap:anywhere;
      }
      .dsh-ssh-section>summary::-webkit-details-marker{display:none}
      .dsh-ssh-section>summary::before,.dsh-ssh-section>.dsh-ssh-fs-toggle::before{
        content:"";flex:none;width:6px;height:6px;margin-inline:2px 3px;color:var(--dsw-alias-label-secondary);
        border-block-start:1.5px solid;border-inline-end:1.5px solid;transform:rotate(45deg);
      }
      .dsh-ssh-section[open]>summary::before,.dsh-ssh-fs-toggle[aria-expanded="true"]::before{transform:rotate(135deg)}
      .dsh-ssh-section>summary:hover,.dsh-ssh-section>.dsh-ssh-fs-toggle:hover{background:var(--dsw-alias-bg-layer-2)}
      .dsh-ssh-section[open]>summary{margin-bottom:8px}
      .dsh-ssh-section>.dsh-ssh-fs-toggle:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:2px}
      .dsh-ssh-root:dir(rtl) .dsh-ssh-section:not([open])>summary::before,
      .dsh-ssh-root:dir(rtl) .dsh-ssh-fs-toggle[aria-expanded="false"]::before{transform:rotate(-45deg)}
      .dsh-ssh-card-content{padding-top:8px;min-width:0}
      .dsh-ssh-snapshot-body{display:grid;gap:12px;min-width:0}
      .dsh-ssh-config .dsh-ssh-muted-placeholder::placeholder{opacity:.62}
      .dsh-ssh-overview{min-width:0}
      .dsh-ssh-overview-name{flex:1 1 8rem;min-width:0;overflow-wrap:anywhere}
      .dsh-ssh-compare{overflow:auto;max-height:24rem;border:1px solid var(--dsw-alias-border-l1);border-radius:8px}
      .dsh-ssh-compare table{width:100%;border-collapse:collapse;font-size:12px}
      .dsh-ssh-compare caption,.dsh-ssh-compare th,.dsh-ssh-compare td{padding:6px 8px;text-align:start;vertical-align:top}
      .dsh-ssh-compare th,.dsh-ssh-compare td{border-block-start:1px solid var(--dsw-alias-border-l1)}
      .dsh-ssh-version{padding-block:8px;border-block-start:1px solid var(--ssh-line)}
      .dsh-ssh-metrics{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(150px,100%),1fr));gap:7px;margin:0}
      .dsh-ssh-metric{min-width:0;padding:10px;border-radius:8px;background:var(--dsw-alias-bg-layer-1);font-variant-numeric:tabular-nums}
      .dsh-ssh-metric dd{margin:4px 0 0;font-size:13px;font-weight:620;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
      .dsh-ssh-config label{display:grid;gap:4px}
      .dsh-ssh-tracking input[type="checkbox"]{width:auto;min-height:auto;accent-color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-tracking{display:flex;align-items:flex-start;gap:6px}
      .dsh-ssh-diagnostic-list{display:grid;gap:5px}
      .dsh-ssh-diagnostic-list .dsh-fs-preview-body{max-height:12rem;overflow:auto}
      .dsh-ssh-root>*,.dsh-ssh-card>*{min-width:0;flex-shrink:0}
      .dsh-ssh-topbar{position:sticky;inset-block-start:calc(-1 * var(--ssh-edge));z-index:2;display:grid;gap:11px;
        margin-block-start:calc(-1 * var(--ssh-edge));padding:var(--ssh-edge) 0 12px;background:var(--ssh-panel);border-block-end:1px solid var(--ssh-line)}
      .dsh-ssh-host-list{display:grid;grid-template-columns:minmax(0,1fr);gap:12px}
      .dsh-ssh-action-bar{padding:8px;border:1px solid var(--dsw-alias-border-l1);border-radius:8px;background:var(--dsw-alias-bg-layer-1)}
      .dsh-ssh-topbar .dsh-ssh-tools{grid-template-columns:minmax(0,1fr) minmax(6rem,32%)}
      .dsh-ssh-search:only-child{grid-column:1/-1}
      .dsh-ssh-topbar .dsh-ssh-tools :is(input,select){min-height:34px;background:var(--dsw-alias-bg-layer-1);font-size:13px}
      .dsh-ssh-card-top>div:first-child{flex:1 1 9rem}
      .dsh-ssh-utilities:not([open]){background:transparent;padding:3px 8px;border-color:transparent}
      .dsh-ssh-utilities:not([open]):hover,.dsh-fs-row:not(.dsh-fs-row-head):is(:hover,:focus-within){background:var(--ssh-tint)}
      .dsh-fs-row.is-dir .dsh-fs-label{font-weight:600}
      .dsh-fs-preview-body mark{background:#ffdf80;color:#382902;border-radius:2px}
      @media (max-height:480px){.dsh-ssh-topbar{position:static}}
      @container (max-width:275px){
        .dsh-ssh-topbar .dsh-ssh-tools{grid-template-columns:1fr}
        .dsh-ssh-topbar{position:static}
      }
      .dsh-ssh-project-row{display:flex;align-items:center;flex-wrap:wrap;gap:6px;padding:6px 0;border-block-start:1px solid var(--dsw-alias-border-l1)}
      .dsh-ssh-project-row>span{flex:1 1 100%;font-family:ui-monospace,monospace;overflow-wrap:anywhere}
      .dsh-ssh-utilities,.dsh-ssh-form,.dsh-ssh-snapshot-body,.dsh-fs-transfer{padding:10px;border:1px solid var(--dsw-alias-border-l1);border-radius:10px;background:var(--dsw-alias-bg-layer-1)}
      .dsh-ssh-snapshot-body,.dsh-fs-transfer{background:var(--dsw-alias-bg-base)}
      .dsh-ssh-utilities[open]{display:grid;gap:8px;overflow-wrap:anywhere}
      .dsh-ssh-utilities>label{display:flex;align-items:flex-start;gap:5px}
      .dsh-ssh-root :is(input[type=checkbox],progress){accent-color:var(--dsw-alias-brand-primary)}
      .dsh-ssh-banner{flex-wrap:wrap}
      .dsh-ssh-banner>span{flex:1 1 10rem;min-width:0;overflow-wrap:anywhere}
      .dsh-fs-filter{box-sizing:border-box;flex:1 1 9rem}
      .dsh-fs-toggle-filter{display:inline-flex;align-items:center;gap:4px;min-height:32px;cursor:pointer}
      .dsh-fs-toolbar :is(input,select):focus-visible,.dsh-fs-dl:focus-visible,.dsh-ssh-eye:focus-visible{outline:2px solid var(--dsw-alias-brand-primary);outline-offset:1px}
      .dsh-fs-dl{min-width:26px;min-height:26px}
      .dsh-fs-transfer{min-width:0}
      .dsh-fs-transfer summary{font-weight:650}
      .dsh-ssh-card .dsh-fs-transfer ul{list-style:none;padding:0;margin:0}
      .dsh-fs-transfer li{display:flex;align-items:center;flex-wrap:wrap;gap:5px;padding:6px 0;border-block-start:1px solid var(--dsw-alias-border-l1)}
      .dsh-fs-transfer-name{flex:1 1 7rem;min-width:0;overflow-wrap:anywhere}
      .dsh-fs-transfer-status{font-size:11px;color:var(--dsw-alias-label-secondary)}
      .dsh-fs-transfer-status[data-result="Failed"]{color:var(--dsw-alias-state-error-primary)}
      .dsh-fs-transfer-status[data-result="Ok"]{color:var(--dsw-alias-state-success-primary)}
      .dsh-fs-upload-progress{display:grid;gap:4px;margin:6px 0}
      .dsh-fs-upload-progress progress{width:100%}
      .dsh-fs-find{padding:7px;border-block-end:1px solid var(--dsw-alias-border-l1)}
      .dsh-ssh-health-warning{background:color-mix(in srgb,currentColor 7%,transparent);border-radius:4px;margin:0;padding:7px 9px;border-inline-start:2px solid currentColor;color:var(--dsw-alias-state-warn-primary);overflow-wrap:anywhere}
      .dsh-ssh-probe-results{display:grid;grid-template-columns:1fr auto;gap:4px 10px;margin:0}
      .dsh-ssh-probe-results dd{margin:0;font-weight:600}
      .dsh-ssh-project-row>button{justify-content:flex-start;text-align:start;overflow-wrap:anywhere}
      @container (max-width:420px){
        .dsh-fs-table{--file-row:52px;--file-heading:0px}
        .dsh-fs-row:not(.dsh-fs-row-head){grid-template-columns:max-content minmax(0,1fr) max-content;grid-template-rows:28px 17px;gap:0 9px;padding-block:3px}
        .dsh-fs-row-head{display:none}
        .dsh-fs-name{grid-column:1/-1}
        .dsh-fs-preview-head{flex-wrap:wrap}
        .dsh-fs-preview-name{flex-basis:60%}
      }
      @container (max-width:340px){
        .dsh-ssh-card{padding:10px;gap:8px}
        .dsh-ssh-card .dsh-ssh-spacer{display:none}
        .dsh-ssh-actions{row-gap:6px}
        .dsh-ssh-grid2{grid-template-columns:1fr}
        .dsh-fs-filter{flex-basis:100%}
      }
      .dsh-ssh-head>div{display:block;flex:1 1 7rem}
      .dsh-ssh-head .dsh-ssh-sub{margin-block-start:3px}
      .dsh-ssh-head:has(.dsh-ssh-share){display:grid;grid-template-columns:minmax(0,1fr) auto minmax(0,1fr);gap:6px}
      .dsh-ssh-head:has(.dsh-ssh-share)>button:last-child{justify-self:end}
      .dsh-ssh-root .dsh-ssh-head .dsh-ssh-share{
        min-height:34px;padding:5px 9px;gap:6px;font-size:12px;font-weight:600;
        background:var(--ssh-tint);border-color:color-mix(in srgb,var(--ssh-accent) 28%,transparent);
      }
      .dsh-ssh-root .dsh-ssh-share:hover:not(:disabled){border-color:var(--ssh-accent);background:var(--ssh-raised)}
      .dsh-ssh-share svg{color:var(--ssh-accent)}
      .dsh-ssh-share-count{border-radius:10px;min-width:18px;padding:1px 4px;box-sizing:border-box;background:var(--ssh-surface);font-size:11px;font-variant-numeric:tabular-nums}
      @container (max-width:330px){
        .dsh-ssh-head:has(.dsh-ssh-share) button svg{display:none}
        .dsh-ssh-root .dsh-ssh-head:has(.dsh-ssh-share) button{padding-inline:5px;font-size:12px;gap:3px}
      }
      @container (max-width:255px){
        .dsh-ssh-head:has(.dsh-ssh-share){grid-template-columns:minmax(0,1fr) auto}
        .dsh-ssh-head .dsh-ssh-share{grid-column:1/-1;grid-row:2}
      }
      .dsh-ssh-card[data-connected="true"]{
        border-color:color-mix(in srgb,var(--dsw-alias-state-success-primary) 25%,var(--ssh-line));
      }
      .dsh-ssh-card-top{align-items:flex-start;gap:8px}
      .dsh-ssh-card-top>div:first-child{flex-basis:8rem}
      .dsh-ssh-card-status{display:flex;align-items:center;gap:6px;max-inline-size:100%}
      .dsh-ssh-card-status .dsh-ssh-icon-control{inline-size:30px;block-size:30px}
      .dsh-ssh-name{display:flex;align-items:baseline;gap:8px;line-height:1.35}
      .dsh-ssh-name input{margin:0;align-self:center;flex:none}
      .dsh-ssh-name[draggable="true"]{cursor:grab}
      .dsh-ssh-name[draggable="true"]:active{cursor:grabbing}
      .dsh-ssh-target-row{align-self:flex-start;gap:5px;margin-block-start:0;padding:1px 7px 1px 2px;background:var(--ssh-panel);border-radius:7px}
      .dsh-ssh-target{font-size:12px;overflow-wrap:anywhere;word-break:normal}
      .dsh-ssh-root :is(.dsh-ssh-btn,.dsh-ssh-icon-control,.dsh-ssh-fs-toggle,.dsh-fs-dl){
        transition:background-color .12s,border-color .12s,color .12s;
      }
      .dsh-ssh-root .dsh-ssh-btn{padding:5px 10px;min-height:32px;font-weight:500;line-height:1.35}
      .dsh-ssh-root .dsh-ssh-btn-primary{min-height:34px;font-weight:650}
      .dsh-ssh-btn:active:not(:disabled),.dsh-ssh-icon-control:active{filter:brightness(.91)}
      .dsh-ssh-search{position:relative;min-width:0}
      .dsh-ssh-search>svg{position:absolute;inset-inline-start:10px;inset-block-start:9px;color:var(--ssh-muted);pointer-events:none}
      .dsh-ssh-topbar .dsh-ssh-search>input{padding-inline-start:32px}
      .dsh-ssh-connect-actions{gap:7px;align-items:flex-start}
      .dsh-ssh-connect-actions>.dsh-ssh-btn-primary{
        background:var(--ssh-tint);color:var(--ssh-text);
        border-color:color-mix(in srgb,var(--ssh-accent) 32%,var(--ssh-line));padding-inline:13px;
      }
      .dsh-ssh-connect-actions>.dsh-ssh-btn-primary:hover:not(:disabled){
        background:color-mix(in srgb,var(--ssh-accent) 18%,var(--ssh-panel));border-color:var(--ssh-accent);
      }
      .dsh-ssh-icon-control{
        list-style:none;box-sizing:border-box;display:grid;place-items:center;inline-size:34px;block-size:34px;
        border:1px solid var(--ssh-line);border-radius:8px;background:var(--ssh-panel);color:var(--ssh-muted);cursor:pointer;
      }
      .dsh-ssh-more{position:relative;margin-inline-start:auto}
      .dsh-ssh-more>summary{padding:0}
      .dsh-ssh-more>summary::-webkit-details-marker{display:none}
      .dsh-ssh-icon-control:is(:hover,.dsh-ssh-more[open]>summary){background:var(--ssh-raised);color:var(--ssh-text)}
      .dsh-ssh-more-actions{
        position:absolute;z-index:1;inset-block-start:calc(100% + 5px);inset-inline-end:0;display:grid;gap:3px;
        inline-size:max-content;max-inline-size:min(240px,calc(100cqw - 34px));padding:5px;
        border:1px solid var(--ssh-line);border-radius:9px;background:var(--ssh-surface);box-shadow:0 6px 20px rgb(0 0 0 / 19%);
      }
      .dsh-ssh-more-actions>.dsh-ssh-btn{justify-content:flex-start;text-align:start}
      .dsh-ssh-card-tools{
        display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,5.5em),1fr));grid-auto-rows:1fr;
        gap:3px;padding:4px;background:var(--ssh-panel);border-radius:9px;box-shadow:inset 0 0 0 1px var(--ssh-line);
      }
      .dsh-ssh-root .dsh-ssh-card-tools>button{
        appearance:none;display:flex;align-items:center;justify-content:center;cursor:pointer;font:inherit;font-weight:500;
        margin:0;min-width:0;min-height:32px;padding:5px 4px;font-size:12px;line-height:1.4;border-radius:6px;
        border:1px solid transparent;background:transparent;color:var(--ssh-muted);text-wrap:balance;
      }
      .dsh-ssh-root .dsh-ssh-card-tools>button:hover:not(:disabled){background:var(--ssh-raised);color:var(--ssh-text)}
      .dsh-ssh-card-tools>button:focus-visible{outline:2px solid var(--ssh-accent);outline-offset:1px}
      .dsh-ssh-root .dsh-ssh-card-tools>button:is([aria-expanded=true],[aria-pressed=true]){
        background:var(--ssh-surface);border-color:var(--ssh-line);color:var(--ssh-text);font-weight:600;box-shadow:0 1px 3px rgb(0 0 0 / 10%);
      }
      .dsh-ssh-manage{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:2px 6px;padding:4px;background:var(--ssh-panel);border-radius:9px}
      .dsh-ssh-manage .dsh-ssh-btn{justify-content:flex-start;gap:8px;min-height:36px;padding:7px 9px;border:0;background:transparent;text-align:start;font-size:12.5px}
      .dsh-ssh-manage svg{flex:none;color:var(--ssh-muted)}
      .dsh-ssh-manage [aria-pressed=true] svg{color:var(--ssh-accent)}
      .dsh-ssh-manage-terminal{grid-column:1/-1}
      .dsh-ssh-manage-terminal svg:last-child{margin-inline-start:auto}
      .dsh-ssh-manage-footer{grid-column:1/-1;display:grid;grid-template-columns:inherit;gap:6px;border-top:1px solid var(--ssh-line);margin-top:3px;padding-top:4px}
      .dsh-ssh-manage-footer .dsh-ssh-btn-danger svg{color:inherit}
      .dsh-ssh-manage-footer button:only-child{grid-column:1/-1}
      .dsh-ssh-manage-footer button:last-child:not(:only-child){justify-content:center;background:color-mix(in srgb,currentColor 10%,transparent)}
      .dsh-ssh-root button{box-sizing:border-box;min-inline-size:0;max-inline-size:100%;overflow-wrap:anywhere}
      .dsh-ssh-root button>svg{flex:none}
      .dsh-ssh-root :is(.dsh-ssh-actions,.dsh-fs-toolbar,.dsh-fs-directory-actions){align-items:stretch}
      .dsh-ssh-actions:not(.dsh-ssh-connect-actions,.dsh-ssh-form-actions):has(>button):not(:has(>:not(button)))>button{flex:1 1 max-content}
      .dsh-ssh-root .dsh-ssh-more-actions{box-sizing:border-box;max-block-size:45vh;overflow:auto}
      .dsh-ssh-root .dsh-ssh-eye,.dsh-ssh-root .dsh-fs-dl{min-inline-size:28px;min-block-size:28px;display:inline-grid;place-items:center}
      .dsh-ssh-root .dsh-ssh-eye-inline{background:transparent;border:0;padding:0}
      .dsh-ssh-eye-inline svg{width:16px;height:16px}
      .dsh-ssh-root .dsh-ssh-eye-inline:hover{background:var(--ssh-raised)}
      @container (max-width:350px){
        .dsh-ssh-card-tools:has(>button:nth-child(4):last-child){grid-template-columns:repeat(2,minmax(0,1fr))}
        .dsh-ssh-form-actions>button{flex:1 1 6em}
      }
      @container (max-width:255px){
        .dsh-ssh-manage,.dsh-ssh-card-tools:has(>button:nth-child(3):last-child){grid-template-columns:minmax(0,1fr)}
        .dsh-ssh-keyrow,.dsh-ssh-seg{flex-wrap:wrap}
        .dsh-ssh-keyrow input,.dsh-ssh-seg button{flex:1 1 7em}
        .dsh-ssh-root .dsh-ssh-host-port{grid-template-columns:minmax(0,1fr)}
      }
      @container (max-width:190px){
        .dsh-ssh-card-tools:has(>button:nth-child(4):last-child){grid-template-columns:minmax(0,1fr)}
        .dsh-ssh-manage-terminal svg:last-child{display:none}
      }
      .dsh-ssh-card>*:last-child.dsh-ssh-section:empty{display:none}
      .dsh-ssh-card:has(.dsh-ssh-more[open]){z-index:1}
      .dsh-ssh-card-content:empty{display:none}
      .dsh-ssh-workspace-tools{
        border-block-start:1px solid var(--ssh-line);padding-block:3px 0;
      }
      .dsh-ssh-workspace-tools>summary{
        display:flex;align-items:center;gap:8px;list-style:none;padding:8px 6px;border-radius:7px;font-weight:600;
      }
      .dsh-ssh-workspace-tools>summary::-webkit-details-marker{display:none}
      .dsh-ssh-workspace-tools>summary::after{
        content:"";margin-inline-start:auto;width:6px;height:6px;border-inline-end:1px solid;border-block-end:1px solid;transform:rotate(45deg);
      }
      .dsh-ssh-workspace-tools[open]>summary::after{transform:rotate(225deg)}
      .dsh-ssh-workspace-tools>summary:hover{background:var(--ssh-tint);color:var(--ssh-text)}
      .dsh-ssh-session{border:1px solid var(--ssh-line);border-radius:8px;background:var(--ssh-panel);padding:0 10px}
      .dsh-ssh-session>summary{display:flex;align-items:center;gap:8px;padding:8px 0;list-style:none}
      .dsh-ssh-session>summary::-webkit-details-marker{display:none}
      .dsh-ssh-session>summary::after{
        content:"";margin-inline-start:auto;width:6px;height:6px;border-inline-end:1px solid;border-block-end:1px solid;transform:rotate(45deg);
      }
      .dsh-ssh-session[open]>summary::after{transform:rotate(225deg)}
      .dsh-ssh-session-body{display:grid;gap:8px;padding-block:4px 10px}
      .dsh-ssh-workspace-body{display:grid;gap:3px;padding-block-start:4px}
      .dsh-ssh-workspace-body>.dsh-ssh-utilities[open]{padding:10px;background:var(--ssh-panel)}
      .dsh-ssh-form{padding:14px;gap:12px}
      .dsh-ssh-form-title{margin:0;font-size:16px;font-weight:650}
      .dsh-ssh-form .dsh-ssh-field{gap:5px}
      .dsh-ssh-form .dsh-ssh-field :is(input:not([type="checkbox"],[type="radio"]),select){min-height:35px;font-size:13px}
      .dsh-ssh-host-port{grid-template-columns:minmax(0,1fr) minmax(4.5rem,25%);align-items:end}
      .dsh-ssh-field-heading{display:flex;align-items:center;justify-content:space-between;gap:4px}
      .dsh-ssh-form-options{border-block:1px solid var(--ssh-line);padding-block:3px}
      .dsh-ssh-form-options>summary{padding-block:7px}
      .dsh-ssh-form-option-body{display:grid;gap:10px;padding-block:5px 10px}
      .dsh-ssh-form-option-body .dsh-ssh-tracking{min-height:28px;gap:8px}
      .dsh-ssh-form-actions{justify-content:flex-end;gap:8px;padding-block-start:9px;border-block-start:1px solid var(--ssh-line)}
      .dsh-fs-section{gap:10px;padding-block-start:5px}
      .dsh-fs-section-head{align-items:center;flex-wrap:wrap}
      .dsh-fs-section-head>div:first-child{flex:1 1 8rem}
      .dsh-fs-section-title{font-size:13px}
      .dsh-fs-section-sub{font-size:11px;display:flex;flex-wrap:wrap;align-items:center;gap:0 6px;overflow-wrap:anywhere;white-space:normal}
      .dsh-fs-address{display:inline-flex;align-items:center;min-width:0;gap:2px}
      .dsh-fs-address>span{min-width:0}
      .dsh-fs-address .dsh-ssh-eye-inline{min-inline-size:22px;min-block-size:22px;width:22px;height:22px}
      .dsh-fs-address .dsh-ssh-eye-inline svg{width:14px;height:14px}
      .dsh-fs-header-actions{gap:4px}
      .dsh-fs-pathbar{padding:3px;background:var(--ssh-panel);border:1px solid var(--ssh-line);border-radius:8px}
      .dsh-fs-pathbar>.dsh-fs-path{border:0;background:transparent}
      .dsh-fs-directory-actions,.dsh-fs-upload-actions{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:6px}
      .dsh-fs-upload-actions>button:last-child:nth-child(odd){grid-column:1/-1}
      .dsh-fs-directory-actions>select{grid-column:1/-1;grid-row:2;min-width:0}
      .dsh-fs-directory-actions>.dsh-ssh-actions:first-child{grid-column:1/-1}
      .dsh-ssh-root :is(.dsh-fs-directory-actions,.dsh-fs-upload-actions) .dsh-ssh-btn{padding-inline:4px;font-size:12px;min-height:34px;width:100%}
      .dsh-fs-toolbar{gap:7px}
      .dsh-fs-toolbar>.dsh-fs-sort{min-width:0;max-width:100%;flex:1 1 5em}
      @container (max-width:390px){
        .dsh-fs-toolbar>.dsh-ssh-btn:first-child,.dsh-fs-toolbar>.dsh-fs-filter{flex-basis:100%}
        .dsh-fs-header-actions{flex:1 1 100%}
      }
      @container (max-width:255px){
        .dsh-fs-directory-actions,.dsh-fs-upload-actions{grid-template-columns:minmax(0,1fr)}
        .dsh-fs-directory-actions>select{grid-row:auto}
      }
      .dsh-fs-row{box-sizing:border-box;block-size:var(--file-row);padding-block:5px;scroll-margin-block-start:var(--file-heading)}
      .dsh-fs-row-head{block-size:var(--file-heading)}
      .dsh-fs-preview-head{padding:9px 10px;flex-wrap:wrap}
      .dsh-fs-preview-body{padding:11px 12px}
      .dsh-fs-preview>.dsh-ssh-field{padding:9px 10px}
      .dsh-fs-preview textarea{
        box-sizing:border-box;max-inline-size:100%;min-block-size:8rem;resize:vertical;padding:8px;border:1px solid var(--ssh-line);
        border-radius:7px;background:var(--ssh-panel);color:var(--ssh-text);font:inherit;font-family:ui-monospace,monospace;
      }
      .dsh-ssh-metrics{gap:8px}
      .dsh-ssh-metric{box-shadow:inset 0 0 0 1px var(--ssh-line)}
      .dsh-ssh-metric dd{font-size:15px;line-height:1.4}
      @container (max-width:330px){
        .dsh-ssh-card{padding:12px}
        .dsh-ssh-topbar .dsh-ssh-tools:has(.dsh-ssh-eye){grid-template-columns:minmax(0,1fr) max-content}
        .dsh-ssh-topbar .dsh-ssh-tools:has(.dsh-ssh-eye)>.dsh-ssh-search{grid-column:1/-1}
        .dsh-fs-header-actions{margin-inline-start:auto}
      }
      .dsh-ssh-root [hidden],.dsh-ssh-root[data-private=true]>:not(.dsh-view-bar,.dsh-safe-list){display:none!important}
      .dsh-ssh-root .dsh-ssh-card[data-dense=true]{gap:6px;padding:9px}
      .dsh-ssh-root .dsh-ssh-card[data-dense=true] .dsh-ssh-card-top .dsh-ssh-note{display:none}
      .dsh-ssh-root .dsh-ssh-card[data-dense=true] .dsh-ssh-card-tools>button{min-block-size:28px;padding-block:2px}
      .dsh-safe-list,.dsh-ssh-sets,.dsh-report-list{padding:8px;line-height:1.9;overflow-wrap:anywhere}
      .dsh-view-bar,.dsh-crumbs{display:flex;align-items:center;gap:4px;flex-wrap:wrap}
      .dsh-crumbs{flex:1;min-width:0;flex-wrap:nowrap;overflow-x:auto;scrollbar-width:thin}
      .dsh-crumbs button{flex:none;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
      .dsh-ssh-root :is(.dsh-view-bar,.dsh-crumbs,.dsh-fs-pathbar) .dsh-ssh-btn{background:transparent;border-color:transparent;padding:3px 6px;min-height:27px;font-size:12px}
      .dsh-view-menu{min-width:0;flex:1}
      .dsh-view-menu summary{cursor:pointer;font-size:12px;padding:5px 6px}
      .dsh-view-menu[open]{flex-basis:100%}
      .dsh-view-bar>.dsh-ssh-btn:last-child{margin-inline-start:auto}
      .dsh-ssh-root .dsh-ssh-btn[aria-pressed=true],.dsh-ssh-root .dsh-fs-row[data-selected=true],.dsh-ssh-root .dsh-view-bar button:hover,.dsh-crumbs button:hover{background:var(--ssh-tint);color:var(--ssh-accent)}
      .dsh-fs-name input{flex:none;margin:0;accent-color:var(--ssh-accent)}
      .dsh-fs-name .dsh-fs-label{flex:1;min-width:0}
      .dsh-meter-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(128px,100%),1fr));gap:7px}
      .dsh-meter,.dsh-live-log,.dsh-report-list{background:var(--ssh-surface);border:1px solid var(--ssh-line);border-radius:8px;padding:9px;min-width:0}
      .dsh-meter{display:grid;gap:4px;font-size:12px;font-variant-numeric:tabular-nums}
      .dsh-meter strong{font-size:16px}
      .dsh-meter svg{width:100%;height:30px;color:var(--ssh-accent)}
      .dsh-live-log,.dsh-report-list{max-height:min(35vh,240px);overflow:auto;font-size:12px;scrollbar-width:thin}
      .dsh-live-log{white-space:pre-wrap;overflow-wrap:anywhere;line-height:1.6}
      .dsh-menu-name{flex:1 0 100%;min-width:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
      .dsh-file-tools .dsh-ssh-actions>.dsh-ssh-actions{display:contents}
      .dsh-file-tools .dsh-ssh-actions:has(.dsh-menu-name){padding:8px;border:1px solid var(--ssh-line);border-radius:8px;background:var(--ssh-panel)}
      .dsh-ssh-root .dsh-file-tools .dsh-ssh-btn{padding:4px 8px;min-height:28px;font-size:12px}
      @container (max-width:290px){
        .dsh-fs-name{gap:3px}
        .dsh-fs-name .dsh-fs-icon,.dsh-fs-name .dsh-fs-dl+.dsh-fs-dl{display:none}
        .dsh-fs-pathbar{flex-wrap:wrap}
        .dsh-crumbs{flex:1 0 100%}
      }
      .dsh-docker-note{display:grid;gap:6px;padding:10px 12px;border:1px solid var(--ssh-line);border-radius:8px;background:var(--ssh-panel);font-size:12px;line-height:1.6;overflow-wrap:anywhere}
      .dsh-docker-note details{color:var(--dsw-alias-label-secondary)}
      .dsh-docker-note summary{cursor:pointer}
      .dsh-expiry{color:var(--ssh-accent)}
      .dsh-fs-loading:after{content:'';display:block;margin:9px;height:68px;background:repeating-linear-gradient(0deg,var(--ssh-line) 0 12px,transparent 12px 24px);border-radius:5px}
      @media (prefers-reduced-motion:no-preference){.dsh-fs-loading:after{animation:dshPulse 1s ease-in-out infinite alternate}}
      .dsh-ssh-root[data-detail=true]>:is(.dsh-ssh-topbar,.dsh-ssh-workspace-tools,.dsh-ssh-session){display:none}
      .dsh-ssh-root[data-detail=true] .dsh-ssh-card{background:transparent;padding:0;border:none}
      .dsh-ssh-root .dsh-back{align-self:flex-start;border:0;background:transparent;color:var(--ssh-muted);padding-inline:0}
      .dsh-ssh-root .dsh-ssh-card-nav>button{gap:5px;min-height:34px}
      .dsh-ssh-root .dsh-ssh-card-nav>button[aria-expanded=true]{color:var(--ssh-accent);background:var(--ssh-tint);border-color:transparent;box-shadow:none}
      .dsh-ssh-root :is(.dsh-panes,.dsh-desk,.dsh-side,.dsh-tab,.dsh-image-viewer,.dsh-code-field,.dsh-line){min-width:0;max-width:100%;box-sizing:border-box}
      .dsh-panes,.dsh-desk{display:grid;grid-template-columns:minmax(0,1fr);gap:8px}
      .dsh-ssh-root .dsh-panes details:not([open])>:not(summary){display:none}
      .dsh-ssh-root .dsh-panes summary{cursor:pointer;color:var(--ssh-muted);padding:6px 0}
      .dsh-ssh-root .dsh-panes .dsh-ssh-actions{display:flex;flex-wrap:wrap;gap:5px}
      .dsh-ssh-root .dsh-panes .dsh-ssh-btn{padding:5px 9px;min-height:30px;font-size:12px}
      .dsh-tab,.dsh-pills{display:flex;gap:4px;flex-wrap:wrap}
      .dsh-tab{background:var(--ssh-tint);border-radius:8px}
      .dsh-tab .dsh-ssh-btn{background:transparent;border:0}
      .dsh-pills span{font-size:12px;padding:3px 8px;border-radius:6px;background:var(--ssh-raised);font-variant-numeric:tabular-nums}
      .dsh-pills span[data-missing=true]{color:var(--ssh-muted);background:transparent;box-shadow:inset 0 0 0 1px var(--ssh-line)}
      .dsh-fs-icon svg{vertical-align:middle}
      .is-dir .dsh-fs-icon{color:var(--ssh-accent)}
      .dsh-side{padding:6px;border:1px solid var(--ssh-line);border-radius:10px;overflow:auto}
      .dsh-side .dsh-report-list{display:flex;flex-direction:column;align-items:stretch}
      .dsh-ssh-root .dsh-side .dsh-report-list>*{overflow-wrap:anywhere;flex:none;text-align:start;justify-content:flex-start;background:none;border:none}
      .dsh-image-viewer{padding:8px;background:var(--ssh-panel);overflow:auto}
      .dsh-image-viewer .dsh-fs-preview-image{overflow:auto;display:block;max-height:58vh}
      .dsh-image-viewer:fullscreen .dsh-fs-preview-image{max-height:90vh}
      .dsh-code-field{display:grid;grid-template-columns:auto minmax(0,1fr);background:var(--ssh-panel);border-radius:8px;overflow:hidden}
      .dsh-ssh-root .dsh-code-field :is(textarea,pre){font:13px/20px Consolas,monospace;white-space:pre;margin:0;height:200px;padding:8px;box-sizing:border-box;resize:none;border:none;tab-size:2}
      .dsh-gutter,.dsh-source{position:relative;overflow:hidden;height:200px;min-width:0;font:13px/20px Consolas,monospace}
      .dsh-gutter{background:var(--ssh-raised);color:var(--ssh-muted)}
      .dsh-ssh-root .dsh-code-field pre{position:absolute;inset:0 auto auto 0;height:auto;min-width:100%;width:max-content;background:none;color:inherit;pointer-events:none;user-select:none;max-width:none;overflow:visible}
      .dsh-gutter pre{text-align:right}
      .dsh-ssh-root .dsh-source textarea{position:relative;display:block;width:100%;background:transparent;overflow:auto;white-space:pre;letter-spacing:normal}
      .dsh-ssh-root .dsh-code-field[data-color=true] textarea{color:transparent;caret-color:var(--ssh-text);-webkit-text-fill-color:transparent}
      .dsh-ssh-root .dsh-source textarea::selection{background:color-mix(in srgb,var(--ssh-accent) 32%,transparent)}
      .dsh-syntax span[data-active=true]{background:var(--ssh-tint)}
      .dsh-syntax mark{font:inherit;background:none;padding:0;color:var(--ssh-accent)}
      .dsh-syntax .comment{color:var(--ssh-muted)}
      .dsh-syntax .string{color:color-mix(in srgb,#16a679 80%,var(--ssh-text))}
      @media(forced-colors:active){.dsh-syntax{display:none}.dsh-ssh-root .dsh-code-field[data-color=true] textarea{color:CanvasText;-webkit-text-fill-color:CanvasText}}
      @container (min-width:580px){
        .dsh-panes:has(.dsh-side){grid-template-columns:minmax(0,3fr) minmax(0,2fr)}
        .dsh-panes:has(.dsh-side) .dsh-desk{display:contents}
        .dsh-panes:has(.dsh-side) :is(.dsh-desk>:not(.dsh-side),.dsh-file-tools){grid-column:1/-1}
        .dsh-panes:has(.dsh-side) .dsh-side{grid-column:2;grid-row:20}
        .dsh-panes:has(.dsh-side) .dsh-fs-table{grid-column:1;grid-row:20}
        .dsh-panes:has(.dsh-side){row-gap:0}
      }
      @container (max-width:460px){.dsh-ssh-card-nav button svg{display:none}}
      @container (max-width:255px){
        .dsh-ssh-root .dsh-ssh-card-nav{grid-template-columns:repeat(auto-fit,minmax(min(100%,36px),1fr))!important}
        .dsh-ssh-card-nav button span{display:none}
        .dsh-ssh-card-nav button svg{display:block}
      }
      @media (prefers-reduced-motion:no-preference){
        .dsh-ssh-card-content,.dsh-panes,.dsh-docker-note,.dsh-ssh-ok{animation:dshShow .16s ease-out}
        @keyframes dshShow{from{opacity:.55;transform:translateY(3px)}to{opacity:1;transform:none}}
      }
      @keyframes dshPulse{from{opacity:.3}to{opacity:.9}}
      @media (prefers-reduced-motion:reduce){
        .dsh-ssh-root :is(.dsh-ssh-btn,.dsh-ssh-icon-control,.dsh-ssh-fs-toggle,.dsh-fs-dl){transition:none}
      }
    `
