/* Script próprio do tutorial: o main.js do index depende dos IDs das seções do site
   (viewer, formulário, download) e não roda aqui. */

(() => {
  const root = document.documentElement;

  // ---- tema (mesma chave do site) ----
  const themeButton = document.getElementById('theme');
  const themeColorMeta = document.querySelector('meta[name="theme-color"]');
  const showTheme = () => {
    const light = root.dataset.theme === 'light';
    themeColorMeta?.setAttribute('content', light ? '#f6f1e7' : '#17161a');
  };
  themeButton?.addEventListener('click', () => {
    const next = root.dataset.theme === 'light' ? 'dark' : 'light';
    root.dataset.theme = next;
    try {
      localStorage.setItem('theme', next);
    } catch { /* armazenamento bloqueado */ }
    showTheme();
  });
  showTheme();

  // ---- menu do celular ----
  const topBar = document.querySelector('.top');
  const menu = document.getElementById('menu');
  const setMenu = (open) => {
    topBar?.classList.toggle('open', open);
    menu?.setAttribute('aria-expanded', String(open));
  };
  menu?.addEventListener('click', () => {
    setMenu(!topBar.classList.contains('open'));
  });
  topBar?.querySelector('nav')?.addEventListener('click', (event) => {
    if (event.target.closest('a')) setMenu(false);
  });
  document.addEventListener('click', (event) => {
    if (topBar && !topBar.contains(event.target)) setMenu(false);
  });
  addEventListener('keydown', (event) => {
    if (event.key === 'Escape') setMenu(false);
  });

  // ---- voltar ao topo ----
  const up = document.getElementById('up');
  const syncUp = () => {
    if (up) up.hidden = scrollY < 600;
  };
  addEventListener('scroll', syncUp, { passive: true });
  syncUp();

})();
