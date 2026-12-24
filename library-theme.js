// Shared appearance state for the entry page and the library prototype.
(() => {
  const key = 'sysu-library-theme';
  let theme = 'dark';
  try { theme = localStorage.getItem(key) === 'light' ? 'light' : 'dark'; } catch { /* Keep the dark default. */ }
  document.documentElement.dataset.theme = theme;

  function syncButtons() {
    document.querySelectorAll('[data-theme-toggle]').forEach(button => {
      const light = theme === 'light';
      button.setAttribute('aria-label', light ? '切换到暗色模式' : '切换到亮色模式');
      button.setAttribute('title', light ? '切换到暗色模式' : '切换到亮色模式');
      button.setAttribute('aria-pressed', String(light));
    });
  }
  function set(value, persist = true) {
    theme = value === 'light' ? 'light' : 'dark';
    document.documentElement.dataset.theme = theme;
    if (persist) try { localStorage.setItem(key, theme); } catch { /* Appearance still changes in this tab. */ }
    syncButtons();
  }
  document.addEventListener('DOMContentLoaded', () => {
    document.querySelectorAll('[data-theme-toggle]').forEach(button => button.addEventListener('click', () => set(theme === 'light' ? 'dark' : 'light')));
    syncButtons();
  });
  window.addEventListener('storage', event => { if (event.key === key) set(event.newValue, false); });
  window.libraryTheme = { set, get value() { return theme; } };
})();
