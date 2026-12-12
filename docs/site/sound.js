// Controle do som: o botão, o painel e o autoplay possível. O navegador só libera áudio
// com som depois de um gesto (ou quando já confia no site), então tentamos no load apenas
// quando a política permite e, se não, o primeiro toque/tecla liga a música.

const drawSound = (() => {
  const soundButton = document.getElementById('sound');
  const soundWrap = document.getElementById('sound-wrap');
  const soundPanel = document.getElementById('sound-panel');
  const playButton = document.getElementById('sound-play');
  const volumeRange = document.getElementById('volume');
  const hintButton = document.getElementById('sound-hint');

  const MASTER_GAIN = 1.8;        // teto do volume; o limitador segura os picos
  const VOLUME_CURVE = 1.3;       // o slider responde mais perto do começo
  const DEFAULT_VOLUME = 70;      // posição inicial do slider (0 a 100)
  const AWAY_FACTOR = 0.7;        // fora do site: só um pouco mais baixo
  const AWAY_FADE_S = 0.45;       // suavidade da ida e da volta
  const VOLUME_FADE_S = 0.08;     // resposta ao arrastar o slider
  const CLOSE_DELAY_MS = 180;     // deixa o ponteiro chegar ao painel
  const AUTOPLAY_WAIT_MS = 1200;  // sem gesto o resume pode ficar pendente; não travar
  const HINT_DELAY_MS = 3000;     // espera o autoplay falhar antes de oferecer o som
  const SOUND_KEY = 'sound';      // 'off' quando a pessoa pausou de propósito
  const SILENT_KEYS = new Set(['Tab', 'Shift', 'Control', 'Alt', 'Meta', 'Escape']);

  let player = null;
  let loadPromise = null;
  let soundCtx = null;
  let playing = false;
  let starting = false;
  let autoTried = false;
  let away = false;
  let userPaused = false;   // pausou numa visita anterior: não insiste no autoplay
  let pausedHere = false;   // pausou nesta visita: o gesto não religa sozinho
  let lastPointer = 'mouse';
  let openTimer = 0;
  let userVolume = DEFAULT_VOLUME;

  try {
    const stored = localStorage.getItem('volume');
    const saved = stored === null ? NaN : Number(stored);
    if (Number.isFinite(saved) && saved >= 0 && saved <= 100) userVolume = saved;
    if (localStorage.getItem(SOUND_KEY) === 'off') userPaused = true;
  } catch { /* armazenamento bloqueado */ }
  volumeRange.value = String(userVolume);

  function saveSound(state) {
    try {
      localStorage.setItem(SOUND_KEY, state);
    } catch { /* armazenamento bloqueado */ }
  }

  function volumeGain() {
    return MASTER_GAIN * (userVolume / 100) ** VOLUME_CURVE * (away ? AWAY_FACTOR : 1);
  }

  function applyVolume(seconds) {
    if (player) player.setVolume(volumeGain(), seconds);
  }

  // O contexto nasce dentro do clique/toque: é o que autoriza o áudio no navegador.
  function ensureAudio() {
    if (!soundCtx) {
      const Ctx = window.AudioContext || window.webkitAudioContext;
      if (!Ctx) return false;
      soundCtx = new Ctx();
    }
    // Todo gesto retoma: no celular o sistema suspende o contexto entre toques.
    soundCtx.resume().catch(() => { /* gesto sem permissão */ });
    return true;
  }

  function loadPlayer() {
    if (player) return Promise.resolve(player);
    if (loadPromise) return loadPromise;
    loadPromise = new Promise((resolve, reject) => {
      const script = document.createElement('script');
      script.src = 'site/sound-player.js';
      script.onload = () => {
        if (!window.drawSoundPlayer) {
          loadPromise = null;
          reject(new Error('motor de som indisponível'));
          return;
        }
        resolve(window.drawSoundPlayer);
      };
      script.onerror = () => {
        loadPromise = null;
        reject(new Error('motor de som indisponível'));
      };
      document.head.appendChild(script);
    });
    return loadPromise;
  }

  function show() {
    document.documentElement.dataset.sound = playing ? 'on' : 'off';
    soundButton.setAttribute('aria-pressed', String(playing));
    soundButton.setAttribute('aria-label', playing
      ? 'Musiquinha da Sumi tocando. Clique para pausar'
      : 'Musiquinha da Sumi pausada. Clique para tocar');
    soundButton.title = playing ? 'Pausar a musiquinha da Sumi' : 'Tocar a musiquinha da Sumi';
    playButton.textContent = playing ? 'Pausar' : 'Tocar';
    playButton.setAttribute('aria-pressed', String(playing));
  }

  // O gesto continua valendo para ligar; só quem pausou nesta visita não é
  // surpreendido pelo som voltando enquanto navega.
  function startFromGesture(e) {
    if (playing || starting || pausedHere) return;
    if (e && e.target && soundWrap && soundWrap.contains(e.target)) return;
    if (e && e.type === 'keydown' && SILENT_KEYS.has(e.key)) return;
    start();
  }

  async function start() {
    if (playing || starting || !ensureAudio()) return;
    starting = true;
    pausedHere = false;
    hideHint();
    try {
      const motor = await loadPlayer();
      motor.attach(soundCtx);
      if (!(await motor.start(volumeGain()))) return;
      player = motor;
      playing = true;
      saveSound('on');
      show();
    } catch { /* sem motor, o botão continua pausado */ }
    finally {
      starting = false;
    }
    if (!playing) showHint();
  }

  function stop() {
    if (!playing) return;
    playing = false;
    pausedHere = true;
    userPaused = true;
    saveSound('off');
    hideHint();
    if (player) player.stop();
    show();
  }

  // O navegador diz se o site pode começar áudio com som sozinho. Sem essa
  // confirmação, criar o AudioContext no load só gera o aviso de bloqueio.
  function autoplayAllowed() {
    try {
      return typeof navigator.getAutoplayPolicy === 'function'
        && navigator.getAutoplayPolicy('audiocontext') === 'allowed';
    } catch {
      return false;
    }
  }

  function showHint() {
    if (!hintButton || playing || starting || pausedHere || userPaused) return;
    if (!soundPanel.hidden) return;
    hintButton.hidden = false;
  }

  function hideHint() {
    if (hintButton) hintButton.hidden = true;
  }

  // O navegador pode liberar o som sozinho (quando já confia no site); se não,
  // o primeiro toque/tecla chama start(). Não insistimos se a pessoa pausou.
  async function tryAutoplay() {
    if (autoTried || playing || starting || userPaused) return;
    autoTried = true;
    if (!autoplayAllowed() || !ensureAudio()) return;
    // Sem gesto, `resume` costuma ficar pendente até a primeira interação.
    const allowed = await Promise.race([
      soundCtx.resume().then(() => soundCtx.state === 'running').catch(() => false),
      new Promise((resolve) => setTimeout(() => resolve(false), AUTOPLAY_WAIT_MS)),
    ]);
    if (allowed) await start();
  }

  function toggle() {
    if (playing) stop();
    else start();
  }

  function openPanel() {
    clearTimeout(openTimer);
    hideHint();
    soundPanel.hidden = false;
    soundButton.setAttribute('aria-expanded', 'true');
  }

  function closePanel() {
    clearTimeout(openTimer);
    openTimer = setTimeout(() => {
      if (soundPanel.matches(':hover') || soundPanel.contains(document.activeElement)) return;
      soundPanel.hidden = true;
      soundButton.setAttribute('aria-expanded', 'false');
    }, CLOSE_DELAY_MS);
  }

  function setAway(on) {
    if (away === on) return;
    away = on;
    applyVolume(AWAY_FADE_S);
  }

  soundButton.addEventListener('pointerdown', (e) => { lastPointer = e.pointerType; });
  soundButton.addEventListener('pointerenter', (e) => {
    if (e.pointerType === 'mouse') openPanel();
  });
  soundButton.addEventListener('pointerleave', (e) => {
    if (e.pointerType === 'mouse') closePanel();
  });
  soundButton.addEventListener('focus', openPanel);
  soundButton.addEventListener('click', () => {
    // No toque não há hover: o toque abre o painel e inicia o som.
    if (lastPointer !== 'mouse') {
      openPanel();
      start();
      return;
    }
    toggle();
  });

  soundPanel.addEventListener('pointerenter', openPanel);
  soundPanel.addEventListener('pointerleave', (e) => {
    if (e.pointerType === 'mouse') closePanel();
  });
  soundPanel.addEventListener('focusin', openPanel);
  playButton.addEventListener('click', toggle);

  if (hintButton) {
    hintButton.addEventListener('click', () => {
      hideHint();
      start();
    });
  }

  volumeRange.addEventListener('input', () => {
    userVolume = Number(volumeRange.value);
    try {
      localStorage.setItem('volume', String(userVolume));
    } catch { /* armazenamento bloqueado */ }
    applyVolume(VOLUME_FADE_S);
  });

  document.addEventListener('pointerdown', (e) => {
    if (!soundWrap.contains(e.target)) closePanel();
  });
  document.addEventListener('focusin', (e) => {
    if (!soundWrap.contains(e.target)) closePanel();
  });

  // No site o som fica no volume cheio; fora da janela ele só baixa um pouco.
  document.addEventListener('pointermove', (e) => {
    if (e.pointerType === 'mouse') setAway(false);
  }, { passive: true });
  document.documentElement.addEventListener('pointerenter', () => setAway(false));
  document.documentElement.addEventListener('pointerleave', () => setAway(true));

  // No toque não há hover: qualquer gesto na página conta como "no site".
  document.addEventListener('pointerdown', (e) => {
    if (e.pointerType !== 'mouse') setAway(false);
  }, { passive: true });

  document.addEventListener('visibilitychange', () => {
    setAway(document.hidden);
  });

  document.addEventListener('pointerdown', startFromGesture, { passive: true });
  document.addEventListener('keydown', startFromGesture);

  // Baixa o motor depois que a página assenta: no toque não há tempo para ir à rede.
  if ('requestIdleCallback' in window) {
    requestIdleCallback(() => loadPlayer().catch(() => {}), { timeout: 3000 });
  } else {
    addEventListener('load', () => loadPlayer().catch(() => {}));
  }

  // Tenta o autoplay assim que a página carrega; o fallback é o gesto acima.
  if (document.readyState === 'complete') {
    tryAutoplay().catch(() => {});
  } else {
    addEventListener('load', () => tryAutoplay().catch(() => {}), { once: true });
  }





  // Se nada começou sozinho, um rótulo discreto mostra onde o som mora.
  setTimeout(showHint, HINT_DELAY_MS);

  show();

  return {
    get playing() { return playing; },
    get away() { return away; },
    get volume() { return volumeGain(); },
    get loaded() { return !!player; },
  };
})();
