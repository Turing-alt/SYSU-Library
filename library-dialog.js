// Shared, deliberately small message-dialog system for the HTML prototype.
(() => {
  const dialog = document.getElementById('library-message-dialog');
  const title = document.getElementById('library-message-title');
  const subtitle = document.getElementById('library-message-subtitle');
  const body = document.getElementById('library-message-body');
  const meta = document.getElementById('library-message-meta');
  const actions = document.getElementById('library-message-actions');
  let returnFocus = null;
  let replacementFocus = null;

  function close() { if (dialog.open) dialog.close(); }
  dialog.addEventListener('close', () => {
    if (dialog.open) return;
    const fallback = document.querySelector('.app.mode-circulation #circulation-query') ||
      document.querySelector('.app.mode-loans #loans-back') ||
      document.querySelector('.app.mode-receipt #receipt-back') ||
      document.querySelector('.app.mode-detail #detail-back');
    const candidate = returnFocus?.isConnected && !returnFocus.closest('[inert]') && returnFocus.getClientRects().length ? returnFocus : fallback;
    candidate?.focus({ preventScroll: true });
    returnFocus = null;
  });
  function open({ heading, english, text, tone = 'neutral', details = [], cancel, confirm = '完成 / DONE', onConfirm }) {
    if (dialog.open) close();
    returnFocus = replacementFocus || document.activeElement;
    dialog.dataset.tone = tone;
    title.textContent = heading;
    subtitle.textContent = english || '';
    body.textContent = text;
    meta.replaceChildren();
    details.forEach(([label, value]) => {
      const dt = document.createElement('dt'); dt.textContent = label;
      const dd = document.createElement('dd'); dd.textContent = value;
      meta.append(dt, dd);
    });
    meta.hidden = !details.length;
    actions.replaceChildren();
    if (cancel) {
      const back = document.createElement('button'); back.type = 'button'; back.textContent = cancel;
      back.addEventListener('click', close); actions.append(back);
    }
    const primary = document.createElement('button');
    primary.type = 'button'; primary.className = 'library-message-primary'; primary.textContent = confirm;
    primary.addEventListener('click', () => {
      if (primary.disabled) return;
      primary.disabled = true;
      const previousFocus = returnFocus;
      replacementFocus = previousFocus;
      if (onConfirm) returnFocus = null;
      try {
        close();
        if (onConfirm) onConfirm();
        if (onConfirm && !dialog.open && (document.activeElement === primary || document.activeElement === document.body) && previousFocus?.isConnected) {
          previousFocus.focus({ preventScroll: true });
        }
      }
      finally { replacementFocus = null; primary.disabled = false; }
    });
    actions.append(primary);
    dialog.showModal();
    (cancel ? actions.firstElementChild : primary).focus({ preventScroll: true });
  }
  window.libraryDialogs = { open, close };
})();
