// Controle do som: só o botão e o painel. O motor Web Audio (sound-player.js)
// é baixado na primeira vez que alguém pede som — nada de áudio no carregamento da página.

const drawSound = (() => {
  const soundButton = document.getElementById('sound');
  const soundWrap = document.getElementById('sound-wrap');
  const soundPanel = document.getElementById('sound-panel');
  const playButton = document.getElementById('sound-play');
  const volumeRange = document.getElementById('volume');

  const MASTER_GAIN = 0.65;       // teto um pouco maior, ainda discreto
  const VOLUME_CURVE = 1.5;       // o slider responde mais perto do começo
  const DEFAULT_VOLUME = 30;      // posição inicial do slider (0 a 100)
  const AWAY_FACTOR = 0.55;       // fora do site: só um pouco mais baixo
  const AWAY_FADE_S = 0.45;       // suavidade da ida e da volta
  const VOLUME_FADE_S = 0.08;     // resposta ao arrastar o slider
  const CLOSE_DELAY_MS = 180;     // deixa o ponteiro chegar ao painel

  let player = null;
  let loadPromise = null;
  let soundCtx = null;
  let playing = false;
  let away = false;
  let userPaused = false;
  let lastPointer = 'mouse';
  let openTimer = 0;
  let userVolume = DEFAULT_VOLUME;

  try {
    const stored = localStorage.getItem('volume');
    const saved = stored === null ? NaN : Number(stored);
    if (Number.isFinite(saved) && saved >= 0 && saved <= 100) userVolume = saved;
  } catch { /* armazenamento bloqueado */ }
  volumeRange.value = String(userVolume);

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

  // O primeiro gesto em qualquer lugar da página serve como permissão de áudio.
  // O botão de som continua valendo para pausar e ajustar o volume.
  function startFromGesture(e) {
    if (playing || userPaused) return;
    if (e && e.target && soundWrap && soundWrap.contains(e.target)) return;
    start();
  }
  
  async function start() {
    if (playing || !ensureAudio()) return;
    document.removeEventListener('pointerdown', startFromGesture);
    document.addEventListener('keydown', startFromGesture, { passive: true });
    window.addEventListener('scroll', startFromGesture, { passive: true });
    window.addEventListener('wheel', startFromGesture, { passive: true });
    userPaused = false;
    try {
      const motor = await loadPlayer();
      motor.attach(soundCtx);
      await motor.start(volumeGain());
      player = motor;
      playing = true;
      show();
    } catch { /* sem motor, o botão continua pausado */ }
  }

  function stop() {
    if (!playing) return;
    playing = false;
    userPaused = true;
    if (player) player.stop();
    show();
  }

  function toggle() {
    if (playing) stop();
    else start();
  }

  function openPanel() {
    clearTimeout(openTimer);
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

  // Baixa o motor depois que a página assenta: no toque não há tempo para ir à rede.
  if ('requestIdleCallback' in window) {
    requestIdleCallback(() => loadPlayer().catch(() => {}), { timeout: 3000 });
  } else {
    addEventListener('load', () => loadPlayer().catch(() => {}));
  }

  show();

  return {
    get playing() { return playing; },
    get away() { return away; },
    get volume() { return volumeGain(); },
    get loaded() { return !!player; },
  };
})();
