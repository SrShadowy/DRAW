const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
const root = document.documentElement;
const calm = () => root.dataset.motion === 'calm';

// Páginas pelo #endereço; sem JavaScript, tudo aparece em sequência.
const pages = [...document.querySelectorAll('.page')];
const tabs = [...document.querySelectorAll('.tabs a')];
const SITE_TITLE = document.title;
const up = document.getElementById('up');
const topBar = document.querySelector('.top');
const menu = document.getElementById('menu');
const menuLabel = document.getElementById('menu-label');
const pageShown = new Map();
const LEAVE_MS = 260; // igual à animação .leaving do CSS
let leaving = 0;
let landAtEnd = false;

const currentPage = () => pages.find((p) => p.id === root.dataset.page);
// Quem rola é o miolo da página (a página é uma moldura do tamanho da tela; ver .page-body no CSS).
const bodyOf = (page) => page.querySelector('.page-body');
const scroller = () => bodyOf(currentPage());

function pageFor(hash) {
  const target = hash && document.getElementById(hash);
  return target ? target.closest('.page') : null;
}

function showPage(page, { focus }) {
  root.dataset.page = page.id;
  for (const tab of tabs) {
    if (tab.hash === `#${page.id}`) {
      tab.setAttribute('aria-current', 'page');
      menuLabel.textContent = tab.textContent;
    } else {
      tab.removeAttribute('aria-current');
    }
  }
  setMenu(false);
  const previous = pages[pages.indexOf(page) - 1];
  up.hidden = !previous;
  if (previous) {
    const label = `Voltar para ${tabs.find((t) => t.hash === `#${previous.id}`).textContent}`;
    up.href = `#${previous.id}`;
    up.title = label;
    up.setAttribute('aria-label', label);
  }
  const heading = page.querySelector('h1, h2');
  document.title = page === pages[0] ? SITE_TITLE : `${heading.textContent.trim()} — DRAW`;
  const body = bodyOf(page);
  body.scrollTop = landAtEnd ? body.scrollHeight : 0;
  lastScroll = body.scrollTop;
  landAtEnd = false;
  if (focus) heading.focus({ preventScroll: true });
  pageShown.get(page.id)?.();
}

// Menu do celular
function setMenu(open) {
  topBar.classList.toggle('open', open);
  menu.setAttribute('aria-expanded', String(open));
  if (open) showTopBar({ linger: 0 });
  else if (!topBar.contains(document.activeElement)) scheduleTopHide();
}
menu.addEventListener('click', () => setMenu(!topBar.classList.contains('open')));
topBar.querySelector('nav').addEventListener('click', (e) => {
  if (e.target.closest('a')) setMenu(false);
});
document.addEventListener('click', (e) => {
  if (!topBar.contains(e.target)) setMenu(false);
});
addEventListener('keydown', (e) => {
  if (e.key === 'Escape') setMenu(false);
});

// Cabeçalho: a tela fica limpa, mas a navegação não some para sempre. No desktop ele
// aparece quando o ponteiro chega ao topo, ao subir a página ou ao focar pelo teclado,
// e se recolhe quando o ponteiro descansa longe dali. No toque, sobe e desce com a
// rolagem. Movimento reduzido mantém a barra sempre visível.
const hoverFine = matchMedia('(hover: hover) and (pointer: fine)');
const TOP_ZONE_PX = 96;    // faixa do topo que traz a barra de volta
const TOP_IDLE_MS = 2200;  // tempo de ponteiro parado antes de limpar a tela
const TOP_INTRO_MS = 3200; // primeira visita: dá tempo de ler a navegação
let lastScroll = 0;
let scrollQueued = false;
let topTimer = 0;
let pointerAtTop = false;

function hideTopBar() {
  if (calm() || topBar.classList.contains('open')) return;
  topBar.classList.add('is-hidden');
}

function scheduleTopHide(ms = TOP_IDLE_MS) {
  clearTimeout(topTimer);
  if (!hoverFine.matches || calm()) return;
  topTimer = setTimeout(() => {
    if (pointerAtTop || topBar.contains(document.activeElement)) return;
    hideTopBar();
  }, ms);
}

function showTopBar({ linger = TOP_IDLE_MS } = {}) {
  clearTimeout(topTimer);
  topBar.classList.remove('is-hidden');
  if (linger > 0) scheduleTopHide(linger);
}

addEventListener('pointermove', (e) => {
  if (!hoverFine.matches || e.pointerType !== 'mouse') return;
  const atTop = e.clientY <= TOP_ZONE_PX;
  if (atTop && !pointerAtTop) showTopBar();
  else if (!atTop && pointerAtTop) scheduleTopHide();
  pointerAtTop = atTop;
}, { passive: true });

topBar.addEventListener('focusin', () => showTopBar({ linger: 0 }));
topBar.addEventListener('focusout', () => {
  if (!topBar.contains(document.activeElement)) scheduleTopHide();
});

function syncTopBar() {
  const y = Math.max(0, scroller().scrollTop);
  const goingDown = y > lastScroll;
  if (goingDown && y > 80) hideTopBar();
  else if (!goingDown) showTopBar();
  lastScroll = y;
  scrollQueued = false;
}

// O evento de rolagem de um elemento não sobe até a janela: escuta na captura e fica só com o
// miolo da página que está à mostra.
addEventListener('scroll', (e) => {
  if (e.target !== scroller() || scrollQueued) return;
  scrollQueued = true;
  requestAnimationFrame(syncTopBar);
}, { passive: true, capture: true });

// Primeira visita: a barra aparece, dá tempo de ler e se recolhe.
if (hoverFine.matches && !calm()) showTopBar({ linger: TOP_INTRO_MS });

addEventListener('hashchange', () => {
  const next = pageFor(location.hash.slice(1));
  const old = currentPage();
  if (!next || next === old) return;
  clearTimeout(leaving);
  pages.forEach((p) => p.classList.remove('leaving'));
  root.dataset.dir = pages.indexOf(next) < pages.indexOf(old) ? 'up' : 'down';
  old.classList.add('leaving');
  leaving = setTimeout(() => {
    old.classList.remove('leaving');
    showPage(next, { focus: true });
  }, LEAVE_MS);
});

// Rolar além do fim (ou do começo) do tópico passa para o próximo (ou o anterior).
const EDGE_PX = 2;
const WHEEL_GAP_MS = 220;   // pausa que separa um gesto de rolagem do outro
const WHEEL_NEEDED_PX = 60;
const SWIPE_PX = 60;
const LINE_PX = 16;         // Firefox mede a roda em linhas
let lastWheel = 0;
let wheelSum = 0;
let streakAtEdge = false;

function atEdge(dir) {
  const body = scroller();
  if (dir > 0) return body.scrollTop + body.clientHeight >= body.scrollHeight - EDGE_PX;
  return body.scrollTop <= EDGE_PX;
}

function turnPage(dir) {
  const target = pages[pages.indexOf(currentPage()) + dir];
  if (!target) return;
  landAtEnd = dir < 0;
  location.hash = target.id;
}

// O gesto só vira a página se já começou na borda: quem rola até o fim não é jogado adiante sem querer,
// e a inércia do touchpad depois da troca não vira outra página.
addEventListener('wheel', (e) => {
  if (e.ctrlKey || !e.deltaY) return;
  const dir = Math.sign(e.deltaY);
  const now = performance.now();
  if (now - lastWheel > WHEEL_GAP_MS) {
    streakAtEdge = atEdge(dir);
    wheelSum = 0;
  }
  lastWheel = now;
  if (!streakAtEdge || !atEdge(dir)) return;
  wheelSum += e.deltaY * (e.deltaMode === 1 ? LINE_PX : 1);
  if (Math.abs(wheelSum) < WHEEL_NEEDED_PX) return;
  streakAtEdge = false;
  turnPage(dir);
}, { passive: true });

let touch = null;
addEventListener('touchstart', (e) => {
  if (e.touches.length !== 1 || e.target.closest('#pad, input, iframe')) return (touch = null);
  touch = { y: e.touches[0].clientY, atTop: atEdge(-1), atEnd: atEdge(1) };
}, { passive: true });
addEventListener('touchend', (e) => {
  if (!touch) return;
  const dy = touch.y - e.changedTouches[0].clientY;
  const dir = Math.sign(dy);
  if (Math.abs(dy) >= SWIPE_PX && (dir > 0 ? touch.atEnd : touch.atTop)) turnPage(dir);
  touch = null;
}, { passive: true });

// Inclinação 3D só com mouse: no toque atrapalharia a rolagem.
const MAX_TILT_DEG = 7;
for (const el of document.querySelectorAll('.tilt:not(.easel)')) {
  el.addEventListener('pointermove', (e) => {
    if (e.pointerType !== 'mouse' || calm()) return;
    const box = el.getBoundingClientRect();
    const x = (e.clientX - box.left) / box.width - 0.5;
    const y = (e.clientY - box.top) / box.height - 0.5;
    el.style.setProperty('--rx', `${-y * MAX_TILT_DEG}deg`);
    el.style.setProperty('--ry', `${x * MAX_TILT_DEG}deg`);
  });
  el.addEventListener('pointerleave', () => {
    el.style.removeProperty('--rx');
    el.style.removeProperty('--ry');
  });
}

// Camadas
const stack = document.querySelector('.stack');
const openRange = document.getElementById('open');
const toggleLayers = document.getElementById('toggle-layers');
const LAYERS_MS = 1400;
const LAYERS_DELAY_MS = 350;
let opened = 0;
let layersFrame = 0;
let layersDelay = 0;

function setOpen(value) {
  opened = value;
  stack.style.setProperty('--open', value.toFixed(3));
  openRange.value = Math.round(value * 100);
  toggleLayers.textContent = value > 0.5 ? 'Juntar' : 'Separar';
}

function stopLayers() {
  cancelAnimationFrame(layersFrame);
  clearTimeout(layersDelay);
}

function animateOpen(to) {
  stopLayers();
  if (calm()) return setOpen(to);
  const from = opened;
  const duration = LAYERS_MS * Math.abs(to - from);
  const start = performance.now();
  const easeInOut = (t) => (t < 0.5 ? 2 * t * t : 1 - (-2 * t + 2) ** 2 / 2);
  const frame = (now) => {
    const t = duration > 0 ? Math.min(1, (now - start) / duration) : 1;
    setOpen(from + (to - from) * easeInOut(t));
    if (t < 1) layersFrame = requestAnimationFrame(frame);
  };
  layersFrame = requestAnimationFrame(frame);
}

openRange.addEventListener('input', () => {
  stopLayers();
  setOpen(Number(openRange.value) / 100);
});
toggleLayers.addEventListener('click', () => animateOpen(opened > 0.5 ? 0 : 1));
pageShown.set('camadas', () => {
  stopLayers();
  if (calm()) return setOpen(1);
  setOpen(0);
  layersDelay = setTimeout(() => animateOpen(1), LAYERS_DELAY_MS);
});

// Galeria: sem JavaScript, cada miniatura abre a imagem inteira.
const view = document.getElementById('view');
const viewCaption = document.getElementById('view-caption');
const thumbs = [...document.querySelectorAll('.thumbs a')];
for (const thumb of thumbs) {
  thumb.addEventListener('click', (e) => {
    e.preventDefault();
    const picture = thumb.querySelector('img');
    view.src = thumb.href;
    view.setAttribute('width', picture.getAttribute('width'));
    view.setAttribute('height', picture.getAttribute('height'));
    view.alt = picture.alt;
    viewCaption.textContent = thumb.dataset.caption;
    thumbs.forEach((t) => (t === thumb ? t.setAttribute('aria-current', 'true') : t.removeAttribute('aria-current')));
  });
}

// Rabisco: a ponta persegue o ponteiro; quanto mais estabilizador, mais devagar.
const pad = document.getElementById('pad');
const ctx = pad.getContext('2d');
const stab = document.getElementById('stab');
const dots = [...document.querySelectorAll('.ink-dot')];
let color = dots[0].dataset.color;
let target = null;
let tip = null;

// Forma automática, como no programa: parar a ponta no fim do traço e soltar.
const HOLD_MS = 600;
const HOLD_RADIUS = 4; // px de tela
const notice = document.getElementById('shape');
let before = null;  // o desenho antes do traço, para trocar o rabisco pela forma
let trail = [];     // por onde a ponta passou
let anchor = null;
let holdTimer = 0;
let shape = null;

function waitForHold(point) {
  if (anchor && Math.hypot(point.x - anchor.x, point.y - anchor.y) <= HOLD_RADIUS * devicePixelRatio) return;
  anchor = point;
  shape = null;
  notice.hidden = true;
  clearTimeout(holdTimer);
  holdTimer = setTimeout(() => {
    shape = recognizeShape(trail);
    if (!shape) return;
    notice.textContent = `${shape.name} — solte para aplicar`;
    notice.hidden = false;
  }, HOLD_MS);
}

function applyShape() {
  clearTimeout(holdTimer);
  notice.hidden = true;
  if (!shape) return;
  const pressure = trail.reduce((sum, p) => sum + p.p, 0) / trail.length;
  ctx.putImageData(before, 0, 0);
  ctx.strokeStyle = color;
  ctx.lineCap = ctx.lineJoin = 'round';
  ctx.lineWidth = (1 + pressure * 8) * devicePixelRatio;
  ctx.beginPath();
  shape.path.forEach((p, i) => (i ? ctx.lineTo(p.x, p.y) : ctx.moveTo(p.x, p.y)));
  ctx.stroke();
  shape = null;
}

function resizePad() {
  const copy = document.createElement('canvas');
  copy.width = pad.width;
  copy.height = pad.height;
  if (pad.width) copy.getContext('2d').drawImage(pad, 0, 0);
  const width = Math.round(pad.clientWidth * devicePixelRatio);
  const height = Math.round(pad.clientHeight * devicePixelRatio);
  if (!width || !height || (width === pad.width && height === pad.height)) return;
  pad.width = width;
  pad.height = height;
  if (copy.width) ctx.drawImage(copy, 0, 0);
}

function position(e) {
  // offsetX/Y já vêm no espaço do próprio canvas.
  return {
    x: e.offsetX * devicePixelRatio,
    y: e.offsetY * devicePixelRatio,
    p: e.pointerType === 'pen' ? e.pressure : 0.5,
  };
}

function step() {
  if (!target) return;
  const follow = 1 - Number(stab.value) / 100;
  const next = {
    x: tip.x + (target.x - tip.x) * follow,
    y: tip.y + (target.y - tip.y) * follow,
    p: tip.p + (target.p - tip.p) * follow,
  };
  ctx.strokeStyle = color;
  ctx.lineCap = 'round';
  ctx.lineWidth = (1 + next.p * 8) * devicePixelRatio;
  ctx.beginPath();
  ctx.moveTo(tip.x, tip.y);
  ctx.lineTo(next.x, next.y);
  ctx.stroke();
  const last = trail[trail.length - 1];
  if (Math.hypot(next.x - last.x, next.y - last.y) > 0.5) trail.push(next);
  tip = next;
  requestAnimationFrame(step);
}

pad.addEventListener('pointerdown', (e) => {
  pad.setPointerCapture(e.pointerId);
  const idle = !target;
  target = position(e);
  tip = { ...target };
  before = ctx.getImageData(0, 0, pad.width, pad.height);
  trail = [tip];
  anchor = null;
  waitForHold(target);
  if (idle) requestAnimationFrame(step);
});
pad.addEventListener('pointermove', (e) => {
  if (!target) return;
  target = position(e);
  waitForHold(target);
});
for (const type of ['pointerup', 'pointercancel']) {
  pad.addEventListener(type, () => {
    if (!target) return;
    target = null;
    applyShape();
  });
}
for (const dot of dots) {
  dot.setAttribute('aria-pressed', dot === dots[0]);
  dot.addEventListener('click', () => {
    color = dot.dataset.color;
    dots.forEach((d) => d.setAttribute('aria-pressed', d === dot));
  });
}
document.getElementById('clear').addEventListener('click', () => ctx.clearRect(0, 0, pad.width, pad.height));
// O canvas nasce numa página escondida: ajusta quando ela aparece.
new ResizeObserver(resizePad).observe(pad);

// Contato: o formulário só carrega quando pedem.
const formButton = document.getElementById('open-form');
const form = document.getElementById('form');
formButton.addEventListener('click', () => {
  form.hidden = !form.hidden;
  formButton.setAttribute('aria-expanded', String(!form.hidden));
  formButton.textContent = form.hidden ? 'Responder aqui' : 'Fechar formulário';
  if (!form.hidden) form.scrollIntoView({ behavior: calm() ? 'auto' : 'smooth' });
});

// Animações: segue o sistema até a pessoa escolher no botão.
const motionButton = document.getElementById('motion');
function showMotion() {
  motionButton.setAttribute('aria-pressed', String(!calm()));
  motionButton.title = calm() ? 'Ligar animações' : 'Desligar animações';
}
motionButton.addEventListener('click', () => {
  root.dataset.motion = calm() ? 'full' : 'calm';
  try {
    localStorage.setItem('motion', root.dataset.motion);
  } catch { /* armazenamento bloqueado */ }
  showMotion();
});
reducedMotion.addEventListener('change', () => {
  try {
    if (localStorage.getItem('motion')) return;
  } catch { /* armazenamento bloqueado */ }
  root.dataset.motion = reducedMotion.matches ? 'calm' : 'full';
  showMotion();
});
showMotion();

// Tema
const themeButton = document.getElementById('theme');
const themeColorMeta = document.querySelector('meta[name="theme-color"]');
const showTheme = () => {
  // O ícone (sol ou lua) troca pelo CSS; aqui só a cor da barra do navegador.
  const light = root.dataset.theme === 'light';
  themeColorMeta?.setAttribute('content', light ? '#f6f1e7' : '#17161a');
};
themeButton.addEventListener('click', () => {
  const next = root.dataset.theme === 'light' ? 'dark' : 'light';
  root.dataset.theme = next;
  try {
    localStorage.setItem('theme', next);
  } catch { /* armazenamento bloqueado */ }
  showTheme();
});
showTheme();

// Por último, para a página pedida no endereço já encontrar tudo pronto.
showPage(pageFor(location.hash.slice(1)) ?? pages[0], { focus: false });
