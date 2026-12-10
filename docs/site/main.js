const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;

// Inclinação 3D que segue o ponteiro (só mouse; no toque atrapalharia a rolagem).
const MAX_TILT_DEG = 7;
if (!calm) {
  for (const el of document.querySelectorAll('.tilt:not(.easel)')) {
    el.addEventListener('pointermove', (e) => {
      if (e.pointerType !== 'mouse') return;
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
}

// Camadas: abrem conforme a seção rola.
const layers = document.querySelector('.layers');
const stack = document.querySelector('.stack');
const OPEN_AT = 0.7; // fração da rolagem em que as folhas já estão todas abertas
function openLayers() {
  const box = layers.getBoundingClientRect();
  const travel = box.height - innerHeight;
  const progress = travel > 0 ? -box.top / travel : 1;
  const open = calm ? 1 : Math.min(1, Math.max(0, progress / OPEN_AT));
  stack.style.setProperty('--open', open.toFixed(3));
}
addEventListener('scroll', openLayers, { passive: true });
addEventListener('resize', openLayers);
openLayers();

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
  if (width === pad.width && height === pad.height) return;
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
addEventListener('resize', resizePad);
resizePad();

// Tema: escuro por padrão; a escolha fica guardada no navegador.
const themeButton = document.getElementById('theme');
const root = document.documentElement;
const showTheme = () => { themeButton.textContent = root.dataset.theme === 'light' ? '☾' : '☀'; };
themeButton.addEventListener('click', () => {
  const next = root.dataset.theme === 'light' ? 'dark' : 'light';
  root.dataset.theme = next;
  localStorage.setItem('theme', next);
  showTheme();
});
showTheme();
