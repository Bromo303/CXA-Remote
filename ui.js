// « CXA Remote » : page web de l'ESP32, façon télécommande, pour le Cambridge CXA61.
// Embarquée dans le firmware via web_server.js_include : aucune dépendance internet.
// Le code HomeKit vient du capteur texte « Code HomeKit » (lu à la compilation dans secrets.yaml).
// Ligne « Apple TV » : synchro avec l'Apple TV (code affiché sur la télé), puis l'ampli suit
// sa mise en veille et son réveil (atv_companion.h).
// Style « Aurore » : fond noir, halo irisé bleu, violet, rose et orange (comme l'icône),
// boutons façon Centre de contrôle d'iOS. Web app : icône et plein écran sur l'iPhone.
(function () {
  // Icône de l'écran d'accueil (180 × 180, carrée : iOS arrondit lui-même les coins)
  const ICONE = "data:image/png;base64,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";

  const CSS = `
  :root{color-scheme:dark;
    --fond:#000;--carte:rgba(28,28,30,.66);--carte-pleine:#1c1c1e;--touche:rgba(255,255,255,.075);
    --trait:rgba(255,255,255,.08);--txt:#f5f5f7;--doux:rgba(235,235,245,.6);--faible:rgba(235,235,245,.32);
    --bleu:#4c8dff;--violet:#9b6bff;--rose:#ff5fa8;--orange:#ff9a3d;--jaune:#ffc44d;
    --aurore:linear-gradient(100deg,#4c8dff,#9b6bff 32%,#ff5fa8 62%,#ff9a3d 86%,#ffc44d);
    --vert:#30d158;--ambre:#ff9f0a;--rouge:#ff453a;
    --haut:max(16px,calc(env(safe-area-inset-top) * 1.4));--bas:max(28px,calc(env(safe-area-inset-bottom) * 1.6))}
  *{box-sizing:border-box;margin:0;-webkit-tap-highlight-color:transparent}
  html{background:var(--fond);height:100%;-webkit-text-size-adjust:100%}
  body{min-height:100%;color:var(--txt);background:var(--fond);overflow-x:hidden;
    font:17px/1.3 -apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",Arial,sans-serif;
    -webkit-font-smoothing:antialiased;-webkit-user-select:none;user-select:none}
  /* Aurores : un grand halo en haut, un plus discret en bas */
  .aurore{position:fixed;left:-20%;right:-20%;pointer-events:none;z-index:0}
  .aurore.a1{top:-28vh;height:78vh;opacity:.95;
    background:radial-gradient(34% 42% at 22% 46%,rgba(76,141,255,.42),transparent 72%),
      radial-gradient(30% 40% at 48% 30%,rgba(155,107,255,.38),transparent 72%),
      radial-gradient(32% 42% at 74% 44%,rgba(255,95,168,.30),transparent 72%),
      radial-gradient(26% 34% at 88% 62%,rgba(255,154,61,.22),transparent 72%);
    -webkit-mask-image:linear-gradient(#000 45%,transparent 92%);mask-image:linear-gradient(#000 45%,transparent 92%);
    animation:respire 18s ease-in-out infinite alternate}
  .aurore.a2{bottom:-30vh;height:60vh;opacity:.55;
    background:radial-gradient(30% 40% at 78% 58%,rgba(255,154,61,.30),transparent 72%),
      radial-gradient(30% 40% at 56% 66%,rgba(255,95,168,.24),transparent 72%),
      radial-gradient(28% 36% at 24% 70%,rgba(76,141,255,.16),transparent 72%);
    animation:respire 22s ease-in-out infinite alternate-reverse}
  @keyframes respire{from{transform:translate3d(-3%,0,0) scale(1)}to{transform:translate3d(3%,2%,0) scale(1.08)}}
  @media (prefers-reduced-motion:reduce){.aurore{animation:none}}
  main{position:relative;z-index:1;max-width:460px;margin:0 auto;padding:var(--haut) 18px var(--bas)}
  /* En-tête */
  header{display:flex;align-items:center;gap:14px;margin:6px 2px 26px}
  .logo{flex:none;width:52px;height:52px;border-radius:12px;box-shadow:0 6px 22px rgba(155,107,255,.28),0 0 0 .5px rgba(255,255,255,.12)}
  .titre{flex:1;min-width:0}
  h1{font:700 30px/1.05 -apple-system,"SF Pro Display",BlinkMacSystemFont,sans-serif;letter-spacing:-.025em}
  .titre p{font-size:15px;color:var(--doux);margin-top:3px}
  .pt{flex:none;display:flex;align-items:center;gap:7px;padding:6px 11px 6px 9px;border-radius:999px;
    background:var(--touche);border:.5px solid var(--trait);font-size:13px;font-weight:600;color:var(--doux);
    -webkit-backdrop-filter:blur(20px);backdrop-filter:blur(20px)}
  .pt i{width:8px;height:8px;border-radius:50%;background:var(--rouge);transition:background .3s,box-shadow .3s}
  .pt.on i{background:var(--vert);box-shadow:0 0 8px var(--vert)}
  /* Sections et cartes */
  .lbl{display:flex;align-items:baseline;justify-content:space-between;margin:0 6px 9px;
    font-size:13px;font-weight:600;letter-spacing:.05em;text-transform:uppercase;color:var(--doux)}
  .etat{letter-spacing:0;text-transform:none;font-size:14px;font-weight:600}
  .etat.on{background:var(--aurore);-webkit-background-clip:text;background-clip:text;color:transparent}
  .etat.off{color:var(--faible)}
  .carte{position:relative;border-radius:28px;padding:12px;margin-bottom:24px;background:var(--carte);
    border:.5px solid var(--trait);-webkit-backdrop-filter:blur(30px) saturate(160%);backdrop-filter:blur(30px) saturate(160%)}
  /* Liseré irisé, comme la puce de l'icône : l'ampli est allumé */
  .carte.ampli{transition:box-shadow .6s ease}
  .carte.ampli::before{content:"";position:absolute;inset:-1px;border-radius:29px;pointer-events:none;
    opacity:0;transition:opacity .6s ease}
  .carte.ampli::before{padding:1.5px;background:var(--aurore);
    -webkit-mask:linear-gradient(#000 0 0) content-box,linear-gradient(#000 0 0);-webkit-mask-composite:xor;
    mask:linear-gradient(#000 0 0) content-box exclude,linear-gradient(#000 0 0)}
  .carte.ampli.on::before{opacity:1}
  .carte.ampli.on{box-shadow:-14px -10px 44px -14px rgba(76,141,255,.55),14px -10px 44px -14px rgba(255,95,168,.5),
    14px 12px 44px -14px rgba(255,154,61,.5),-14px 12px 44px -14px rgba(155,107,255,.5)}
  .rang{display:grid;grid-template-columns:1fr 1fr;gap:10px}
  .rang+.rang{margin-top:10px}
  /* Touches façon Centre de contrôle : blanches tant qu'on appuie */
  .t{position:relative;border:0;border-radius:20px;color:var(--txt);font:inherit;cursor:pointer;background:var(--touche);
    display:flex;flex-direction:column;align-items:center;justify-content:center;gap:8px;min-height:96px;padding:12px;
    touch-action:manipulation;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;outline:none;
    transition:transform .38s cubic-bezier(.2,.9,.25,1),background-color .38s ease,color .38s ease,box-shadow .38s ease}
  .t svg{width:28px;height:28px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
  .t b{font-size:15px;font-weight:600;letter-spacing:-.01em}
  .t:focus-visible{box-shadow:0 0 0 2px var(--bleu)}
  .t.marche svg{color:var(--vert)}.t.veille svg{color:var(--ambre)}
  .t.marche.actif,.t.veille.actif{background:rgba(255,255,255,.15);box-shadow:inset 0 0 0 .5px rgba(255,255,255,.22)}
  .t.presse{transition-duration:.06s;transform:scale(.95);background:#f5f5f7;color:#000;box-shadow:0 0 28px rgba(155,107,255,.35)}
  .t.presse svg{color:#000}
  .t.echec{animation:echec .7s}
  /* Redémarrer : premier appui = bouton rouge « Toucher encore », le second demande confirmation */
  .t.armer,.det .t.large.armer{background:var(--rouge);color:#fff}.t.armer svg,.det .t.large.armer svg{color:#fff}
  .t.armer.presse,.det .t.large.armer.presse{background:#f5f5f7;color:#000}
  .t.armer.presse svg,.det .t.large.armer.presse svg{color:#000}
  .t .tourne{width:20px;height:20px}
  @keyframes echec{0%,55%{background:var(--rouge);color:#fff}100%{}}
  .t.vol{min-height:118px}.t.vol svg{width:34px;height:34px}
  .t.large{grid-column:1/-1;min-height:62px;flex-direction:row;gap:10px}
  .t.large svg{width:24px;height:24px}
  /* Touches sans libellé : l'icône seule, un peu plus grande (le nom reste lu par VoiceOver) */
  .t.ico{min-height:84px}.t.ico svg{width:36px;height:36px}
  .t.ico.vol{min-height:104px}.t.ico.vol svg{width:42px;height:42px}
  .t.ico.large{min-height:60px}.t.ico.large svg{width:34px;height:34px}
  .ent{display:grid;grid-template-columns:repeat(5,1fr);gap:8px}
  .t.p{min-height:56px;border-radius:16px;padding:8px 4px;gap:4px}
  .t.p b{font-size:15px;letter-spacing:.01em}
  .t.p svg{width:20px;height:20px}
  /* Apple TV : ligne façon Réglages ; « Synchroniser », code de la télé, puis interrupteur iOS */
  .atv{margin-top:12px;padding:12px 4px 2px;border-top:.5px solid var(--trait)}
  .atv [hidden]{display:none!important}
  .atv-l{display:flex;align-items:center;gap:12px}
  .atv-ic{flex:none;width:34px;height:34px;border-radius:9px;display:grid;place-items:center;color:var(--txt);background:var(--touche)}
  .atv-ic svg{width:20px;height:20px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
  .atv-txt{flex:1;min-width:0}
  .atv-txt b{display:block;font-size:16px;font-weight:600;letter-spacing:-.01em}
  .atv-txt small{display:block;font-size:13px;line-height:1.25;color:var(--doux);margin-top:2px}
  .atv-txt small.alerte{color:var(--ambre)}
  .pilule{flex:none;display:inline-flex;align-items:center;justify-content:center;gap:8px;border:0;border-radius:999px;
    padding:9px 15px;font:600 15px/1 -apple-system,BlinkMacSystemFont,sans-serif;color:var(--txt);background:var(--touche);
    cursor:pointer;touch-action:manipulation;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;outline:none;
    transition:transform .38s cubic-bezier(.2,.9,.25,1),background-color .38s ease,color .38s ease,box-shadow .38s ease}
  .pilule.pleine{color:#fff;background:var(--bleu)}
  /* Même appui que les touches : blanche et un peu plus petite tant qu'on appuie */
  .pilule.presse{transition-duration:.06s;transform:scale(.95);background:#f5f5f7;color:#000;box-shadow:0 0 28px rgba(155,107,255,.35)}
  .pilule[aria-busy="true"]{cursor:default}
  /* Roue de chargement dans le bouton, le temps que l'ESP32 et l'Apple TV répondent */
  .tourne{flex:none;width:15px;height:15px;border-radius:50%;border:2px solid currentColor;border-right-color:transparent;
    animation:tourne .75s linear infinite}
  @keyframes tourne{to{transform:rotate(360deg)}}
  .atv-code{display:flex;gap:10px;margin:12px 0 2px 46px}
  .atv-code input{flex:1;min-width:0;height:50px;border:0;border-radius:14px;outline:none;text-align:center;
    color:var(--txt);background:rgba(255,255,255,.09);font:600 26px/1 ui-monospace,"SF Mono",Menlo,monospace;
    letter-spacing:.55em;padding:0 0 0 .55em;-webkit-user-select:text;user-select:text;caret-color:var(--bleu)}
  .atv-code input:focus{box-shadow:0 0 0 2px var(--bleu)}
  .atv-code input::placeholder{color:var(--faible)}
  .atv-code .pilule{height:50px;min-width:96px;border-radius:14px;padding:0 18px}
  .atv-code input:disabled{opacity:.5}
  .bascule{flex:none;position:relative;width:51px;height:31px;border:0;border-radius:999px;padding:0;cursor:pointer;
    background:rgba(120,120,128,.32);transition:background-color .25s ease;touch-action:manipulation;outline:none}
  .bascule::after{content:"";position:absolute;top:2px;left:2px;width:27px;height:27px;border-radius:50%;background:#fff;
    box-shadow:0 3px 8px rgba(0,0,0,.15),0 3px 1px rgba(0,0,0,.06);transition:transform .25s cubic-bezier(.2,.9,.25,1)}
  .bascule[aria-checked="true"]{background:var(--vert)}
  .bascule[aria-checked="true"]::after{transform:translateX(20px)}
  .bascule:focus-visible{box-shadow:0 0 0 2px var(--bleu)}
  /* HomeKit */
  .hk{display:flex;align-items:center;gap:16px;padding:14px 16px}
  .hk-ic{flex:none;width:62px;height:62px;border-radius:15px;background:#fff;display:grid;place-items:center}
  .hk-ic svg{width:74%;height:74%}
  .hk-txt{flex:1;min-width:0;display:flex;flex-direction:column;align-items:flex-start;gap:8px}
  .hk-txt small{font-size:13px;font-weight:600;color:var(--doux);white-space:nowrap}
  .etiq{display:inline-block;background:#fff;color:#000;border:2px solid #000;border-radius:8px;padding:5px 10px;
    font:600 clamp(18px,5.6vw,23px)/1.1 ui-monospace,"SF Mono",Menlo,monospace;letter-spacing:.08em;white-space:nowrap;
    box-shadow:0 0 0 3px #fff;-webkit-user-select:all;user-select:all}
  /* Journal et système : liste groupée façon Réglages */
  details{border-radius:22px;background:var(--carte);border:.5px solid var(--trait);overflow:hidden;
    -webkit-backdrop-filter:blur(30px);backdrop-filter:blur(30px)}
  summary{list-style:none;cursor:pointer;padding:15px 18px;font-size:17px;display:flex;align-items:center;justify-content:space-between}
  summary::-webkit-details-marker{display:none}
  summary svg{width:14px;height:14px;stroke:var(--faible);fill:none;stroke-width:2.4;stroke-linecap:round;stroke-linejoin:round;
    transition:transform .25s}
  details[open] summary svg{transform:rotate(90deg)}
  .det{padding:0 0 6px}
  .info{display:flex;justify-content:space-between;gap:12px;padding:12px 18px;font-size:16px;border-top:.5px solid var(--trait)}
  .info b{color:var(--doux);font-weight:400;font-variant-numeric:tabular-nums}
  #journal{font:12px/1.5 ui-monospace,"SF Mono",Menlo,monospace;color:var(--doux);max-height:220px;overflow:auto;
    white-space:pre-wrap;word-break:break-word;padding:6px 18px;border-top:.5px solid var(--trait);-webkit-user-select:text;user-select:text}
  #journal div{padding:5px 0;border-bottom:.5px solid var(--trait)}
  #journal div:last-child{border:0}
  #journal i{font-style:normal;color:var(--violet)}
  .vide{color:var(--faible);font-size:13px}
  .det .t.large{width:calc(100% - 24px);margin:8px 12px 6px;min-height:50px;border-radius:14px;color:var(--rouge)}
  .det .t.large svg{color:var(--rouge)}
  .det .t.large.presse,.det .t.large.presse svg{color:#000}
  .det .t.large.oubli,.det .t.large.oubli svg{color:var(--doux)}
  .det .t.large.oubli+.t.large{margin-top:0}
  /* Encart « Apple TV » dans Journal et système : tout ce qui concerne la synchro */
  .encart{margin:10px 12px 4px;border-radius:16px;background:rgba(255,255,255,.04);border:.5px solid var(--trait);overflow:hidden}
  .encart [hidden]{display:none!important}
  .encart-titre{display:flex;align-items:center;gap:8px;padding:11px 14px 10px;font-size:13px;font-weight:600;
    letter-spacing:.05em;text-transform:uppercase;color:var(--doux)}
  .encart-titre svg{width:17px;height:17px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
  .encart .info{padding:10px 14px;align-items:center}
  .encart .info b{text-align:right}
  .encart .info>span{flex:none}
  .det .encart .t.large.oubli{width:calc(100% - 20px);margin:6px 10px 10px}
  .pied{text-align:center;font-size:12px;color:var(--faible);margin-top:22px}`;

  // Un seul jeu d'icônes : trait fin, extrémités arrondies, currentColor, grille 24 px.
  const HP = '<path d="M3 9.5v5h4l5 4v-13l-5 4z"/>';
  const ICONES = {
    marche: '<svg viewBox="0 0 24 24"><path d="M12 3v8"/><path d="M6.3 6.3a8 8 0 1 0 11.4 0"/></svg>',
    veille: '<svg viewBox="0 0 24 24"><path d="M20 14.5A8.5 8.5 0 1 1 9.5 4a7 7 0 0 0 10.5 10.5z"/></svg>',
    moins: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16 12h6"/></svg>',
    plus: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16 12h6M19 9v6"/></svg>',
    muet: '<svg viewBox="0 0 24 24">' + HP + '<path d="M16.5 9.5l5 5M21.5 9.5l-5 5"/></svg>',
    redem: '<svg viewBox="0 0 24 24"><path d="M20 12a8 8 0 1 1-2.34-5.66"/><path d="M20 4v4.5h-4.5"/></svg>',
    tv: '<svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="12" rx="2"/><path d="M8 20h8"/></svg>',
    chevron: '<svg viewBox="0 0 24 24"><path d="M9 5l7 7-7 7"/></svg>',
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

  // Effet d'appui (blanche tant qu'on appuie) pour les boutons qui agissent au clic.
  function appui(b) {
    const lacher = () => b.classList.remove("presse");
    b.addEventListener("pointerdown", (e) => {
      if (e.button === 0 && b.getAttribute("aria-busy") !== "true") b.classList.add("presse");
    });
    ["pointerup", "pointercancel", "pointerleave"].forEach((ev) => b.addEventListener(ev, lacher));
    b.addEventListener("contextmenu", (e) => e.preventDefault());
    return b;
  }

  // La commande part à l'appui ; la touche reste blanche tant qu'on appuie.
  function touche(nom, libelle, icone, classe = "") {
    const b = $("button", { type: "button", class: "t " + classe, "aria-label": libelle }, (ICONES[icone] || "") + (/\bico\b/.test(classe) ? "" : "<b>" + libelle + "</b>"));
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
    if (!/ir_cxa|\[[IWE]\]\[atv[:\]]|Rebooting/i.test(propre) || /Notification \(/.test(propre)) return;
    const j = document.getElementById("journal");
    j.querySelector(".vide")?.remove();
    const d = $("div", {}, "<i>" + heure() + "</i>  ");
    d.append(propre.replace(/^(\[[^\]]*\])+:?\s*/, ""));
    j.prepend(d);
    while (j.children.length > 30) j.lastChild.remove();
  }

  // --- Apple TV : appairage (« Synchroniser » + code de la télé), puis interrupteur ---
  const ATV = "Suivre l'Apple TV";
  let atvOn = null, atvEtat = "", apTxt = "", apAvant = "", reussi = 0;
  // Ligne Apple TV affichée dans la carte Ampli (interrupteur « Afficher l'Apple TV ») ; null = pas encore reçu
  let atvAffiche = null, atvDiag = "";
  const AFF = "Afficher l'Apple TV";
  // Ce que la page attend après un appui : "sync" (Synchroniser), "annule" (Annuler), "code" (code envoyé)
  let attente = "", attenteFin = 0, attenteAvant = "";
  // Recherche affichée 32 s au plus : au-delà (ESP32 muet ou redémarré), retour à « Synchroniser »
  let rechDebut = 0, rechExpiree = false;
  function attendre(quoi) {
    attente = quoi; attenteAvant = apTxt; attenteFin = Date.now() + 25000;
    rendreAtv(); setTimeout(rendreAtv, 25100);
  }
  // Texte du bouton, avec la roue de chargement si besoin ; rien n'est refait si rien ne change
  // (sinon la roue repartirait à zéro à chaque mise à jour de la page).
  function pilule(b, texte, pleine, charge) {
    const html = (charge ? '<i class="tourne" aria-hidden="true"></i>' : "") + texte;
    if (b.dataset.h !== html) { b.innerHTML = html; b.dataset.h = html; }
    b.classList.toggle("pleine", !!pleine);
    b.setAttribute("aria-busy", charge ? "true" : "false");
    if (charge) b.classList.remove("presse");
  }
  function poster(url) {
    return fetch(url, { method: "POST" }).then((r) => { if (!r.ok) throw 0; });
  }
  const bouton = (nom) => poster("/button/" + encodeURIComponent(nom) + "/press");
  function rendreAtv() {
    const $i = (id) => document.getElementById(id);
    const [ap, raison] = apTxt.split("|");
    const titre = $i("atv-titre"), sous = $i("atv-etat"), btn = $i("atv-btn"), sw = $i("atv-sw"), code = $i("atv-code");
    if (!titre) return;
    // Option « Afficher l'Apple TV » (encart de Journal et système)
    titre.closest(".atv").hidden = atvAffiche === false;
    const enc = $i("atv-encart");
    if (enc) {
      enc.querySelectorAll(".si-affiche").forEach((e) => { e.hidden = atvAffiche === false; });
      $i("atv-aff").setAttribute("aria-checked", String(atvAffiche !== false));
      $i("atv-liaison").textContent = atvEtat || "—";
      $i("atv-diag").textContent = atvDiag.replace(/^dernier red.marrage\s*:\s*/i, "") || "—";
    }
    if (attente && Date.now() > attenteFin) attente = "";
    const paire = ap === "oui";
    const chercheBrut = ap === "recherche" || (attente === "sync" && (ap === "non" || ap === "echec" || ap === "refus"));
    if (!chercheBrut) { rechDebut = 0; rechExpiree = false; }
    else if (!rechExpiree) {
      if (!rechDebut) { rechDebut = Date.now(); setTimeout(rendreAtv, 32100); }
      else if (Date.now() - rechDebut > 32000) { rechExpiree = true; attente = ""; }
    }
    const cherche = chercheBrut && !rechExpiree;
    const verifie = ap === "verif" || (attente === "code" && ap === "code");
    titre.textContent = paire ? ATV : "Apple TV";
    sw.hidden = !paire;
    code.hidden = !(ap === "code" || ap === "verif");
    btn.hidden = paire || ap === "verif" || ap === "";
    sous.className = (ap === "echec" || ap === "refus") && !cherche ? "alerte" : "";
    if (atvOn !== null) sw.setAttribute("aria-checked", String(atvOn));
    let t = "…";
    if (cherche) { t = "Recherche de l'Apple TV…"; pilule(btn, "Connexion…", true, true); }
    else if (rechExpiree) { t = "L'Apple TV n'a pas répondu : réessaie"; sous.className = "alerte"; pilule(btn, "Synchroniser", true, false); }
    else if (ap === "non") { t = "Pas encore synchronisée"; pilule(btn, "Synchroniser", true, false); }
    else if (ap === "code") {
      t = verifie ? "Vérification du code…" : "Tape le code affiché sur la télé";
      pilule(btn, attente === "annule" ? "Annulation…" : "Annuler", false, attente === "annule");
    }
    else if (ap === "verif") t = "Vérification du code…";
    else if (ap === "echec" && raison === "Annulé") { t = "Synchronisation annulée"; sous.className = ""; pilule(btn, "Synchroniser", true, false); }
    else if (ap === "echec") { t = raison || "Échec de l'appairage"; pilule(btn, "Synchroniser", true, false); }
    else if (ap === "refus") { t = "L'Apple TV ne reconnaît plus l'ESP32"; pilule(btn, "Synchroniser", true, false); }
    else if (paire) {
      t = Date.now() < reussi ? "Apple TV synchronisée ✓"
        : atvOn === false ? "L'ampli ne suit pas l'Apple TV"
        : atvEtat && !/^d.sactiv/i.test(atvEtat) ? atvEtat : "…";
    }
    sous.textContent = t;
    const ok = $i("atv-ok"), pin = $i("atv-pin");
    if (ok) pilule(ok, verifie ? "" : "Valider", true, verifie);
    if (pin) pin.disabled = verifie;
  }
  function etatAppairage(v) {
    apAvant = apTxt.split("|")[0];
    apTxt = v;
    const ap = v.split("|")[0];
    // L'attente s'arrête dès que l'ESP32 annonce l'étape suivante
    // (un ancien état encore en route juste après l'appui ne compte pas)
    const ancien = v === attenteAvant && Date.now() < attenteFin - 22000;
    if (!ancien && (ap !== apAvant || ap === "echec")) {
      if (attente === "sync" && ap !== "non" && ap !== "refus") attente = "";
      else if (attente === "annule" && ap !== "code") attente = "";
      else if (attente === "code" && ap !== "code" && ap !== "verif") attente = "";
    }
    if (v === "oui" && apAvant === "verif") { reussi = Date.now() + 5000; setTimeout(rendreAtv, 5100); }
    if (v === "code" && apAvant !== "code") { const p = document.getElementById("atv-pin"); if (p) p.value = ""; }
    rendreAtv();
  }
  function envoyerCode() {
    const p = document.getElementById("atv-pin");
    const v = p.value.replace(/\D/g, "");
    if (v.length !== 4) { p.focus(); return; }
    if (attente === "code") return;
    p.blur();
    attendre("code");
    poster("/text/" + encodeURIComponent("Code Apple TV") + "/set?value=" + v)
      .catch(() => { attente = ""; rendreAtv(); document.getElementById("atv-etat").textContent = "Échec de l'envoi du code"; });
  }
  function ligneAtv() {
    const l = $("div", { class: "atv" });
    const haut = $("div", { class: "atv-l" }, '<div class="atv-ic">' + ICONES.tv + '</div><div class="atv-txt"><b id="atv-titre">' +
      'Apple TV</b><small id="atv-etat">…</small></div>');
    const btn = $("button", { type: "button", class: "pilule pleine", id: "atv-btn", hidden: "" }, "Synchroniser");
    appui(btn);
    btn.addEventListener("click", () => {
      if (btn.getAttribute("aria-busy") === "true") return;  // déjà en cours
      const ap = apTxt.split("|")[0];
      const echoue = (quoi) => () => { attente = ""; rendreAtv(); document.getElementById("atv-etat").textContent = quoi; };
      if (ap === "code") { attendre("annule"); bouton("Annuler l'appairage").catch(echoue("Échec de l'annulation")); }
      else { rechDebut = 0; rechExpiree = false; attendre("sync"); bouton("Synchroniser l'Apple TV").catch(echoue("Échec de l'envoi")); }
    });
    const sw = $("button", { type: "button", class: "bascule", role: "switch", "aria-checked": "false", id: "atv-sw",
      "aria-label": ATV, hidden: "" });
    sw.addEventListener("click", () => {
      const voulu = sw.getAttribute("aria-checked") !== "true";
      atvOn = voulu;
      rendreAtv();
      poster("/switch/" + encodeURIComponent(ATV) + "/" + (voulu ? "turn_on" : "turn_off"))
        .catch(() => { atvOn = !voulu; rendreAtv(); });
    });
    haut.append(btn, sw);
    const code = $("div", { class: "atv-code", id: "atv-code", hidden: "" });
    const pin = $("input", { id: "atv-pin", type: "text", inputmode: "numeric", pattern: "[0-9]*", maxlength: "4",
      autocomplete: "one-time-code", placeholder: "····", "aria-label": "Code affiché sur la télé" });
    pin.addEventListener("input", () => {
      pin.value = pin.value.replace(/\D/g, "").slice(0, 4);
      if (pin.value.length === 4) envoyerCode();
    });
    pin.addEventListener("keydown", (e) => { if (e.key === "Enter") envoyerCode(); });
    const ok = appui($("button", { type: "button", class: "pilule pleine", id: "atv-ok" }, "Valider"));
    ok.addEventListener("click", () => { if (ok.getAttribute("aria-busy") !== "true") envoyerCode(); });
    code.append(pin, ok);
    l.append(haut, code);
    return l;
  }

  // État réel de l'ampli (prise Trigger Out) : touche mise en avant, et liseré irisé
  // autour de la carte quand l'ampli est allumé (comme la puce de l'icône).
  function etatAmpli(on) {  // true, false, ou null = inconnu (rien de mis en avant)
    document.querySelectorAll(".t.marche").forEach((e) => e.classList.toggle("actif", on === true));
    document.querySelectorAll(".t.veille").forEach((e) => e.classList.toggle("actif", on === false));
    document.getElementById("amp")?.classList.toggle("on", on === true);
    const s = document.getElementById("amp-etat");
    if (s) {
      s.textContent = on === true ? "Allumé" : on === false ? "En veille" : "";
      s.className = "etat" + (on === true ? " on" : on === false ? " off" : "");
    }
  }

  // Mesures affichées dans « Journal et système »
  const MESURES = [
    [/temp.rature esp32|temperature_esp32/i, "Température de l'ESP32", (v) => v.toFixed(0) + " °C"],
    [/tension trigger|tension_trigger/i, "Tension Trigger Out de l'ampli", (v) => v.toFixed(1) + " V"],
    [/signal wi.?fi|wifi_signal/i, "Signal Wi-Fi de l'ESP32", (v) => v.toFixed(0) + " dBm"],
  ];
  function mesure(cle, v) {
    const i = MESURES.findIndex(([re]) => re.test(cle));
    if (i < 0) return;
    const el = document.getElementById("m" + i);
    if (el) el.textContent = Number.isFinite(v) ? MESURES[i][2](v) : "—";
  }

  function connecter() {
    const pt = document.getElementById("pt");
    const lien = (on) => { pt.className = on ? "pt on" : "pt"; pt.lastChild.textContent = on ? "En ligne" : "Hors ligne"; };
    const es = new EventSource("/events");
    es.onopen = () => lien(true);
    es.onerror = () => lien(false);
    es.addEventListener("state", (e) => {
      try {
        const d = JSON.parse(e.data);
        const cle = [d.name_id, d.name, d.id].filter(Boolean).join("|");
        if (/Code HomeKit/.test(cle)) afficherCode(d.state ?? d.value ?? "");
        else if (/afficher[ _]l.apple/i.test(cle)) { atvAffiche = d.value === true || /^on$/i.test(String(d.state)); rendreAtv(); }
        else if (/apple[ _]tv[ _]diagnostic/i.test(cle)) { atvDiag = String(d.state ?? d.value ?? ""); rendreAtv(); }
        else if (/suivre/i.test(cle)) { atvOn = d.value === true || /^on$/i.test(String(d.state)); rendreAtv(); }
        else if (/apple[ _]tv[ _]appairage/i.test(cle)) etatAppairage(String(d.state ?? d.value ?? ""));
        else if (/apple[ _]tv[ _].tat/i.test(cle)) { atvEtat = String(d.state ?? d.value ?? ""); rendreAtv(); }
        else if (/ampli[ _].tat[ _]r.el/i.test(cle)) {
          const v = String(d.state ?? d.value ?? "");
          etatAmpli(/^allum/i.test(v) ? true : /^.teint/i.test(v) ? false : null);
        }
        else if (/ampli[ _]allum/i.test(cle)) {}  // remplacé par « Ampli état réel »
        else mesure(cle, Number(d.value));
      } catch (_) {}
    });
    es.addEventListener("log", (e) => journal(e.data));
  }

  // Balises de la web app : icône, plein écran, barre d'état transparente.
  // iOS les lit au moment de « Sur l'écran d'accueil » et les garde ensuite (nom et icône figés).
  function balises() {
    document.querySelectorAll('link[rel="icon"]').forEach((e) => e.remove());
    const h = document.head;
    h.append($("meta", { name: "viewport", content: "width=device-width,initial-scale=1,viewport-fit=cover" }));
    h.append($("meta", { name: "theme-color", content: "#000000" }));
    h.append($("meta", { name: "color-scheme", content: "dark" }));
    h.append($("meta", { name: "format-detection", content: "telephone=no" }));
    h.append($("meta", { name: "apple-mobile-web-app-capable", content: "yes" }));
    h.append($("meta", { name: "mobile-web-app-capable", content: "yes" }));
    h.append($("meta", { name: "apple-mobile-web-app-status-bar-style", content: "black-translucent" }));
    h.append($("meta", { name: "apple-mobile-web-app-title", content: "CXA Remote" }));
    h.append($("link", { rel: "apple-touch-icon", href: ICONE }));
    h.append($("link", { rel: "icon", type: "image/png", href: ICONE }));
  }

  function construire() {
    document.querySelectorAll("esp-app").forEach((e) => e.remove());
    document.title = "CXA Remote";
    balises();
    document.head.append($("style", {}, CSS));

    const main = $("main");
    main.append($("header", {}, '<img class="logo" alt="" src="' + ICONE + '"><div class="titre"><h1>CXA Remote</h1>' +
      '<p>Cambridge CXA61</p></div><div class="pt" id="pt" title="Connexion"><i></i><span>Hors ligne</span></div>'));

    main.append($("div", { class: "lbl" }, '<span>Ampli</span><span class="etat" id="amp-etat"></span>'));
    const ampli = $("section", { class: "carte ampli", id: "amp" });
    const r1 = $("div", { class: "rang" });
    r1.append(touche("Marche", "Marche", "marche", "marche ico"), touche("Veille", "Veille", "veille", "veille ico"));
    const r2 = $("div", { class: "rang" });
    r2.append(touche("Volume Moins", "Volume moins", "moins", "vol ico"), touche("Volume Plus", "Volume plus", "plus", "vol ico"),
      touche("Muet", "Muet", "muet", "large ico"));
    ampli.append(r1, r2, ligneAtv());
    main.append(ampli);

    main.append($("div", { class: "lbl" }, "<span>Entrées</span>"));
    const entrees = $("section", { class: "carte" });
    const r3 = $("div", { class: "ent" });
    [["A1"], ["A2"], ["A3"], ["A4"], ["D1"], ["D2"], ["D3"], ["USB"], ["Bluetooth", "BT"], ["MP3"]].forEach(([n, l, ic]) =>
      r3.append(touche("Entrée " + n, l || n, ic, "p")));
    entrees.append(r3);
    main.append(entrees);


    main.append($("div", { class: "lbl" }, "<span>HomeKit</span>"));
    main.append($("section", { class: "carte hk" },
      '<div class="hk-ic">' + MAISON + '</div><div class="hk-txt"><small>Code d\'appairage HomeKit</small>' +
      '<div class="etiq" id="code">···-··-···</div></div>'));

    const det = $("details", {}, "<summary>Journal et système" + ICONES.chevron + "</summary>");
    const zone = $("div", { class: "det" });
    MESURES.forEach(([, nom], i) => {
      const ligne = $("div", { class: "info" });
      const t = $("span"); t.textContent = nom;
      const b = $("b", { id: "m" + i }); b.textContent = "—";
      ligne.append(t, b);
      zone.append(ligne);
    });
    zone.append($("div", { id: "journal" }, '<div class="vide">Aucun envoi pour l\'instant.</div>'));
    // Oublier l'Apple TV : confirmation d'abord (il faudra la synchroniser à nouveau)
    const oubli = appui($("button", { type: "button", class: "t large oubli si-affiche", "aria-label": "Oublier l'Apple TV" },
      ICONES.tv + "<b>Oublier l'Apple TV</b>"));
    oubli.addEventListener("click", () => {
      if (confirm("Oublier l'Apple TV ? Il faudra la synchroniser à nouveau.")) bouton("Oublier l'Apple TV").catch(() => {});
    });
    // Redémarrer : double confirmation (deuxième appui dans les 4 s, puis question)
    const R = "Redémarrer l'ESP32";
    const redem = appui($("button", { type: "button", class: "t large redem", "aria-label": R }, ICONES.redem + "<b>" + R + "</b>"));
    let arme = 0;
    const libelle = (html) => { redem.innerHTML = html; };
    const desarmer = () => { clearTimeout(arme); arme = 0; redem.classList.remove("armer"); libelle(ICONES.redem + "<b>" + R + "</b>"); };
    redem.addEventListener("click", () => {
      if (redem.getAttribute("aria-busy") === "true") return;
      if (!arme) {
        redem.classList.add("armer");
        libelle(ICONES.redem + "<b>Toucher encore pour redémarrer</b>");
        arme = setTimeout(desarmer, 4000);
        return;
      }
      desarmer();
      if (!confirm("Redémarrer l'ESP32 maintenant ? L'ampli ne répondra plus pendant une trentaine de secondes.")) return;
      redem.setAttribute("aria-busy", "true");
      libelle('<i class="tourne" aria-hidden="true"></i><b>Redémarrage…</b>');
      bouton(R).catch(() => {});
      setTimeout(() => { redem.removeAttribute("aria-busy"); desarmer(); }, 20000);
    });
    // Encart Apple TV : afficher ou masquer la ligne de la carte Ampli, état de la liaison, oubli
    const enc = $("div", { class: "encart", id: "atv-encart" },
      '<div class="encart-titre">' + ICONES.tv + "<span>Apple TV</span></div>");
    const lAff = $("div", { class: "info" }, "<span>Afficher dans la carte Ampli</span>");
    const aff = $("button", { type: "button", class: "bascule", role: "switch", "aria-checked": "true", id: "atv-aff",
      "aria-label": "Afficher l'Apple TV dans la carte Ampli" });
    aff.addEventListener("click", () => {
      const voulu = aff.getAttribute("aria-checked") !== "true";
      atvAffiche = voulu;
      rendreAtv();
      poster("/switch/" + encodeURIComponent(AFF) + "/" + (voulu ? "turn_on" : "turn_off"))
        .catch(() => { atvAffiche = !voulu; rendreAtv(); });
    });
    lAff.append(aff);
    enc.append(lAff,
      $("div", { class: "info si-affiche" }, '<span>Liaison</span><b id="atv-liaison">—</b>'),
      $("div", { class: "info si-affiche" }, '<span>Dernier redémarrage</span><b id="atv-diag">—</b>'),
      oubli);
    zone.append(enc, redem);
    det.append(zone);
    main.append(det);
    main.append($("p", { class: "pied" }, "ESP32 · ampli-cxa61.local"));

    document.body.replaceChildren($("div", { class: "aurore a1" }), $("div", { class: "aurore a2" }), main);
    connecter();
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", construire);
  else construire();
})();
