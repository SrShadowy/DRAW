// Página "Baixar": completa os botões com versão, data e tamanho do último release. De onde vem,
// em ordem:
//   1. site/release.json, gravado pelo workflow "Site - release.json" a cada release: arquivo do
//      próprio site, sem limite nenhum;
//   2. a API do GitHub, chamada pelo navegador do visitante (60 pedidos por hora por IP, sem
//      login), se o JSON faltar; a resposta fica guardada 10 minutos para não gastar o limite;
//   3. a última resposta boa guardada neste navegador, se a API também falhar (pode estar velha);
//   4. os links do HTML, que apontam para releases/latest/download/<arquivo> e o GitHub
//      redireciona para o release mais recente: o download funciona, só faltam versão e tamanhos.
(() => {
  const REPO = 'SrShadowy/DRAW';
  const API_URL = `https://api.github.com/repos/${REPO}/releases/latest`;
  const SITE_JSON_URL = 'site/release.json';
  const CACHE_KEY = 'draw-latest-release';
  const CACHE_MS = 10 * 60 * 1000;   // dentro disso nem pergunta à API (não gasta o limite)
  const BYTES_PER_MB = 1024 * 1024;

  // Qual arquivo do release vai em cada botão (data-asset). Pelo padrão do nome, não pelo nome
  // exato: os nomes já mudaram entre versões (antes levavam a versão do AppImage).
  const ASSET_PATTERNS = {
    windows: /windows.*setup.*\.exe$/i,
    portable: /windows.*\.zip$/i,
    standard: /standard.*\.appimage$/i,
    avx2: /avx2.*\.appimage$/i,
    sse4: /sse4.*\.appimage$/i,
  };

  const page = document.getElementById('baixar');
  if (!page) return;
  const releaseLine = document.getElementById('release-line');
  const osNote = document.getElementById('os-note');
  const notesLink = document.getElementById('release-notes');
  const buttons = [...page.querySelectorAll('[data-asset]')];

  function detectOs() {
    const platform = navigator.userAgentData?.platform || navigator.platform || '';
    const text = `${platform} ${navigator.userAgent}`;
    if (/android|iphone|ipad|ipod/i.test(text)) return 'mobile';
    if (/windows|win32|win64/i.test(text)) return 'windows';
    if (/mac/i.test(text)) return 'mac';
    if (/linux|x11|cros/i.test(text)) return 'linux';
    return '';
  }

  const osTabs = [...page.querySelectorAll('.os-tab')];
  const osCards = [...page.querySelectorAll('.download[data-os]')];

  function selectMobileOs(os) {
    const target = os === 'linux' ? 'linux' : 'windows';
    for (const tab of osTabs) {
      tab.setAttribute('aria-selected', String(tab.dataset.osTab === target));
    }
    for (const card of osCards) {
      card.classList.toggle('is-selected', card.dataset.os === target);
    }
  }

  for (const tab of osTabs) {
    tab.addEventListener('click', () => selectMobileOs(tab.dataset.osTab));
  }

  // O cartão do sistema de quem visita vem primeiro e ganha o selo "Seu sistema".
  function markVisitorOs() {
    const os = detectOs();
    selectMobileOs(os);
    const card = page.querySelector(`.download[data-os="${os}"]`);
    if (card) {
      card.classList.add('mine');
      card.querySelector('.os-mine').hidden = false;
      return;
    }
    const notes = {
      mobile: 'O DRAW é para computador. Abra esta página no PC para baixar, ou baixe aqui e passe o arquivo para ele.',
      mac: 'Ainda não há versão para macOS. Por enquanto, o DRAW roda em Linux e Windows.',
    };
    if (notes[os]) {
      osNote.textContent = notes[os];
      osNote.hidden = false;
    }
  }

  function formatSize(bytes) {
    return `${Math.round(bytes / BYTES_PER_MB).toLocaleString('pt-BR')} MB`;
  }

  function formatDate(iso) {
    return new Date(iso).toLocaleDateString('pt-BR', { day: 'numeric', month: 'long', year: 'numeric' });
  }

  // { at, release } ou null. Fica no localStorage: vale entre visitas e serve de reserva.
  function readCache() {
    try {
      const saved = JSON.parse(localStorage.getItem(CACHE_KEY) || 'null');
      if (saved && saved.release && Array.isArray(saved.release.assets)) return saved;
    } catch { /* armazenamento bloqueado ou corrompido */ }
    return null;
  }

  function writeCache(release) {
    try {
      localStorage.setItem(CACHE_KEY, JSON.stringify({ at: Date.now(), release }));
    } catch { /* armazenamento bloqueado */ }
  }

  // Só o que a página usa, para o cache ficar pequeno.
  function pickFields(data) {
    return {
      tag: data.tag_name,
      published: data.published_at,
      notesUrl: data.html_url,
      assets: (data.assets || []).map((a) => ({ name: a.name, size: a.size, url: a.browser_download_url })),
    };
  }

  function applyRelease(release) {
    releaseLine.textContent = `Versão ${release.tag}, de ${formatDate(release.published)}. Grátis, sem cadastro.`;
    if (release.notesUrl) notesLink.href = release.notesUrl;
    for (const button of buttons) {
      const pattern = ASSET_PATTERNS[button.dataset.asset];
      const asset = pattern && release.assets.find((a) => pattern.test(a.name));
      if (!asset) {
        // Este release não trouxe esse arquivo: some o botão em vez de levar a um 404.
        button.hidden = true;
        continue;
      }
      button.hidden = false;
      button.href = asset.url;
      button.querySelector('.dl-size').textContent = formatSize(asset.size);
      button.title = asset.name;
    }
    // Um grupo de alternativas por sistema: sem nenhum arquivo, a frase de cima some junto.
    for (const variants of page.querySelectorAll('.dl-variants')) {
      const anyVariant = [...variants.children].some((b) => !b.hidden);
      variants.hidden = !anyVariant;
      variants.previousElementSibling.hidden = !anyVariant;
    }
  }

  function isRelease(release) {
    return release && typeof release.tag === 'string' && Array.isArray(release.assets);
  }

  async function fetchJson(url, options) {
    const response = await fetch(url, options);
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    return response.json();
  }

  // 1 e 2 da lista do topo. Falha (exceção) quando nenhum dos dois respondeu.
  async function fetchRelease(cached) {
    try {
      // no-cache: confere com o servidor se o arquivo mudou (um release novo aparece na hora).
      const fromSite = await fetchJson(SITE_JSON_URL, { cache: 'no-cache' });
      if (isRelease(fromSite)) return fromSite;
    } catch { /* sem o arquivo (antes do primeiro release com o workflow): vai para a API */ }
    if (cached && Date.now() - cached.at < CACHE_MS) return cached.release;
    const data = await fetchJson(API_URL, { headers: { Accept: 'application/vnd.github+json' } });
    return pickFields(data);
  }

  let loading = null;
  function loadRelease() {
    if (loading) return loading;
    const cached = readCache();
    page.classList.add('loading');
    loading = fetchRelease(cached)
      .then((release) => {
        // A resposta guardada reaproveitada não é regravada: o relógio dela continua correndo.
        if (release !== cached?.release) writeCache(release);
        applyRelease(release);
      })
      .catch(() => {
        loading = null;   // tenta de novo na próxima vez que a página aparecer
        if (cached) {
          applyRelease(cached.release);
          return;
        }
        releaseLine.textContent = 'Não deu para ler a versão agora, mas os botões baixam a mais recente do GitHub.';
      })
      .finally(() => page.classList.remove('loading'));
    return loading;
  }

  markVisitorOs();
  // Busca só quando a página aparece (main.js chama pageShown ao mostrar cada página).
  if (typeof pageShown !== 'undefined') pageShown.set('baixar', loadRelease);
  if (document.documentElement.dataset.page === 'baixar') loadRelease();
})();
