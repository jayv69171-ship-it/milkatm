// Customer Portal SPA: Login, Registration, Dashboard, Transactions, Receipts, Profile
(() => {
  const root = document.getElementById('customer-root');
  const esc = MilkApi.escapeHtml;

  const state = {
    tab: 'overview', // overview | history | profile
    authTab: 'login', // login | register
    dashboard: null,
    transactions: [],
    filterDate: '',
    filterStatus: 'ALL'
  };

  async function init() {
    if (MilkApi.getToken('CUSTOMER')) {
      try {
        await loadDashboard();
        renderApp();
        return;
      } catch {
        MilkApi.clearToken('CUSTOMER');
      }
    }
    renderAuth();
  }

  async function loadDashboard() {
    const [dash, txns] = await Promise.all([
      MilkApi.request('GET', '/api/customer/dashboard', null, 'CUSTOMER'),
      MilkApi.request('GET', `/api/customer/transactions?date=${encodeURIComponent(state.filterDate)}&status=${encodeURIComponent(state.filterStatus)}`, null, 'CUSTOMER')
    ]);
    state.dashboard = dash;
    state.transactions = txns;
  }

  function renderAuth() {
    const isLogin = state.authTab === 'login';
    root.innerHTML = `
      <div class="auth-page">
        <div class="auth-card">
          <div class="auth-brand">
            <img src="/assets/logo.svg" alt="Smart Milk ATM">
            <div>
              <h1>Customer Portal</h1>
              <span>Smart Milk ATM Management System</span>
            </div>
          </div>

          <div class="auth-tabs">
            <button type="button" class="auth-tab ${isLogin ? 'active' : ''}" id="tab-login">Sign In</button>
            <button type="button" class="auth-tab ${!isLogin ? 'active' : ''}" id="tab-reg">Create Account</button>
          </div>

          ${isLogin ? `
            <form id="cust-login-form">
              <div class="form-group">
                <label class="form-label">Mobile Number or Customer ID</label>
                <input class="form-control" id="login-id" required placeholder="9876543210 or CUST-10001">
              </div>
              <div class="form-group">
                <label class="form-label">Password</label>
                <input class="form-control" id="login-pw" type="password" required placeholder="Enter your password">
              </div>
              <button type="submit" class="btn btn-primary btn-lg" style="width:100%;" id="btn-cust-login">Sign In</button>
            </form>
          ` : `
            <form id="cust-reg-form">
              <div class="form-group">
                <label class="form-label">Full Name *</label>
                <input class="form-control" id="reg-name" required placeholder="e.g. Priya Verma">
              </div>
              <div class="form-group">
                <label class="form-label">Mobile Number (10 digits) *</label>
                <input class="form-control" id="reg-mobile" required maxlength="10" placeholder="9876543210">
              </div>
              <div class="form-group">
                <label class="form-label">Email (optional)</label>
                <input class="form-control" id="reg-email" type="email" placeholder="priya@example.com">
              </div>
              <div class="form-group">
                <label class="form-label">Address (optional)</label>
                <input class="form-control" id="reg-addr" placeholder="Apartment / Street / City">
              </div>
              <div class="form-group">
                <label class="form-label">Password (min 6 characters) *</label>
                <input class="form-control" id="reg-pw" type="password" minlength="6" required>
              </div>
              <button type="submit" class="btn btn-primary btn-lg" style="width:100%;" id="btn-cust-reg">Register Account</button>
            </form>
          `}

          <div style="margin-top:18px; padding-top:14px; border-top:1px solid var(--border-subtle); display:flex; justify-content:space-between; font-size:0.84rem;">
            <a href="/" style="color:var(--brand-700); text-decoration:none; font-weight:600;">&larr; Portal Home</a>
            <a href="/atm/" style="color:var(--brand-700); text-decoration:none; font-weight:600;">Open Milk ATM &rarr;</a>
          </div>
        </div>
      </div>
    `;

    document.getElementById('tab-login').onclick = () => { state.authTab = 'login'; renderAuth(); };
    document.getElementById('tab-reg').onclick = () => { state.authTab = 'register'; renderAuth(); };

    if (isLogin) {
      document.getElementById('cust-login-form').onsubmit = async (e) => {
        e.preventDefault();
        const btn = document.getElementById('btn-cust-login');
        btn.disabled = true;
        try {
          const res = await MilkApi.request('POST', '/api/auth/customer/login', {
            identifier: document.getElementById('login-id').value,
            password: document.getElementById('login-pw').value
          });
          MilkApi.setToken('CUSTOMER', res.token);
          await loadDashboard();
          MilkApi.toast(`Welcome back, ${res.user.full_name}`, 'success');
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error', 'Sign In Failed');
          btn.disabled = false;
        }
      };
    } else {
      document.getElementById('cust-reg-form').onsubmit = async (e) => {
        e.preventDefault();
        const btn = document.getElementById('btn-cust-reg');
        btn.disabled = true;
        try {
          const res = await MilkApi.request('POST', '/api/auth/customer/register', {
            full_name: document.getElementById('reg-name').value,
            mobile_number: document.getElementById('reg-mobile').value,
            email: document.getElementById('reg-email').value,
            address: document.getElementById('reg-addr').value,
            password: document.getElementById('reg-pw').value
          });
          MilkApi.setToken('CUSTOMER', res.token);
          await loadDashboard();
          MilkApi.toast(`Registered! Your Customer ID is ${res.user.customer_code}`, 'success', 'Welcome');
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error', 'Registration Failed');
          btn.disabled = false;
        }
      };
    }
  }

  function renderApp() {
    const d = state.dashboard;
    const c = d.customer;

    root.innerHTML = `
      <div class="app-shell">
        <aside class="sidebar">
          <div>
            <div class="sidebar-brand">
              <img src="/assets/logo.svg" alt="Logo">
              <div>
                <strong>Smart Milk ATM</strong>
                <span>Customer Portal</span>
              </div>
            </div>
            <nav class="nav-list">
              <button type="button" class="nav-item ${state.tab === 'overview' ? 'active' : ''}" data-nav="overview">Dashboard Overview</button>
              <button type="button" class="nav-item ${state.tab === 'history' ? 'active' : ''}" data-nav="history">Transaction History</button>
              <button type="button" class="nav-item ${state.tab === 'profile' ? 'active' : ''}" data-nav="profile">Profile Management</button>
              <a href="/atm/" class="nav-item" style="color:var(--brand-600);">Launch Milk ATM &rarr;</a>
            </nav>
          </div>
          <div class="sidebar-footer">
            <div style="padding:6px 10px; font-size:0.82rem;">
              <strong style="display:block;">${esc(c.full_name)}</strong>
              <span style="color:var(--text-muted);" class="tabular">${esc(c.customer_code)} • ${esc(c.mobile_number)}</span>
            </div>
            <button type="button" class="btn btn-secondary btn-sm" id="btn-cust-logout">Logout</button>
            <a href="/" class="btn btn-ghost btn-sm">Portal Home</a>
          </div>
        </aside>

        <main class="main-area">
          ${renderMainContent()}
        </main>
      </div>
    `;

    document.querySelectorAll('[data-nav]').forEach((btn) => {
      btn.onclick = async () => {
        state.tab = btn.dataset.nav;
        await loadDashboard();
        renderApp();
      };
    });

    document.getElementById('btn-cust-logout').onclick = async () => {
      try { await MilkApi.request('POST', '/api/auth/logout', {}, 'CUSTOMER'); } catch {}
      MilkApi.clearToken('CUSTOMER');
      state.dashboard = null;
      renderAuth();
    };

    bindTabEvents();
  }

  function renderMainContent() {
    const d = state.dashboard;
    const c = d.customer;

    if (state.tab === 'overview') {
      const limitPct = Math.min(100, (d.today_purchased_liters / d.daily_limit_liters) * 100);
      const stockPct = Math.min(100, (d.available_stock_liters / d.max_capacity_liters) * 100);
      const recentRows = state.transactions.slice(0, 6).map(renderTxnRow).join('');

      return `
        <div class="page-header">
          <div>
            <h2>Welcome, ${esc(c.full_name)}</h2>
            <p>Customer ID: <strong class="tabular">${esc(c.customer_code)}</strong> • Mobile: <strong class="tabular">${esc(c.mobile_number)}</strong></p>
          </div>
          <a href="/atm/" class="btn btn-primary btn-lg">Buy Milk at ATM</a>
        </div>

        ${d.tank_empty_alert ? `<div class="alert-banner danger">ATM Tank is currently empty. Please check back after administrator refill.</div>` :
          d.low_stock_alert ? `<div class="alert-banner warning">ATM Tank is running low (${MilkApi.formatLiters(d.available_stock_liters)} remaining).</div>` : ''}

        <div class="kpi-grid">
          <div class="kpi-card">
            <div class="kpi-label">Today's Purchased Milk</div>
            <div class="kpi-value tabular">${MilkApi.formatLiters(d.today_purchased_liters)}</div>
            <div class="kpi-sub">Of ${MilkApi.formatLiters(d.daily_limit_liters)} daily limit</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label">Remaining Daily Limit</div>
            <div class="kpi-value tabular" style="color:var(--brand-700);">${MilkApi.formatLiters(d.remaining_daily_limit)}</div>
            <div class="kpi-sub">Resets automatically tomorrow</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label">Current Milk Price</div>
            <div class="kpi-value tabular">${MilkApi.formatCurrency(d.current_milk_price)}</div>
            <div class="kpi-sub">Per Liter (Fresh Pure Cow Milk)</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label">Available Tank Stock</div>
            <div class="kpi-value tabular">${MilkApi.formatLiters(d.available_stock_liters)}</div>
            <div class="kpi-sub">Max capacity ${MilkApi.formatLiters(d.max_capacity_liters)}</div>
          </div>
        </div>

        <div class="grid-2">
          <div class="panel">
            <div class="panel-header"><h3>Daily Purchase Limit Progress</h3><span class="tabular badge badge-info">${limitPct.toFixed(0)}% Used</span></div>
            <div class="tank-bar-outer"><div class="tank-bar-inner" style="width:${limitPct}%"></div></div>
            <p style="margin:8px 0 0; font-size:0.86rem; color:var(--text-secondary);">
              Each customer may purchase up to <strong>5.00 L</strong> per calendar day. Only successful payments count toward this limit.
            </p>
          </div>
          <div class="panel">
            <div class="panel-header"><h3>ATM Tank Level</h3><span class="tabular badge ${d.tank_empty_alert ? 'badge-danger' : d.low_stock_alert ? 'badge-warning' : 'badge-success'}">${stockPct.toFixed(0)}% Full</span></div>
            <div class="tank-bar-outer"><div class="tank-bar-inner ${d.tank_empty_alert ? 'empty' : d.low_stock_alert ? 'low' : ''}" style="width:${stockPct}%"></div></div>
            <p style="margin:8px 0 0; font-size:0.86rem; color:var(--text-secondary);">
              Lifetime purchases: <strong class="tabular">${MilkApi.formatLiters(d.lifetime_liters)}</strong> across <strong class="tabular">${d.total_orders}</strong> orders (${MilkApi.formatCurrency(d.lifetime_spent)}).
            </p>
          </div>
        </div>

        <div class="panel">
          <div class="panel-header">
            <h3>Recent Transactions</h3>
            <button type="button" class="btn btn-secondary btn-sm" id="btn-see-all-txns">View All History</button>
          </div>
          ${renderTxnTable(recentRows)}
        </div>
      `;
    }

    if (state.tab === 'history') {
      const rows = state.transactions.map(renderTxnRow).join('');
      return `
        <div class="page-header">
          <div>
            <h2>Transaction History</h2>
            <p>Inspect your milk purchases, payment references, and download digital receipts.</p>
          </div>
          <a href="/atm/" class="btn btn-primary">Buy Milk</a>
        </div>

        <div class="panel">
          <div class="panel-header">
            <h3>All Orders (${state.transactions.length})</h3>
            <div class="filter-bar">
              <input type="date" class="form-control" id="filter-date" value="${esc(state.filterDate)}">
              <select class="form-control" id="filter-status">
                <option value="ALL" ${state.filterStatus === 'ALL' ? 'selected' : ''}>All Statuses</option>
                <option value="SUCCESS" ${state.filterStatus === 'SUCCESS' ? 'selected' : ''}>SUCCESS</option>
                <option value="FAILED" ${state.filterStatus === 'FAILED' ? 'selected' : ''}>FAILED</option>
                <option value="CANCELLED" ${state.filterStatus === 'CANCELLED' ? 'selected' : ''}>CANCELLED</option>
              </select>
              <button type="button" class="btn btn-secondary btn-sm" id="btn-apply-filter">Apply</button>
              <button type="button" class="btn btn-ghost btn-sm" id="btn-clear-filter">Reset</button>
            </div>
          </div>
          ${renderTxnTable(rows)}
        </div>
      `;
    }

    // Profile tab
    return `
      <div class="page-header">
        <div>
          <h2>Profile Management</h2>
          <p>Update your personal details or change your password.</p>
        </div>
      </div>

      <div class="panel" style="max-width:620px;">
        <form id="profile-form">
          <div class="form-group">
            <label class="form-label">Customer ID (Auto-Generated)</label>
            <input class="form-control tabular" value="${esc(c.customer_code)}" disabled>
          </div>
          <div class="form-group">
            <label class="form-label">Registered Mobile Number</label>
            <input class="form-control tabular" value="${esc(c.mobile_number)}" disabled>
          </div>
          <div class="form-group">
            <label class="form-label">Full Name *</label>
            <input class="form-control" id="prof-name" required value="${esc(c.full_name)}">
          </div>
          <div class="form-group">
            <label class="form-label">Email</label>
            <input class="form-control" id="prof-email" type="email" value="${esc(c.email || '')}">
          </div>
          <div class="form-group">
            <label class="form-label">Address</label>
            <input class="form-control" id="prof-address" value="${esc(c.address || '')}">
          </div>
          <hr style="border:none; border-top:1px solid var(--border-subtle); margin:18px 0;">
          <h4 style="margin:0 0 12px;">Change Password (Optional)</h4>
          <div class="form-group">
            <label class="form-label">Current Password</label>
            <input class="form-control" id="prof-cur-pw" type="password" placeholder="Required only if changing password">
          </div>
          <div class="form-group">
            <label class="form-label">New Password (min 6 characters)</label>
            <input class="form-control" id="prof-new-pw" type="password" placeholder="Leave blank to keep current password">
          </div>
          <button type="submit" class="btn btn-primary" id="btn-save-profile">Save Profile Changes</button>
        </form>
      </div>
    `;
  }

  function renderTxnRow(t) {
    const badgeCls =
      t.payment_status === 'SUCCESS' ? 'badge-success' :
      t.payment_status === 'FAILED' ? 'badge-danger' : 'badge-warning';

    return `
      <tr>
        <td class="tabular"><strong>${esc(t.transaction_uid)}</strong></td>
        <td class="tabular">${esc(t.created_at)}</td>
        <td class="tabular">${MilkApi.formatLiters(t.quantity_liters)}</td>
        <td class="tabular">${MilkApi.formatCurrency(t.price_per_liter)}</td>
        <td class="tabular"><strong>${MilkApi.formatCurrency(t.total_amount)}</strong></td>
        <td>${esc(t.payment_method)} <span style="font-size:0.75rem; color:var(--text-muted);">(${esc(t.payment_reference || '-')})</span></td>
        <td><span class="badge ${badgeCls}">${esc(t.payment_status)}</span></td>
        <td>
          <div style="display:flex; gap:6px;">
            <button type="button" class="btn btn-secondary btn-sm" data-view-receipt="${esc(t.transaction_uid)}">Receipt</button>
            <button type="button" class="btn btn-ghost btn-sm" data-dl-receipt="${esc(t.transaction_uid)}">Download</button>
          </div>
        </td>
      </tr>
    `;
  }

  function renderTxnTable(rowsHtml) {
    if (!rowsHtml) {
      return `<p style="color:var(--text-muted); margin:8px 0;">No transactions found.</p>`;
    }
    return `
      <div class="table-wrap">
        <table class="data-table">
          <thead>
            <tr>
              <th>Transaction ID</th>
              <th>Date &amp; Time</th>
              <th>Quantity</th>
              <th>Price / L</th>
              <th>Total</th>
              <th>Payment</th>
              <th>Status</th>
              <th>Actions</th>
            </tr>
          </thead>
          <tbody>${rowsHtml}</tbody>
        </table>
      </div>
    `;
  }

  function bindTabEvents() {
    const seeAll = document.getElementById('btn-see-all-txns');
    if (seeAll) {
      seeAll.onclick = async () => {
        state.tab = 'history';
        await loadDashboard();
        renderApp();
      };
    }

    const applyFilter = document.getElementById('btn-apply-filter');
    if (applyFilter) {
      applyFilter.onclick = async () => {
        state.filterDate = document.getElementById('filter-date').value;
        state.filterStatus = document.getElementById('filter-status').value;
        await loadDashboard();
        renderApp();
      };
      document.getElementById('btn-clear-filter').onclick = async () => {
        state.filterDate = '';
        state.filterStatus = 'ALL';
        await loadDashboard();
        renderApp();
      };
    }

    document.querySelectorAll('[data-view-receipt]').forEach((btn) => {
      btn.onclick = async () => {
        try {
          const rec = await MilkApi.request('GET', `/api/customer/receipt/${encodeURIComponent(btn.dataset.viewReceipt)}`, null, 'CUSTOMER');
          MilkReceipt.showModal(rec);
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    document.querySelectorAll('[data-dl-receipt]').forEach((btn) => {
      btn.onclick = async () => {
        try {
          const rec = await MilkApi.request('GET', `/api/customer/receipt/${encodeURIComponent(btn.dataset.dlReceipt)}`, null, 'CUSTOMER');
          MilkReceipt.downloadReceipt(rec);
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    const profForm = document.getElementById('profile-form');
    if (profForm) {
      profForm.onsubmit = async (e) => {
        e.preventDefault();
        const btn = document.getElementById('btn-save-profile');
        btn.disabled = true;
        try {
          await MilkApi.request('PUT', '/api/customer/profile', {
            full_name: document.getElementById('prof-name').value,
            email: document.getElementById('prof-email').value,
            address: document.getElementById('prof-address').value,
            current_password: document.getElementById('prof-cur-pw').value,
            new_password: document.getElementById('prof-new-pw').value
          }, 'CUSTOMER');
          await loadDashboard();
          MilkApi.toast('Profile updated successfully.', 'success');
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error');
          btn.disabled = false;
        }
      };
    }
  }

  init();
})();
