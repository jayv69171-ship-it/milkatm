// Shared REST API client, auth token storage, toasts, and confirmation dialog
const MilkApi = (() => {
  const STORAGE_KEYS = {
    CUSTOMER: 'milkatm_customer_token',
    ADMIN: 'milkatm_admin_token'
  };

  function getToken(role = 'CUSTOMER') {
    return localStorage.getItem(STORAGE_KEYS[role]) || '';
  }

  function setToken(role, token) {
    if (token) localStorage.setItem(STORAGE_KEYS[role], token);
    else localStorage.removeItem(STORAGE_KEYS[role]);
  }

  function clearToken(role) {
    localStorage.removeItem(STORAGE_KEYS[role]);
  }

  async function request(method, path, body = null, role = null) {
    const headers = {};
    if (body !== null) {
      headers['Content-Type'] = 'application/json';
    }
    if (role) {
      const token = getToken(role);
      if (token) headers['Authorization'] = `Bearer ${token}`;
    }

    const res = await fetch(path, {
      method,
      headers,
      body: body !== null ? JSON.stringify(body) : undefined
    });

    let payload = null;
    try {
      payload = await res.json();
    } catch {
      throw new Error(`Unexpected server response (${res.status})`);
    }

    if (!res.ok || !payload.success) {
      const errMsg = payload?.error?.message || `Request failed (${res.status})`;
      const err = new Error(errMsg);
      err.status = res.status;
      err.code = payload?.error?.code || 'ERROR';
      throw err;
    }
    return payload.data;
  }

  function ensureToastContainer() {
    let el = document.getElementById('toast-container');
    if (!el) {
      el = document.createElement('div');
      el.id = 'toast-container';
      el.className = 'toast-container';
      document.body.appendChild(el);
    }
    return el;
  }

  function toast(message, type = 'info', title = '') {
    const container = ensureToastContainer();
    const item = document.createElement('div');
    item.className = `toast toast-${type}`;
    const defaultTitle =
      type === 'success' ? 'Success' :
      type === 'error' ? 'Error' :
      type === 'warning' ? 'Alert' : 'Notice';

    item.innerHTML = `
      <div>
        <div class="toast-title">${escapeHtml(title || defaultTitle)}</div>
        <div class="toast-msg">${escapeHtml(message)}</div>
      </div>
      <button class="toast-close" aria-label="Close">&times;</button>
    `;
    item.querySelector('.toast-close').onclick = () => item.remove();
    container.appendChild(item);
    setTimeout(() => item.remove(), 4800);
  }

  function confirmDialog({ title = 'Confirm Action', message = 'Are you sure?', confirmText = 'Confirm', danger = false }) {
    return new Promise((resolve) => {
      const backdrop = document.createElement('div');
      backdrop.className = 'modal-backdrop';
      backdrop.innerHTML = `
        <div class="modal-card" style="max-width:420px;">
          <div class="modal-header">
            <h3 class="modal-title">${escapeHtml(title)}</h3>
          </div>
          <p style="margin:0 0 20px; color:var(--text-secondary); line-height:1.5;">${escapeHtml(message)}</p>
          <div style="display:flex; justify-content:flex-end; gap:10px;">
            <button type="button" class="btn btn-secondary" data-action="cancel">Cancel</button>
            <button type="button" class="btn ${danger ? 'btn-danger' : 'btn-primary'}" data-action="confirm">${escapeHtml(confirmText)}</button>
          </div>
        </div>
      `;
      document.body.appendChild(backdrop);
      const cleanup = (val) => {
        backdrop.remove();
        resolve(val);
      };
      backdrop.querySelector('[data-action="cancel"]').onclick = () => cleanup(false);
      backdrop.querySelector('[data-action="confirm"]').onclick = () => cleanup(true);
      backdrop.addEventListener('click', (e) => {
        if (e.target === backdrop) cleanup(false);
      });
    });
  }

  function escapeHtml(str) {
    return String(str ?? '')
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function formatCurrency(val) {
    return '₹' + Number(val || 0).toFixed(2);
  }

  function formatLiters(val) {
    return Number(val || 0).toFixed(2) + ' L';
  }

  function uuidV4() {
    if (crypto && crypto.randomUUID) return crypto.randomUUID();
    return 'xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx'.replace(/[xy]/g, (c) => {
      const r = (Math.random() * 16) | 0;
      const v = c === 'x' ? r : (r & 0x3) | 0x8;
      return v.toString(16);
    });
  }

  return {
    getToken,
    setToken,
    clearToken,
    request,
    toast,
    confirmDialog,
    escapeHtml,
    formatCurrency,
    formatLiters,
    uuidV4
  };
})();
