// « CXA Remote » : page web de l'ESP32, façon télécommande, pour le Cambridge CXA61.
// Embarquée dans le firmware via web_server.js_include : aucune dépendance internet.
// Le code HomeKit vient du capteur texte « Code HomeKit » (lu à la compilation dans secrets.yaml).
(function () {
  const CSS = `
  :root{color-scheme:dark;--fond1:#1d1f23;--fond2:#0b0c0e;--alu1:#3a3d43;--alu2:#24262b;--bord:rgba(255,255,255,.08);
    --txt:#eef0f3;--doux:#8d939d;--acc:#5aa2ff;--vert:#3ddc84;--rouge:#ff5a4f}
  *{box-sizing:border-box;margin:0;-webkit-tap-highlight-color:transparent}
  html{background:var(--fond2)}
  body{min-height:100vh;color:var(--txt);background:radial-gradient(120% 70% at 50% 0%,var(--fond1),var(--fond2) 70%);
    font:16px/1.35 -apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",Arial,sans-serif}
  main{max-width:440px;margin:0 auto;padding:max(22px,env(safe-area-inset-top)) 20px max(28px,env(safe-area-inset-bottom))}
  header{display:flex;align-items:center;justify-content:space-between;margin-bottom:26px}
  h1{font-size:28px;font-weight:700;letter-spacing:-.02em}
  h1 span{display:block;font-size:12px;font-weight:600;letter-spacing:.16em;text-transform:uppercase;color:var(--doux);margin-top:4px}
  .pt{width:10px;height:10px;border-radius:50%;background:var(--rouge);transition:background .3s,box-shadow .3s}
  .pt.on{background:var(--vert);box-shadow:0 0 10px var(--vert)}
  .lbl{font-size:12px;font-weight:600;letter-spacing:.14em;text-transform:uppercase;color:var(--doux);margin:0 4px 10px}
  .rang{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin-bottom:14px}
  .t{position:relative;border:1px solid var(--bord);border-radius:24px;color:var(--txt);font:inherit;cursor:pointer;
    background:linear-gradient(180deg,var(--alu1),var(--alu2));
    box-shadow:0 10px 24px rgba(0,0,0,.45),inset 0 1px 0 rgba(255,255,255,.08);
    display:flex;flex-direction:column;align-items:center;justify-content:center;gap:8px;min-height:104px;padding:14px;
    touch-action:manipulation;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none;outline:none;
    transition:transform .14s cubic-bezier(.3,.7,.4,1),box-shadow .14s,background .14s}
  .t svg{width:30px;height:30px;stroke:currentColor;fill:none;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
  .t b{font-size:15px;font-weight:600}
  .t.marche{color:var(--vert)}.t.veille{color:#ffb347}
  .t.marche b,.t.veille b{color:var(--txt)}
  .t.vol{min-height:132px}.t.vol svg{width:36px;height:36px}
  .t.large{grid-column:1/-1;min-height:70px;flex-direction:row}
  .t.presse{transform:scale(.95);background:linear-gradient(180deg,#4a7fd0,#2f5da8);border-color:rgba(255,255,255,.18);
    box-shadow:0 4px 10px rgba(0,0,0,.5),inset 0 2px 6px rgba(0,0,0,.25),0 0 24px rgba(90,162,255,.35);color:#fff}
  .t.presse b{color:#fff}
  .t.echec{animation:echec .6s}
  @keyframes echec{0%,60%{background:linear-gradient(180deg,#c9433b,#8f2a24);color:#fff}100%{}}
  .ent{display:grid;grid-template-columns:repeat(5,1fr);gap:10px;margin-bottom:14px}
  .t.p{min-height:58px;border-radius:18px;padding:8px 4px;gap:4px}
  .t.p b{font-size:15px;letter-spacing:.02em}
  .t.p svg{width:20px;height:20px}
  .hk{display:flex;align-items:center;gap:16px;margin:26px 0 14px;padding:16px 18px;border-radius:22px;
    background:linear-gradient(180deg,rgba(255,255,255,.06),rgba(255,255,255,.02));border:1px solid var(--bord)}
  .hk-ic{flex:none;width:66px;height:66px;border-radius:15px;background:#fff;display:grid;place-items:center;
    box-shadow:0 4px 14px rgba(0,0,0,.35)}
  .hk-ic svg{width:74%;height:74%}
  .hk-txt{flex:1;min-width:0;display:flex;flex-direction:column;justify-content:center;align-items:flex-start;gap:8px}
  .hk-txt small{display:block;font-size:13px;font-weight:600;color:var(--doux);line-height:1.2;white-space:nowrap}
  .etiq{display:inline-block;background:#fff;color:#000;border:2px solid #000;border-radius:8px;padding:5px 10px;
    font:600 clamp(18px,5.6vw,24px)/1.1 ui-monospace,"SF Mono",Menlo,monospace;letter-spacing:.08em;white-space:nowrap;
    box-shadow:0 0 0 3px #fff}
  details{margin-top:14px;border:1px solid var(--bord);border-radius:18px;background:rgba(255,255,255,.025)}
  summary{list-style:none;cursor:pointer;padding:14px 18px;color:var(--doux);font-size:14px;font-weight:600;
    display:flex;justify-content:space-between;user-select:none;-webkit-user-select:none}
  summary::-webkit-details-marker{display:none}
  summary:after{content:">";transition:transform .2s;font-size:18px;line-height:1}
  details[open] summary:after{transform:rotate(90deg)}
  .det{padding:0 14px 14px}
  #journal{font:12px/1.5 ui-monospace,"SF Mono",Menlo,monospace;color:var(--doux);max-height:220px;overflow:auto;
    white-space:pre-wrap;word-break:break-word;margin-bottom:12px}
  #journal div{padding:4px 2px;border-bottom:1px solid var(--bord)}
  #journal div:last-child{border:0}
  #journal i{font-style:normal;color:var(--acc)}
  .vide{color:var(--doux);font-size:13px}`;

  // Un seul jeu d'icônes : trait 2 px, extrémités arrondies, currentColor, grille 24 px.
  const HP = '<path d="M3 9.5v5h4l5 4v-13l-5 4z"/>';
  const ICONES = {
    marche: '<svg viewBox="0 0 24 24"><path d="M12 3v8"/><path d="M6.3 6.3a8 8 0 1 0 11.4 0"/></svg>',
    veille: '<svg viewBox="0 0 24 24"><path d="M12 3v8"/><path d="M6.3 6.3a8 8 0 1 0 11.4 0"/></svg>',
    moins: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16 12h6"/></svg>',
    plus: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16 12h6M19 9v6"/></svg>',
    muet: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16.5 9.5l5 5M21.5 9.5l-5 5"/></svg>',
    bt: '<svg viewBox="0 0 24 24"><path d="M7 7l10 10-5 4V3l5 4L7 17"/></svg>',
    redem: '<svg viewBox="0 0 24 24"><path d="M20 12a8 8 0 1 1-2.34-5.66"/><path d="M20 4v4.5h-4.5"/></svg>',
  };
  // Icône façon HomeKit : maisons imbriquées, dégradé jaune → orange, sur tuile blanche.
  const MAISON = '<svg viewBox="0 0 48 48" fill="none" stroke="url(#hkg)" stroke-linecap="round" stroke-linejoin="round" stroke-width="3"><defs><linearGradient id="hkg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFC300"/><stop offset="1" stop-color="#FF8A00"/></linearGradient></defs><path d="M5 22 24 6l19 16v20H5z"/><path d="M13 26.5 24 17.5l11 9V36H13z"/><rect x="20.5" y="27" width="7" height="6" rx="1"/></svg>';

  const $ = (t, a = {}, html) => {
    const e = document.createElement(t);
    for (const [k, v] of Object.entries(a)) e.setAttribute(k, v);
    if (html !== undefined) e.innerHTML = html;
    return e;
  };
  const heure = () => new Date().toLocaleTimeString("fr-FR");

  function envoyer(btn, nom) {
    fetch("/button/" + encodeURIComponent(nom) + "/press", { method: "POST" })
      .then((r) => { if (!r.ok) throw 0; })
      .catch(() => { btn.classList.remove("echec"); void btn.offsetWidth; btn.classList.add("echec"); });
  }

  // La commande part à l'appui ; le bouton reste coloré tant qu'on appuie.
  function touche(nom, libelle, icone, classe = "") {
    const b = $("button", { type: "button", class: "t " + classe, "aria-label": libelle }, (ICONES[icone] || "") + "<b>" + libelle + "</b>");
    const lacher = () => b.classList.remove("presse");
    b.addEventListener("pointerdown", (e) => {
      if (e.button !== 0) return;
      b.classList.add("presse");
      envoyer(b, nom);
    });
    ["pointerup", "pointercancel", "pointerleave"].forEach((ev) => b.addEventListener(ev, lacher));
    b.addEventListener("click", (e) => { if (e.detail === 0) envoyer(b, nom); });  // clavier
    b.addEventListener("contextmenu", (e) => e.preventDefault());
    return b;
  }

  function afficherCode(code) {
    const chiffres = String(code).replace(/\D/g, "");
    if (chiffres.length === 8)
      document.getElementById("code").textContent = chiffres.slice(0, 3) + "-" + chiffres.slice(3, 5) + "-" + chiffres.slice(5);
  }

  function journal(ligne) {
    const propre = ligne.replace(/\x1b\[[0-9;]*m/g, "");
    if (!/ir_cxa|Rebooting/i.test(propre)) return;
    const j = document.getElementById("journal");
    j.querySelector(".vide")?.remove();
    const d = $("div", {}, "<i>" + heure() + "</i>  ");
    d.append(propre.replace(/^(\[[^\]]*\])+:?\s*/, ""));
    j.prepend(d);
    while (j.children.length > 30) j.lastChild.remove();
  }

  function connecter() {
    const pt = document.getElementById("pt");
    const es = new EventSource("/events");
    es.onopen = () => (pt.className = "pt on");
    es.onerror = () => (pt.className = "pt");
    es.addEventListener("state", (e) => {
      try {
        const d = JSON.parse(e.data);
        if (/Code HomeKit/.test(d.name || d.id || "")) afficherCode(d.state ?? d.value ?? "");
      } catch (_) {}
    });
    es.addEventListener("log", (e) => journal(e.data));
  }

  function construire() {
    document.querySelectorAll("esp-app").forEach((e) => e.remove());
    document.title = "CXA Remote";
    document.head.append($("style", {}, CSS));
    document.head.append($("meta", { name: "viewport", content: "width=device-width,initial-scale=1,viewport-fit=cover" }));
    document.head.append($("meta", { name: "theme-color", content: "#1d1f23" }));

    const main = $("main");
    main.append($("header", {}, '<h1>CXA Remote<span>Cambridge CXA61</span></h1><div class="pt" id="pt" title="Connexion"></div>'));

    main.append($("div", { class: "lbl" }, "Alimentation"));
    const r1 = $("div", { class: "rang" });
    r1.append(touche("Marche", "Marche", "marche", "marche"), touche("Veille", "Veille", "veille", "veille"));
    main.append(r1);

    main.append($("div", { class: "lbl" }, "Volume"));
    const r2 = $("div", { class: "rang" });
    r2.append(touche("Volume Moins", "Volume −", "moins", "vol"), touche("Volume Plus", "Volume +", "plus", "vol"),
      touche("Muet", "Muet", "muet", "large"));
    main.append(r2);

    main.append($("div", { class: "lbl" }, "Entrées"));
    const r3 = $("div", { class: "ent" });
    [["A1"], ["A2"], ["A3"], ["A4"], ["D1"], ["D2"], ["D3"], ["USB"], ["Bluetooth", "BT", "bt"], ["MP3"]].forEach(([n, l, ic]) =>
      r3.append(touche("Entrée " + n, l || n, ic, "p")));
    main.append(r3);

    main.append($("div", { class: "hk" },
      '<div class="hk-ic">' + MAISON + '</div><div class="hk-txt"><small>Code d\'appairage HomeKit</small>' +
      '<div class="etiq" id="code">···-··-···</div></div>'));

    const det = $("details", {}, "<summary>Journal et système</summary>");
    const zone = $("div", { class: "det" }, '<div id="journal"><div class="vide">Aucun envoi pour l\'instant.</div></div>');
    zone.append(touche("Redémarrer l'ESP32", "Redémarrer l'ESP32", "redem", "large"));
    det.append(zone);
    main.append(det);

    document.body.replaceChildren(main);
    connecter();
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", construire);
  else construire();
})();
