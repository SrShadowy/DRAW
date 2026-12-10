// Forma automática do "Rabisque aqui": versão curta da heurística do DRAW
// (Program/src/brush/stroke_auto_shape.cpp), com as mesmas tolerâncias.
// recognizeShape(pontos) devolve { name, path } ou null.
const recognizeShape = (() => {
  const LINE_DEVIATION = 0.06;  // desvio máximo da corda, em fração dela
  const LINE_MIN_CHORD = 0.5;   // corda mínima, em fração do caminho (senão é curva)
  const CLOSED_GAP = 0.25;      // fim a até isto do início = forma fechada
  const MAX_ERROR = 0.1;        // erro médio máximo, em fração do tamanho
  const SIMPLER_MARGIN = 0.03;  // o quadrilátero livre só ganha se errar isto a menos
  const ROUND_RATIO = 0.85;     // lados a até isto um do outro = iguais
  const AXIS_SNAP = 5;          // graus: quase reto vira reto
  const MIN_LENGTH = 24;        // traço menor que isto não vira forma
  const SAMPLES = 48;

  const dist = (a, b) => Math.hypot(b.x - a.x, b.y - a.y);
  const cross = (o, a, b) => (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);

  function resample(points, length) {
    const out = [points[0]];
    const step = length / SAMPLES;
    let walked = 0;
    let next = step;
    for (let i = 1; i < points.length; i++) {
      const a = points[i - 1];
      const segment = dist(a, points[i]);
      while (segment > 0 && walked + segment >= next && out.length < SAMPLES) {
        const t = (next - walked) / segment;
        out.push({ x: a.x + (points[i].x - a.x) * t, y: a.y + (points[i].y - a.y) * t });
        next += step;
      }
      walked += segment;
    }
    return out;
  }

  function line(points, pts, length) {
    const a = points[0];
    const b = { ...points[points.length - 1] };
    const chord = dist(a, b);
    if (chord < length * LINE_MIN_CHORD) return null;
    const tolerance = Math.max(2, chord * LINE_DEVIATION);
    if (pts.some((p) => Math.abs(cross(a, b, p)) / chord > tolerance)) return null;
    const deg = Math.atan2(Math.abs(b.y - a.y), Math.abs(b.x - a.x)) * 180 / Math.PI;
    if (deg < AXIS_SNAP) b.y = a.y;
    else if (deg > 90 - AXIS_SNAP) b.x = a.x;
    return { name: 'Reta', path: [a, b] };
  }

  // Caixa de menor área, testando um ângulo por grau.
  function minBox(pts) {
    let best = null;
    for (let deg = 0; deg < 90; deg++) {
      const box = boxAt(pts, deg);
      if (!best || box.a * box.b < best.a * best.b) best = box;
    }
    const snapped = best.deg < AXIS_SNAP || best.deg > 90 - AXIS_SNAP;
    return snapped ? boxAt(pts, 0) : best;
  }

  function boxAt(pts, deg) {
    const c = Math.cos(deg * Math.PI / 180);
    const s = Math.sin(deg * Math.PI / 180);
    const us = pts.map((p) => p.x * c + p.y * s);
    const vs = pts.map((p) => p.y * c - p.x * s);
    const [u0, u1, v0, v1] = [Math.min(...us), Math.max(...us), Math.min(...vs), Math.max(...vs)];
    const uc = (u0 + u1) / 2;
    const vc = (v0 + v1) / 2;
    return {
      deg, c, s, a: (u1 - u0) / 2, b: (v1 - v0) / 2,
      center: { x: uc * c - vc * s, y: uc * s + vc * c },
    };
  }

  const local = (box, p) => {
    const x = p.x - box.center.x;
    const y = p.y - box.center.y;
    return { x: x * box.c + y * box.s, y: y * box.c - x * box.s };
  };
  const world = (box, u, v) => ({
    x: box.center.x + u * box.c - v * box.s,
    y: box.center.y + u * box.s + v * box.c,
  });
  const mean = (pts, f) => pts.reduce((sum, p) => sum + f(p), 0) / pts.length;

  const ellipseError = (pts, box) => mean(pts, (p) => {
    const q = local(box, p);
    const norm = Math.hypot(q.x / box.a, q.y / box.b);
    return norm > 0 ? Math.hypot(q.x, q.y) * Math.abs(1 - 1 / norm) : Math.min(box.a, box.b);
  });
  const rectangleError = (pts, box) => mean(pts, (p) => {
    const q = local(box, p);
    return Math.min(Math.abs(box.a - Math.abs(q.x)), Math.abs(box.b - Math.abs(q.y)));
  });

  function segmentDistance(p, a, b) {
    const dx = b.x - a.x;
    const dy = b.y - a.y;
    const t = Math.max(0, Math.min(1, ((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy || 1)));
    return Math.hypot(p.x - a.x - dx * t, p.y - a.y - dy * t);
  }

  // Polígono de n cantos de maior área com vértices no próprio traço.
  function polygon(pts, n) {
    let best = null;
    let bestArea = 0;
    const pick = (from, corners) => {
      if (corners.length === n) {
        let area = 0;
        for (let i = 1; i < n - 1; i++) area += cross(corners[0], corners[i], corners[i + 1]);
        if (Math.abs(area) > bestArea) {
          bestArea = Math.abs(area);
          best = corners.slice();
        }
        return;
      }
      for (let i = from; i < pts.length; i++) {
        corners.push(pts[i]);
        pick(i + 1, corners);
        corners.pop();
      }
    };
    pick(0, []);
    if (!best) return null;
    const error = mean(pts, (p) => Math.min(...best.map((a, i) => segmentDistance(p, a, best[(i + 1) % n]))));
    return { corners: best, error };
  }

  const nearlyRectangular = (corners) => corners.every((corner, i) => {
    const u = corners[(i + corners.length - 1) % corners.length];
    const v = corners[(i + 1) % corners.length];
    const cosine = ((u.x - corner.x) * (v.x - corner.x) + (u.y - corner.y) * (v.y - corner.y))
      / (dist(corner, u) * dist(corner, v));
    return Math.abs(Math.acos(cosine) * 180 / Math.PI - 90) <= 10;
  });

  const closedPath = (corners) => [...corners, corners[0]];

  function closed(pts) {
    const box = minBox(pts);
    if (box.a < 6 || box.b < 6) return null;
    const scale = Math.sqrt(box.a * box.b);
    const ellipse = ellipseError(pts, box) / scale;
    const rectangle = rectangleError(pts, box) / scale;
    const triangle = polygon(pts, 3);
    const quad = polygon(pts, 4);
    const triangleError = triangle ? triangle.error / scale : Infinity;
    const quadError = quad ? quad.error / scale : Infinity;
    const simple = Math.min(ellipse, rectangle, triangleError);
    if (quadError + SIMPLER_MARGIN < simple && quadError <= MAX_ERROR && !nearlyRectangular(quad.corners)) {
      return { name: 'Quadrilátero', path: closedPath(quad.corners) };
    }
    if (simple > MAX_ERROR) return null;
    if (simple === triangleError) return { name: 'Triângulo', path: closedPath(triangle.corners) };

    let { a, b } = box;
    const equal = Math.min(a, b) >= Math.max(a, b) * ROUND_RATIO;
    if (equal) a = b = (a + b) / 2;
    if (simple === ellipse) {
      const path = [];
      for (let i = 0; i <= 96; i++) {
        const t = i / 96 * 2 * Math.PI;
        path.push(world(box, a * Math.cos(t), b * Math.sin(t)));
      }
      return { name: equal ? 'Círculo' : 'Elipse', path };
    }
    const corners = [world(box, a, b), world(box, -a, b), world(box, -a, -b), world(box, a, -b)];
    return { name: equal ? 'Quadrado' : 'Retângulo', path: closedPath(corners) };
  }

  return (points) => {
    if (points.length < 2) return null;
    let length = 0;
    for (let i = 1; i < points.length; i++) length += dist(points[i - 1], points[i]);
    if (length < MIN_LENGTH) return null;
    const pts = resample(points, length);
    const straight = line(points, pts, length);
    if (straight) return straight;
    return dist(points[0], points[points.length - 1]) <= length * CLOSED_GAP ? closed(pts) : null;
  };
})();
