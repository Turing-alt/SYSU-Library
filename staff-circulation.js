/* Local demonstration of librarian operations. No authentication or backend. */
(() => {
  if (window.libraryRole !== 'admin') return;
  const storageKey = 'sysu-library-staff-preview-v1';
  const day = 86400000;
  const app = document.querySelector('.app');
  const shell = document.getElementById('circulation-shell');
  const query = document.getElementById('circulation-query');
  const summary = document.getElementById('circulation-book');
  const rows = document.getElementById('circulation-records');
  const tabs = document.getElementById('circulation-tabs');
  const feedback = document.getElementById('circulation-feedback');
  const pagination = document.getElementById('circulation-pagination');
  const dialog = document.getElementById('circulation-dialog');
  const actionForm = document.getElementById('circulation-action-form');
  const fields = document.getElementById('circulation-dialog-fields');
  const dialogError = document.getElementById('circulation-dialog-error');
  const confirmButton = document.getElementById('circulation-dialog-confirm');
  let tab = 'checkout';
  let bookId = 'machine-learning';
  let selectedCopy = null;
  let page = 1;
  let expiryTimer;
  let dialogAction;
  const previousInert = new Map();
  const pageSize = 10;
  const readers = [
    { id: '2026000188', name: '林同学' }, { id: '2026000206', name: '陈同学' },
    { id: '2026000302', name: '周同学' }, { id: '2026000303', name: '李同学' },
    { id: '2026000304', name: '王同学' }, { id: '2026000305', name: '赵同学' }
  ];
  const catalog = window.librarySearch.books.map(book => ({ ...book }));
  const englishTitles = {
    'machine-learning': 'MACHINE LEARNING', 'ai-modern': 'ARTIFICIAL INTELLIGENCE: A MODERN APPROACH (4TH EDITION)',
    'deep-learning': 'DEEP LEARNING', 'ai-introduction': 'INTRODUCTION TO ARTIFICIAL INTELLIGENCE',
    'pattern-recognition': 'PATTERN RECOGNITION AND MACHINE LEARNING'
  };
  function seed() {
    const now = Date.now();
    const copies = Array.from({ length: 6 }, (_, index) => ({ id: `SYSU-ML-${String(index + 1).padStart(3, '0')}`, bookId: 'machine-learning' }));
    [['ai-modern', 'SYSU-AI-001'], ['deep-learning', 'SYSU-DL-001'], ['ai-introduction', 'SYSU-AIINTRO-001'], ['pattern-recognition', 'SYSU-PR-001']].forEach(([bookId, id]) => copies.push({ id, bookId }));
    return {
      version: 1, copies,
      requests: [
        { id: 'RES-2026-00128', bookId: 'machine-learning', readerId: readers[0].id, createdAt: now, expiresAt: now + 2 * 3600000, state: 'pending' },
        { id: 'RES-2026-00131', bookId: 'machine-learning', readerId: readers[1].id, createdAt: now - 600000, expiresAt: now + 2 * 3600000 - 600000, state: 'pending' }
      ],
      loans: [
        { id: 'LO-DEMO-01001', bookId: 'machine-learning', copyId: 'SYSU-ML-004', readerId: readers[2].id, borrowedAt: now - 12 * day, dueAt: now + 18 * day },
        { id: 'LO-DEMO-01002', bookId: 'machine-learning', copyId: 'SYSU-ML-005', readerId: readers[3].id, borrowedAt: now - 22 * day, dueAt: now + 8 * day },
        { id: 'LO-DEMO-01003', bookId: 'machine-learning', copyId: 'SYSU-ML-006', readerId: readers[4].id, borrowedAt: now - 35 * day, dueAt: now - 5 * day },
        { id: 'LO-DEMO-01004', bookId: 'pattern-recognition', copyId: 'SYSU-PR-001', readerId: readers[2].id, borrowedAt: now - 10 * day, dueAt: now + 20 * day }
      ],
      events: []
    };
  }
  let data;
  let storageError = '';
  try {
    const stored = localStorage.getItem(storageKey);
    data = stored ? JSON.parse(stored) : seed();
    if (data.version !== 1 || !Array.isArray(data.loans) || !Array.isArray(data.requests) || !Array.isArray(data.copies)) throw new Error('演示数据格式异常');
    if (!stored) localStorage.setItem(storageKey, JSON.stringify(data));
  } catch (error) {
    data = seed(); storageError = '本地预览数据无法读取或保存，请允许浏览器使用本地存储后重新打开页面。';
  }
  const normalize = text => String(text).replace(/\s+/g, '').toUpperCase();
  const number = count => String(count).padStart(2, '0');
  const date = value => new Date(value).toLocaleDateString('zh-CN', { year: 'numeric', month: '2-digit', day: '2-digit' }).replaceAll('/', '.');
  const time = value => new Date(value).toLocaleTimeString('zh-CN', { hour: '2-digit', minute: '2-digit', hour12: false });
  const reader = id => readers.find(item => item.id === id);
  const activeLoans = source => source.loans.filter(loan => !loan.returnedAt);
  const pending = source => source.requests.filter(request => request.state === 'pending' && request.expiresAt > Date.now());
  const availableCopies = (source, id) => source.copies.filter(copy => copy.bookId === id && !activeLoans(source).some(loan => loan.copyId === copy.id));
  const unreserved = (source, id) => availableCopies(source, id).length - pending(source).filter(request => request.bookId === id).length;
  const assert = (condition, message) => { if (!condition) throw new Error(message); };
  function element(tag, className, text) {
    const node = document.createElement(tag); node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }
  function message(text, tone = 'success') {
    feedback.textContent = text; feedback.dataset.tone = tone; feedback.hidden = false;
  }
  function transact(operation) {
    assert(!storageError, storageError);
    const next = JSON.parse(localStorage.getItem(storageKey) || JSON.stringify(data));
    next.requests.forEach(request => { if (request.state === 'pending' && request.expiresAt <= Date.now()) request.state = 'expired'; });
    const result = operation(next);
    localStorage.setItem(storageKey, JSON.stringify(next));
    data = next;
    return result;
  }
  function availableReader(source, id, ownRequestId = null) {
    assert(reader(id), '未找到该读者号，请核对后重新输入。可在输入框中选择演示读者。');
    const loans = activeLoans(source).filter(loan => loan.readerId === id);
    assert(!loans.some(loan => loan.dueAt < Date.now()), '该读者有逾期未还图书，暂不能新增借阅。');
    const held = pending(source).filter(request => request.readerId === id && request.id !== ownRequestId).length;
    assert(loans.length + held < 5, '该读者已达到 5 册借阅与暂留名额的演示上限。');
  }
  function nextId(prefix, source) { return `${prefix}-${Date.now().toString(36).toUpperCase()}-${source.events.length + 1}`; }
  function audit(source, type, details) { source.events.push({ type, ...details, staff: 'ADMIN-01', at: Date.now() }); }
  function bookScope() {
    const requests = pending(data).filter(request => request.bookId === bookId);
    const loans = activeLoans(data).filter(loan => loan.bookId === bookId && (!selectedCopy || loan.copyId === selectedCopy));
    return { checkout: requests, checkin: loans, overdue: loans.filter(loan => loan.dueAt < Date.now()) };
  }
  function onsiteReason() {
    if (storageError) return storageError;
    if (selectedCopy && activeLoans(data).some(loan => loan.copyId === selectedCopy)) return '该副本已借出，请先完成归还。';
    if (!availableCopies(data, bookId).length) return '该书的实体副本已全部借出。';
    if (unreserved(data, bookId) <= 0) return '剩余在馆名额已被申请暂留，暂不能办理现场借阅。';
    return '';
  }
  function action(label, callback, secondary = false) {
    const button = element('button', `circulation-action${secondary ? ' is-secondary' : ''}`, label);
    button.type = 'button'; button.addEventListener('click', callback); return button;
  }
  function openDialog(title, subtitle, label, build, operation) {
    const english = {
      '借阅申请详情': 'CHECK OUT REQUEST', '驳回借阅申请': 'REJECT BORROW REQUEST',
      '现场借阅 · 添加借阅人': 'ON-SITE CHECKOUT'
    };
    document.getElementById('circulation-dialog-title').textContent = title;
    document.getElementById('circulation-dialog-subtitle').textContent = english[title] || 'LIBRARY CIRCULATION';
    document.getElementById('circulation-dialog-intro').textContent = subtitle;
    confirmButton.textContent = label; confirmButton.disabled = false;
    dialogError.hidden = true; fields.replaceChildren(); build(); dialogAction = operation; dialog.showModal();
    fields.querySelector('input:not([readonly]), textarea')?.focus({ preventScroll: true });
  }
  function field(label, id, { value = '', list, multiline = false, readonly = false } = {}) {
    const wrapper = element('div', 'circulation-field');
    const heading = element('div', 'circulation-field-heading');
    const name = element('label', '', label); name.htmlFor = id;
    const input = document.createElement(multiline ? 'textarea' : 'input');
    input.id = id; input.name = id; input.required = !readonly; input.readOnly = readonly;
    input.value = value; input.autocomplete = 'off';
    heading.append(name);
    if (readonly) heading.append(element('span', 'circulation-field-hint', '自动填入 · 不可更改'));
    wrapper.append(heading, input); fields.append(wrapper);
    if (list) {
      input.setAttribute('list', `${id}-options`); const options = document.createElement('datalist'); options.id = `${id}-options`;
      list.forEach(([value, text]) => { const option = document.createElement('option'); option.value = value; option.textContent = text; options.append(option); }); fields.append(options);
    }
    return input;
  }
  function detail(text) { fields.append(element('p', 'circulation-dialog-detail', text)); }
  function copyField(source) {
    return field('核对实体副本编号 / COPY ID', 'circulation-copy-id', {
      value: selectedCopy || '', list: availableCopies(data, source).map(copy => [copy.id, '可借副本'])
    });
  }
  function checkout(request) {
    const book = catalog.find(book => book.id === request.bookId);
    let copyInput;
    openDialog('借阅申请详情', '核对读者身份和交付的实体书，确认后正式建立借阅。', '确认交书 / CHECK OUT', () => {
      detail(`申请编号：${request.id}\n读者：${reader(request.readerId)?.name} · ${request.readerId}\n书名：${book.title}\n取书截止：${date(request.expiresAt)} ${time(request.expiresAt)}`);
      copyInput = copyField(book.id);
      fields.append(element('p', 'circulation-dialog-note', '申请只暂留书目的名额，交书时才绑定实际副本。演示借期为 30 天。'));
    }, () => transact(source => {
      const current = source.requests.find(item => item.id === request.id);
      assert(current?.state === 'pending' && current.expiresAt > Date.now(), '申请已过期或已处理，请返回列表查看最新记录。');
      availableReader(source, current.readerId, current.id);
      assert(!activeLoans(source).some(loan => loan.readerId === current.readerId && loan.bookId === current.bookId), '该读者已借有这本书，请先处理原借阅。');
      const copyId = normalize(copyInput.value);
      assert(availableCopies(source, current.bookId).some(copy => copy.id === copyId), '该副本不属于此书或已经借出，请核对实体编号。');
      source.loans.push({ id: nextId('LO', source), requestId: current.id, bookId: current.bookId, copyId, readerId: current.readerId, borrowedAt: Date.now(), dueAt: Date.now() + 30 * day });
      current.state = 'fulfilled'; current.copyId = copyId; audit(source, 'checkout', { requestId: current.id, copyId });
      return `已确认借出 ${copyId}，读者为 ${reader(current.readerId).name}。借期 30 天，副本和申请状态已同步更新（网页演示）。`;
    }));
  }
  function reject(request) {
    let reason;
    const book = catalog.find(item => item.id === request.bookId);
    openDialog('驳回借阅申请', '请说明原因。驳回后将释放该申请的暂留名额。', '确认驳回 / REJECT', () => {
      field('申请编号 / REQUEST NO.', 'circulation-request-no', { value: request.id, readonly: true });
      field('书籍名称 / BOOK TITLE', 'circulation-book-title', { value: book.title, readonly: true });
      reason = field('驳回原因 / REASON', 'circulation-rejection', { multiline: true });
      field('经办人 / STAFF ID', 'circulation-staff-id', { value: 'ADMIN-01', readonly: true });
    }, () => transact(source => {
      const current = source.requests.find(item => item.id === request.id);
      assert(current?.state === 'pending' && current.expiresAt > Date.now(), '申请已过期或已处理，不能重复驳回。');
      assert(reason.value.trim().length > 0, '请填写驳回原因。');
      current.state = 'rejected'; current.reason = reason.value.trim(); audit(source, 'reject', { requestId: current.id, reason: current.reason });
      return '申请已驳回，暂留名额已释放，驳回原因已保存在本地演示记录中。';
    }));
  }
  function onsite() {
    const book = catalog.find(item => item.id === bookId);
    let readerInput, copyInput;
    openDialog('现场借阅 · 添加借阅人', '核对读者和实体副本。现场借阅会使用一个未被申请暂留的名额。', '确认现场借出 / CHECK OUT', () => {
      detail(`${book.title}\n索书号：${book.call}`);
      readerInput = field('借阅人读者号 / READER ID', 'circulation-reader-id', { list: readers.map(item => [item.id, item.name]) });
      copyInput = copyField(bookId);
      fields.append(element('p', 'circulation-dialog-note', '演示读者号：2026000188 林同学、2026000206 陈同学、2026000302 周同学、2026000303 李同学、2026000304 王同学、2026000305 赵同学。'));
    }, () => transact(source => {
      const id = readerInput.value.trim(); const copyId = normalize(copyInput.value);
      availableReader(source, id);
      assert(!activeLoans(source).some(loan => loan.readerId === id && loan.bookId === book.id), '该读者已经借有这本书，不能重复办理。');
      assert(!pending(source).some(request => request.readerId === id && request.bookId === book.id), '该读者已有这本书的有效申请，请从申请列表办理核销。');
      assert(unreserved(source, book.id) > 0, '没有未被申请暂留的可借名额，现场借阅未提交。');
      assert(availableCopies(source, book.id).some(copy => copy.id === copyId), '该副本不存在、不属于此书或已经借出。');
      source.loans.push({ id: nextId('LO', source), bookId: book.id, copyId, readerId: id, borrowedAt: Date.now(), dueAt: Date.now() + 30 * day, source: 'onsite' });
      audit(source, 'onsite', { copyId, readerId: id });
      return `现场借出已登记：${copyId} · ${reader(id).name}。在馆数量和现场可借名额已更新（网页演示）。`;
    }));
  }
  function checkin(loan) {
    const book = catalog.find(item => item.id === loan.bookId);
    confirmOperation({
      heading: '确认实体归还', english: 'CONFIRM BOOK RETURN',
      text: `请核对手中的《${book.title}》与实体副本。确认后将记录归还并释放该副本。${loan.dueAt < Date.now() ? '\n当前已逾期，仍可正常归还。' : ''}`,
      details: [['借阅编号', loan.id], ['副本编号', loan.copyId], ['借阅人', `${reader(loan.readerId)?.name} · ${loan.readerId}`]],
      confirm: '确认归还 / CHECK IN'
    }, () => transact(source => {
      const current = source.loans.find(item => item.id === loan.id);
      assert(current && !current.returnedAt, '该副本已经归还，不能重复办理。');
      current.returnedAt = Date.now(); current.returnedBy = 'ADMIN-01'; audit(source, 'checkin', { loanId: current.id, copyId: current.copyId });
      return `${current.copyId} 已归还。归还时间和办理人已记录，副本恢复可借（网页演示）。`;
    }));
  }
  function remind(loan) {
    confirmOperation({
      heading: '发送逾期站内提醒', english: 'SEND OVERDUE REMINDER',
      text: '你借阅的图书已逾期，请尽快携带实体书到馆归还。\n此预览仅登记本地站内消息，不发送短信或邮件。',
      details: [['接收读者', `${reader(loan.readerId)?.name} · ${loan.readerId}`], ['副本编号', loan.copyId], ['应还日期', date(loan.dueAt)]],
      confirm: '发送提醒 / SEND'
    }, () => transact(source => {
      const current = source.loans.find(item => item.id === loan.id);
      assert(current && !current.returnedAt && current.dueAt < Date.now(), '该借阅已归还或不再逾期，无需发送提醒。');
      assert(!current.lastRemindedAt || Date.now() - current.lastRemindedAt >= day, '近 24 小时已发送过提醒，请勿重复发送。');
      current.lastRemindedAt = Date.now(); audit(source, 'reminder', { loanId: current.id, readerId: current.readerId });
      return '站内提醒已登记到本地演示记录，上次提醒时间已更新。';
    }));
  }
  function resultDialog(text) {
    window.libraryDialogs.open({ heading: '操作已完成', english: 'ACTION COMPLETED', text,
      confirm: '完成 / DONE' });
  }
  function failureDialog(error) {
    const text = error.message || '操作未保存，请稍后重试。';
    const mismatch = text.includes('副本') && (text.includes('不属于') || text.includes('不存在'));
    window.libraryDialogs.open({
      heading: mismatch ? '异常：副本不匹配' : '操作未完成',
      english: mismatch ? 'ERROR: COPY MISMATCH DETECTED' : 'UNABLE TO COMPLETE',
      tone: 'error',
      text: mismatch ? `输入的副本编号与当前图书不匹配，或该副本已借出。\n请核对实体书后重新输入或扫描。` : text,
      confirm: mismatch ? '重新扫描 / RESCAN' : '返回办理 / BACK',
      onConfirm: () => {
        if (!dialog.open) return;
        const input = fields.querySelector('#circulation-copy-id') || fields.querySelector('textarea, input:not([readonly])');
        if (mismatch && input) input.value = '';
        input?.focus({ preventScroll: true });
      }
    });
  }
  function confirmOperation(options, operation) {
    window.libraryDialogs.open({ ...options, cancel: '返回办理 / BACK', onConfirm: () => {
      try { const result = operation(); render(); resultDialog(result); }
      catch (error) { failureDialog(error); }
    } });
  }
  actionForm.addEventListener('submit', event => {
    event.preventDefault(); if (confirmButton.disabled) return;
    confirmButton.disabled = true;
    try { const result = dialogAction(); dialog.close(); render(); resultDialog(result); }
    catch (error) { failureDialog(error); }
    finally { confirmButton.disabled = false; }
  });
  document.getElementById('circulation-dialog-cancel').addEventListener('click', () => dialog.close());
  dialog.addEventListener('close', () => { dialogAction = null; });

  function renderSummary(book) {
    const available = availableCopies(data, book.id).length;
    const held = pending(data).filter(request => request.bookId === book.id).length;
    const total = data.copies.filter(copy => copy.bookId === book.id).length;
    const reason = onsiteReason();
    const strip = element('div', 'circulation-book-summary');
    const title = element('div', 'circulation-book-title');
    title.append(element('h2', '', book.title), element('p', '', `${englishTitles[book.id]} · ${book.id === 'machine-learning' ? '周志华' : book.author}`));
    const meta = element('div', 'circulation-book-meta');
    const topLine = element('p', 'circulation-book-topline');
    topLine.append(element('span', '', `索书号 ${book.call.replace('/', ' / ')}`), element('span', reason ? 'circulation-unavailable' : 'circulation-available', reason ? '暂不可现场借阅' : '可现场借阅'));
    meta.append(topLine, element('p', '', `馆藏 ${total} 册 · 在馆 ${available} 册 · 借出 ${total - available} 册`), element('p', '', `申请暂留 ${held} 册 · 现场可借 ${Math.max(0, available - held)} 册`));
    if (selectedCopy) meta.append(element('p', 'circulation-scope', `当前副本：${selectedCopy}；借书申请按书目匹配，归还与逾期按此副本筛选。`));
    const site = element('div', 'circulation-site');
    const add = element('button', '', '添加借阅人 / ADD READER'); add.type = 'button'; add.disabled = !!reason;
    add.addEventListener('click', onsite); site.append(add, element('p', '', reason || '现场借阅'));
    strip.append(title, meta, site); summary.replaceChildren(strip);
  }
  function render() {
    clearTimeout(expiryTimer);
    const next = pending(data).reduce((minimum, request) => Math.min(minimum, request.expiresAt), Infinity);
    if (Number.isFinite(next)) expiryTimer = setTimeout(() => { if (!dialog.open) render(); else expiryTimer = setTimeout(render, 1000); }, Math.min(2147483647, Math.max(1, next - Date.now() + 20)));
    const scope = bookId ? bookScope() : { checkout: [], checkin: [], overdue: [] };
    document.getElementById('circulation-total').textContent = number(scope.checkout.length);
    tabs.querySelectorAll('button').forEach(button => { button.setAttribute('aria-pressed', String(button.dataset.tab === tab)); button.querySelector('span').textContent = `(${number(scope[button.dataset.tab].length)})`; });
    rows.replaceChildren(); pagination.hidden = true;
    if (!bookId) return;
    const book = catalog.find(item => item.id === bookId); renderSummary(book);
    const headings = tab === 'checkout' ? ['申请编号 / REQUEST NO.', '读者 / READER', '书籍详情 / PUBLICATION', '取书截止 / DEADLINE', '状态 / STATUS', '操作 / ACTIONS'] : ['借阅编号 / LOAN NO.', '读者 / READER', '图书与副本 / COPY', '应还日期 / DUE', '状态 / STATUS', '操作 / ACTIONS'];
    const columns = element('div', 'circulation-columns'); columns.setAttribute('aria-hidden', 'true');
    headings.forEach(text => columns.append(element('span', '', text))); rows.append(columns);
    const records = scope[tab];
    if (!records.length) {
      rows.append(element('div', 'circulation-empty', tab === 'checkout' ? '当前图书没有有效借书申请，可在名额允许时办理现场借阅。' : tab === 'checkin' ? '当前查询范围内没有未归还的借阅，副本可能已归还。' : '当前查询范围内没有逾期未还记录。'));
    }
    const pageCount = Math.max(1, Math.ceil(records.length / pageSize)); page = Math.min(page, pageCount);
    records.slice((page - 1) * pageSize, page * pageSize).forEach(record => {
      const pendingRecord = tab === 'checkout'; const overdue = !pendingRecord && record.dueAt < Date.now();
      const row = element('article', 'circulation-row'); row.setAttribute('aria-label', `${record.id} ${reader(record.readerId)?.name}`);
      row.append(element('span', 'circulation-id', record.id));
      const person = element('div', ''); person.append(element('p', '', reader(record.readerId)?.name || '未登记读者'), element('small', '', record.readerId)); row.append(person);
      const publication = element('div', ''); publication.append(element('p', 'circulation-row-title', book.title), element('small', '', pendingRecord ? book.call.replace('/', ' / ') : record.copyId)); row.append(publication);
      const timeline = element('div', ''); timeline.append(element('p', '', date(pendingRecord ? record.expiresAt : record.dueAt)), element('small', overdue ? 'circulation-late' : '', pendingRecord ? `${time(record.expiresAt)} 截止` : overdue ? `逾期 ${Math.max(1, Math.floor((Date.now() - record.dueAt) / day))} 天` : `剩余 ${Math.ceil((record.dueAt - Date.now()) / day)} 天`)); row.append(timeline);
      const status = element('div', ''); status.append(element('span', `circulation-status is-${pendingRecord ? 'pending' : overdue ? 'overdue' : 'onloan'}`, pendingRecord ? '待取书 / READY' : overdue ? '已逾期 / OVERDUE' : '借阅中 / ON LOAN')); row.append(status);
      const actions = element('div', '');
      if (pendingRecord) actions.append(action('办理借出 / CHECK OUT', () => checkout(record)), action('驳回申请 / REJECT', () => reject(record), true));
      else {
        if (tab === 'overdue') {
          const reminder = action('发送提醒 / REMIND', () => remind(record));
          const recent = record.lastRemindedAt && Date.now() - record.lastRemindedAt < day;
          reminder.disabled = !!recent; if (recent) reminder.textContent = '今日已提醒 / SENT';
          actions.append(reminder);
          if (record.lastRemindedAt) actions.append(element('small', '', `上次 ${date(record.lastRemindedAt)} ${time(record.lastRemindedAt)}`));
        }
        actions.append(action('办理归还 / CHECK IN', () => checkin(record)));
      }
      if (storageError) actions.querySelectorAll('button').forEach(button => { button.disabled = true; });
      row.append(actions); rows.append(row);
    });
    if (pageCount > 1) {
      pagination.replaceChildren(); pagination.hidden = false;
      const prev = action('上一页', () => { page--; render(); }); prev.disabled = page === 1;
      const next = action('下一页', () => { page++; render(); }); next.disabled = page === pageCount;
      pagination.append(prev, element('span', '', `${page} / ${pageCount} · 共 ${records.length} 条`), next);
    }
    if (storageError) message(storageError, 'error');
  }
  function search() {
    const term = normalize(query.value); selectedCopy = null; page = 1; feedback.hidden = true;
    const copy = data.copies.find(item => normalize(item.id) === term);
    const exact = catalog.filter(book => normalize(book.title) === term || normalize(book.call) === term || book.id.toUpperCase() === term);
    const matches = copy ? catalog.filter(book => book.id === copy.bookId) : exact.length ? exact : catalog.filter(book => normalize(book.title).includes(term) || normalize(book.call).includes(term));
    if (!term || !matches.length) {
      bookId = null; render(); summary.replaceChildren();
      rows.append(element('div', 'circulation-empty', !term ? '请先输入书名、索书号或实体副本编号。' : '没有找到匹配的图书或副本，请核对编号后重新查询。')); return;
    }
    if (matches.length > 1) {
      bookId = null; render(); summary.replaceChildren();
      rows.append(element('p', 'circulation-empty', `找到 ${matches.length} 本图书，请选择要办理的书目。`));
      matches.forEach(book => {
        const choice = element('button', 'circulation-book-choice', book.title); choice.type = 'button';
        choice.append(element('small', '', book.call)); choice.addEventListener('click', () => { bookId = book.id; query.value = book.title; render(); }); rows.append(choice);
      }); return;
    }
    bookId = matches[0].id; selectedCopy = copy?.id || null; render();
  }
  document.getElementById('circulation-search').addEventListener('submit', event => { event.preventDefault(); search(); });
  tabs.addEventListener('click', event => {
    const button = event.target.closest('button[data-tab]'); if (!button) return;
    tab = button.dataset.tab; page = 1; feedback.hidden = true;
    if (bookId) render(); else { tabs.querySelectorAll('button').forEach(item => item.setAttribute('aria-pressed', String(item === button))); }
  });
  function open(initialTab) {
    if (initialTab) tab = initialTab;
    app.classList.add('mode-circulation'); shell.inert = false;
    previousInert.clear();
    for (const sibling of [...app.children]) if (sibling !== shell && sibling !== dialog) { previousInert.set(sibling, sibling.inert); sibling.inert = true; }
    render(); shell.scrollTop = 0; query.focus({ preventScroll: true });
  }
  function close() {
    if (dialog.open) dialog.close();
    app.classList.remove('mode-circulation'); shell.inert = true;
    previousInert.forEach((value, sibling) => { sibling.inert = value; });
    previousInert.clear();
    window.libraryPrototype.select('overview');
    document.getElementById('staff-workbench').inert = false;
    document.querySelector('.nav-item[data-view="circulation"]').focus({ preventScroll: true });
  }
  document.getElementById('circulation-back').addEventListener('click', close);
  window.addEventListener('library:navigate', event => { if (event.detail.view === 'circulation') open(); });
  document.querySelectorAll('[data-staff-open]').forEach(button => button.addEventListener('click', () => { tab = button.dataset.staffOpen; window.libraryPrototype.select('circulation'); }));
  document.addEventListener('keydown', event => { if (event.key === 'Escape' && app.classList.contains('mode-circulation') && !dialog.open && !event.defaultPrevented) close(); });
  document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'visible' && app.classList.contains('mode-circulation')) render(); });
  window.addEventListener('storage', event => {
    if (event.key !== storageKey) return;
    try { if (event.newValue) data = JSON.parse(event.newValue); render(); } catch { message('演示数据发生异常，请重新打开页面。', 'error'); }
  });
  if (window.location.hash === '#circulation') window.libraryPrototype.select('circulation');
})();
