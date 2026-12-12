// Admin Dashboard SPA: Auth, KPIs, Milk Mgmt, Customers, Transactions, Reports & Charts, Alerts
(() => {
  const root = document.getElementById('admin-root');
  const esc = MilkApi.escapeHtml;

  const state = {
    tab: 'overview', // overview | milk | customers | transactions | reports | alerts
    dashboard: null,
    milkData: null,
    customers: [],
    custSearch: '',
    custStatus: 'ALL',
    transactions: [],
    txnSearch: '',
    txnDate: '',
    txnCustomerId: '',
    txnStatus: 'ALL',
    reportPeriod: 'daily',
    reports: null
  };

  async function init() {
    if (MilkApi.getToken('ADMIN')) {
      try {
        await loadAllForTab();
        renderApp();
        return;
      } catch {
        MilkApi.clearToken('ADMIN');
      }
    }
    renderLogin();
  }

  async function loadAllForTab() {
    state.dashboard = await MilkApi.request('GET', '/api/admin/dashboard', null, 'ADMIN');

    if (state.tab === 'overview') {
      const [txns, reports] = await Promise.all([
        MilkApi.request('GET', '/api/admin/transactions', null, 'ADMIN'),
        MilkApi.request('GET', '/api/admin/reports?period=daily', null, 'ADMIN')
      ]);
      state.transactions = txns;
      state.reports = reports;
    } else if (state.tab === 'milk' || state.tab === 'alerts') {
      state.milkData = await MilkApi.request('GET', '/api/admin/milk?limit=80', null, 'ADMIN');
    } else if (state.tab === 'customers') {
      state.customers = await MilkApi.request(
        'GET',
        `/api/admin/customers?search=${encodeURIComponent(state.custSearch)}&status=${encodeURIComponent(state.custStatus)}`,
        null, 'ADMIN'
      );
    } else if (state.tab === 'transactions') {
      const [txns, custs] = await Promise.all([
        MilkApi.request(
          'GET',
          `/api/admin/transactions?search=${encodeURIComponent(state.txnSearch)}&date=${encodeURIComponent(state.txnDate)}&customer_id=${encodeURIComponent(state.txnCustomerId)}&status=${encodeURIComponent(state.txnStatus)}`,
          null, 'ADMIN'
        ),
        MilkApi.request('GET', '/api/admin/customers', null, 'ADMIN')
      ]);
      state.transactions = txns;
      state.customers = custs;
    } else if (state.tab === 'reports') {
      state.reports = await MilkApi.request(
        'GET',
        `/api/admin/reports?period=${encodeURIComponent(state.reportPeriod)}`,
        null, 'ADMIN'
      );
    }
  }

  function renderLogin() {
    root.innerHTML = `
      <div class="auth-page">
        <div class="auth-card">
          <div class="auth-brand">
            <img src="/assets/logo.svg" alt="Logo">
            <div>
              <h1>Administrator Login</h1>
              <span>Smart Milk ATM Control Center</span>
            </div>
          </div>

          <form id="admin-login-form">
            <div class="form-group">
              <label class="form-label">Admin Username</label>
              <input class="form-control" id="adm-user" required placeholder="admin" value="admin">
            </div>
            <div class="form-group">
              <label class="form-label">Password</label>
              <input class="form-control" id="adm-pass" type="password" required placeholder="Enter admin password">
            </div>
            <button type="submit" class="btn btn-primary btn-lg" style="width:100%;" id="btn-adm-login">
              Sign In to Admin Dashboard
            </button>
          </form>

          <div style="margin-top:16px; padding:10px 12px; background:var(--brand-50); border:1px solid var(--brand-100); border-radius:10px; font-size:0.82rem; color:var(--brand-700);">
            <strong>Demo Admin Credentials:</strong><br>
            Username: <code>admin</code> &nbsp;|&nbsp; Password: <code>Admin@123</code>
          </div>

          <div style="margin-top:16px; display:flex; justify-content:space-between; font-size:0.84rem;">
            <a href="/" style="color:var(--brand-700); text-decoration:none; font-weight:600;">&larr; Portal Home</a>
            <a href="/atm/" style="color:var(--brand-700); text-decoration:none; font-weight:600;">Milk ATM Kiosk &rarr;</a>
          </div>
        </div>
      </div>
    `;

    document.getElementById('admin-login-form').onsubmit = async (e) => {
      e.preventDefault();
      const btn = document.getElementById('btn-adm-login');
      btn.disabled = true;
      try {
        const res = await MilkApi.request('POST', '/api/auth/admin/login', {
          username: document.getElementById('adm-user').value,
          password: document.getElementById('adm-pass').value
        });
        MilkApi.setToken('ADMIN', res.token);
        await loadAllForTab();
        MilkApi.toast(`Signed in as ${res.user.full_name}`, 'success');
        renderApp();
      } catch (err) {
        MilkApi.toast(err.message, 'error', 'Admin Login Failed');
        btn.disabled = false;
      }
    };
  }

  function countActiveAlerts() {
    const a = state.dashboard?.alerts;
    if (!a) return 0;
    let c = 0;
    if (a.tank_empty_alert) c++;
    else if (a.low_stock_alert) c++;
    if (a.invalid_refill_attempts && a.invalid_refill_attempts.length > 0) c++;
    return c;
  }

  function renderApp() {
    const alertCount = countActiveAlerts();

    root.innerHTML = `
      <div class="app-shell">
        <aside class="sidebar">
          <div>
            <div class="sidebar-brand">
              <img src="/assets/logo.svg" alt="Logo">
              <div>
                <strong>Smart Milk ATM</strong>
                <span>Admin Control Panel</span>
              </div>
            </div>
            <nav class="nav-list">
              <button type="button" class="nav-item ${state.tab === 'overview' ? 'active' : ''}" data-nav="overview">Dashboard Overview</button>
              <button type="button" class="nav-item ${state.tab === 'milk' ? 'active' : ''}" data-nav="milk">Milk Management</button>
              <button type="button" class="nav-item ${state.tab === 'customers' ? 'active' : ''}" data-nav="customers">Customers</button>
              <button type="button" class="nav-item ${state.tab === 'transactions' ? 'active' : ''}" data-nav="transactions">Transactions</button>
              <button type="button" class="nav-item ${state.tab === 'reports' ? 'active' : ''}" data-nav="reports">Reports &amp; Analytics</button>
              <button type="button" class="nav-item ${state.tab === 'alerts' ? 'active' : ''}" data-nav="alerts">
                <span>Alerts</span>
                ${alertCount > 0 ? `<span class="badge badge-danger">${alertCount}</span>` : `<span class="badge badge-success">0</span>`}
              </button>
            </nav>
          </div>
          <div class="sidebar-footer">
            <a href="/atm/" class="btn btn-secondary btn-sm">Open Milk ATM Kiosk</a>
            <button type="button" class="btn btn-ghost btn-sm" id="btn-adm-logout">Logout</button>
            <a href="/" class="btn btn-ghost btn-sm">Portal Home</a>
          </div>
        </aside>

        <main class="main-area">
          ${renderTab()}
        </main>
      </div>
    `;

    document.querySelectorAll('[data-nav]').forEach((btn) => {
      btn.onclick = async () => {
        state.tab = btn.dataset.nav;
        await loadAllForTab();
        renderApp();
      };
    });

    document.getElementById('btn-adm-logout').onclick = async () => {
      try { await MilkApi.request('POST', '/api/auth/logout', {}, 'ADMIN'); } catch {}
      MilkApi.clearToken('ADMIN');
      renderLogin();
    };

    bindTabEvents();
  }

  function renderAlertBanners() {
    const a = state.dashboard?.alerts;
    const t = state.dashboard?.tank;
    if (!a || !t) return '';
    let html = '';
    if (a.tank_empty_alert) {
      html += `<div class="alert-banner danger"><span><strong>TANK EMPTY ALERT:</strong> Milk tank is at 0.00 L! Customers cannot purchase milk until refilled.</span><button type="button" class="btn btn-danger btn-sm" data-goto-milk>Refill Now</button></div>`;
    } else if (a.low_stock_alert) {
      html += `<div class="alert-banner warning"><span><strong>LOW STOCK ALERT:</strong> Remaining milk is ${MilkApi.formatLiters(t.current_stock_liters)} (threshold: 20.00 L). Please refill soon.</span><button type="button" class="btn btn-secondary btn-sm" data-goto-milk>Refill Tank</button></div>`;
    }
    return html;
  }

  function renderTab() {
    if (state.tab === 'overview') return renderOverview();
    if (state.tab === 'milk') return renderMilkMgmt();
    if (state.tab === 'customers') return renderCustomers();
    if (state.tab === 'transactions') return renderTransactions();
    if (state.tab === 'reports') return renderReports();
    if (state.tab === 'alerts') return renderAlerts();
    return '';
  }

  function renderOverview() {
    const k = state.dashboard.kpis;
    const t = state.dashboard.tank;
    const pct = Math.min(100, (t.current_stock_liters / t.max_capacity_liters) * 100);
    const barCls = t.tank_empty_alert ? 'empty' : t.low_stock_alert ? 'low' : '';

    const recentRows = state.transactions.slice(0, 8).map((r) => {
      const cls = r.payment_status === 'SUCCESS' ? 'badge-success' : r.payment_status === 'FAILED' ? 'badge-danger' : 'badge-warning';
      return `
        <tr>
          <td class="tabular"><strong>${esc(r.transaction_uid)}</strong></td>
          <td>${esc(r.customer_name)} <span style="color:var(--text-muted); font-size:0.78rem;">(${esc(r.customer_code)})</span></td>
          <td class="tabular">${MilkApi.formatLiters(r.quantity_liters)}</td>
          <td class="tabular"><strong>${MilkApi.formatCurrency(r.total_amount)}</strong></td>
          <td>${esc(r.payment_method)}</td>
          <td><span class="badge ${cls}">${esc(r.payment_status)}</span></td>
          <td class="tabular">${esc(r.created_at)}</td>
        </tr>
      `;
    }).join('');

    return `
      <div class="page-header">
        <div>
          <h2>Admin Overview</h2>
          <p>Real-time telemetry, revenue, tank stock, and operational alerts.</p>
        </div>
        <button type="button" class="btn btn-secondary" id="btn-refresh-dash">Refresh Data</button>
      </div>

      ${renderAlertBanners()}

      <div class="kpi-grid">
        <div class="kpi-card">
          <div class="kpi-label">Total Registered Customers</div>
          <div class="kpi-value tabular">${k.total_registered_customers}</div>
          <div class="kpi-sub">${k.active_customers} active accounts</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Total Milk Sold Today</div>
          <div class="kpi-value tabular">${MilkApi.formatLiters(k.milk_sold_today)}</div>
          <div class="kpi-sub">${k.transactions_today} successful orders today</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Remaining Milk in Tank</div>
          <div class="kpi-value tabular" style="color:${t.tank_empty_alert ? 'var(--danger-600)' : t.low_stock_alert ? 'var(--warning-600)' : 'var(--brand-700)'};">${MilkApi.formatLiters(k.remaining_milk_in_tank)}</div>
          <div class="kpi-sub">Capacity: ${MilkApi.formatLiters(k.tank_capacity)}</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Total Revenue Today</div>
          <div class="kpi-value tabular">${MilkApi.formatCurrency(k.total_revenue_today)}</div>
          <div class="kpi-sub">Successful payments only</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Total Transactions</div>
          <div class="kpi-value tabular">${k.total_transactions}</div>
          <div class="kpi-sub">${k.successful_transactions} successful all-time</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Current Milk Price</div>
          <div class="kpi-value tabular">${MilkApi.formatCurrency(k.current_milk_price)}</div>
          <div class="kpi-sub">Per Liter (Single Milk Type)</div>
        </div>
      </div>

      <div class="grid-2">
        <div class="panel">
          <div class="panel-header">
            <h3>Tank Capacity &amp; Status</h3>
            <span class="tabular badge ${t.tank_empty_alert ? 'badge-danger' : t.low_stock_alert ? 'badge-warning' : 'badge-success'}">${pct.toFixed(1)}% Full</span>
          </div>
          <div class="tank-bar-outer"><div class="tank-bar-inner ${barCls}" style="width:${pct}%"></div></div>
          <p style="margin:8px 0 14px; color:var(--text-secondary); font-size:0.88rem;">
            Available: <strong class="tabular">${MilkApi.formatLiters(t.current_stock_liters)}</strong> / <strong class="tabular">${MilkApi.formatLiters(t.max_capacity_liters)}</strong>
            • Low stock alert triggers at &le; 20.00 L.
          </p>
          <button type="button" class="btn btn-primary btn-sm" data-goto-milk>Manage Milk &amp; Price</button>
        </div>

        <div class="panel">
          <div class="panel-header"><h3>Last 14 Days Sales Trend</h3></div>
          ${renderBarChartSvg(state.reports?.series || [])}
        </div>
      </div>

      <div class="panel">
        <div class="panel-header">
          <h3>Recent Transactions</h3>
          <button type="button" class="btn btn-secondary btn-sm" id="btn-goto-txns">View All Transactions</button>
        </div>
        ${recentRows ? `
          <div class="table-wrap">
            <table class="data-table">
              <thead><tr><th>Txn ID</th><th>Customer</th><th>Qty</th><th>Amount</th><th>Method</th><th>Status</th><th>Time</th></tr></thead>
              <tbody>${recentRows}</tbody>
            </table>
          </div>` : `<p style="color:var(--text-muted);">No transactions recorded yet.</p>`}
      </div>
    `;
  }

  function renderMilkMgmt() {
    const t = state.milkData.tank;
    const hist = state.milkData.history || [];
    const pct = Math.min(100, (t.current_stock_liters / t.max_capacity_liters) * 100);
    const maxAddable = Math.max(0, t.max_capacity_liters - t.current_stock_liters);

    const histRows = hist.map((h) => {
      const cls =
        h.event_type === 'REFILL' || h.event_type === 'INITIAL' ? 'badge-success' :
        h.event_type === 'INVALID_REFILL_ATTEMPT' ? 'badge-danger' :
        h.event_type === 'PRICE_UPDATE' ? 'badge-info' : 'badge-neutral';
      return `
        <tr>
          <td class="tabular">${esc(h.created_at)}</td>
          <td><span class="badge ${cls}">${esc(h.event_type)}</span></td>
          <td class="tabular">${h.quantity_change_liters >= 0 ? '+' : ''}${Number(h.quantity_change_liters).toFixed(2)} L</td>
          <td class="tabular">${MilkApi.formatLiters(h.stock_before_liters)} &rarr; ${MilkApi.formatLiters(h.stock_after_liters)}</td>
          <td class="tabular">${MilkApi.formatCurrency(h.price_per_liter)}</td>
          <td>${esc(h.admin_username || h.transaction_uid || 'System')}</td>
          <td>${esc(h.notes)}</td>
        </tr>
      `;
    }).join('');

    return `
      <div class="page-header">
        <div>
          <h2>Milk Tank &amp; Pricing Management</h2>
          <p>Refill the 200.00 L tank, update milk price per liter, and audit stock history.</p>
        </div>
      </div>

      ${renderAlertBanners()}

      <div class="panel">
        <div class="panel-header">
          <h3>Current Tank Status (${esc(t.milk_name)})</h3>
          <span class="tabular badge badge-info">Max Capacity: ${MilkApi.formatLiters(t.max_capacity_liters)}</span>
        </div>
        <div class="tank-bar-outer"><div class="tank-bar-inner ${t.tank_empty_alert ? 'empty' : t.low_stock_alert ? 'low' : ''}" style="width:${pct}%"></div></div>
        <div style="display:flex; flex-wrap:wrap; gap:24px; font-size:0.92rem; margin-top:8px;">
          <span>Current Stock: <strong class="tabular">${MilkApi.formatLiters(t.current_stock_liters)}</strong></span>
          <span>Space Available: <strong class="tabular">${MilkApi.formatLiters(maxAddable)}</strong></span>
          <span>Current Price: <strong class="tabular">${MilkApi.formatCurrency(t.price_per_liter)} / L</strong></span>
          <span>Low Stock Alert Threshold: <strong class="tabular">${MilkApi.formatLiters(t.low_stock_threshold)}</strong></span>
        </div>
      </div>

      <div class="grid-2">
        <div class="panel">
          <div class="panel-header"><h3>Refill Milk Tank</h3></div>
          <form id="refill-form">
            <div class="form-group">
              <label class="form-label">Refill Quantity in Liters (Max addable: ${maxAddable.toFixed(2)} L)</label>
              <input class="form-control tabular" id="refill-liters" type="number" step="0.01" required placeholder="e.g. 50">
            </div>
            <div class="form-group">
              <label class="form-label">Refill Notes (optional)</label>
              <input class="form-control" id="refill-notes" placeholder="Morning dairy batch delivery">
            </div>
            <button type="submit" class="btn btn-primary">Refill Tank</button>
          </form>
        </div>

        <div class="panel">
          <div class="panel-header"><h3>Update Milk Price</h3></div>
          <form id="price-form">
            <div class="form-group">
              <label class="form-label">New Price Per Liter (₹)</label>
              <input class="form-control tabular" id="new-price" type="number" step="0.01" min="0.01" required value="${Number(t.price_per_liter).toFixed(2)}">
            </div>
            <div class="form-group">
              <label class="form-label">Reason / Notes (optional)</label>
              <input class="form-control" id="price-notes" placeholder="Seasonal rate revision">
            </div>
            <button type="submit" class="btn btn-secondary">Update Price</button>
          </form>
        </div>
      </div>

      <div class="panel">
        <div class="panel-header"><h3>Stock &amp; Price Audit History</h3></div>
        <div class="table-wrap">
          <table class="data-table">
            <thead><tr><th>Timestamp</th><th>Event</th><th>Change</th><th>Stock Level</th><th>Rate/L</th><th>Actor</th><th>Notes</th></tr></thead>
            <tbody>${histRows}</tbody>
          </table>
        </div>
      </div>
    `;
  }

  function renderCustomers() {
    const rows = state.customers.map((c) => `
      <tr>
        <td class="tabular"><strong>${esc(c.customer_code)}</strong></td>
        <td>${esc(c.full_name)}</td>
        <td class="tabular">${esc(c.mobile_number)}</td>
        <td class="tabular">${MilkApi.formatLiters(c.today_purchased_liters)} / 5.00 L</td>
        <td class="tabular">${MilkApi.formatLiters(c.total_liters)}</td>
        <td class="tabular"><strong>${MilkApi.formatCurrency(c.total_spent)}</strong></td>
        <td><span class="badge ${c.is_active ? 'badge-success' : 'badge-danger'}">${c.is_active ? 'ACTIVE' : 'INACTIVE'}</span></td>
        <td>
          <div style="display:flex; gap:6px;">
            <button type="button" class="btn btn-secondary btn-sm" data-cust-detail="${c.id}">Details</button>
            <button type="button" class="btn ${c.is_active ? 'btn-danger' : 'btn-success'} btn-sm" data-toggle-cust="${c.id}" data-next-active="${!c.is_active}">
              ${c.is_active ? 'Deactivate' : 'Activate'}
            </button>
          </div>
        </td>
      </tr>
    `).join('');

    return `
      <div class="page-header">
        <div>
          <h2>Customer Management</h2>
          <p>Search registered customers, inspect purchase history, and manage account status.</p>
        </div>
      </div>

      <div class="panel">
        <div class="panel-header">
          <h3>All Customers (${state.customers.length})</h3>
          <div class="filter-bar">
            <input type="text" class="form-control" id="cust-search" placeholder="Name, mobile, or CUST-ID" value="${esc(state.custSearch)}">
            <select class="form-control" id="cust-status">
              <option value="ALL" ${state.custStatus === 'ALL' ? 'selected' : ''}>All Accounts</option>
              <option value="ACTIVE" ${state.custStatus === 'ACTIVE' ? 'selected' : ''}>Active Only</option>
              <option value="INACTIVE" ${state.custStatus === 'INACTIVE' ? 'selected' : ''}>Inactive Only</option>
            </select>
            <button type="button" class="btn btn-primary btn-sm" id="btn-cust-filter">Search</button>
          </div>
        </div>
        ${rows ? `
          <div class="table-wrap">
            <table class="data-table">
              <thead><tr><th>Customer ID</th><th>Name</th><th>Mobile</th><th>Today Used</th><th>Total Milk</th><th>Total Spent</th><th>Status</th><th>Actions</th></tr></thead>
              <tbody>${rows}</tbody>
            </table>
          </div>` : `<p style="color:var(--text-muted);">No matching customers found.</p>`}
      </div>
    `;
  }

  function renderTransactions() {
    const custOpts = state.customers.map((c) =>
      `<option value="${c.id}" ${String(c.id) === String(state.txnCustomerId) ? 'selected' : ''}>${esc(c.customer_code)} — ${esc(c.full_name)}</option>`
    ).join('');

    const rows = state.transactions.map((t) => {
      const cls = t.payment_status === 'SUCCESS' ? 'badge-success' : t.payment_status === 'FAILED' ? 'badge-danger' : 'badge-warning';
      return `
        <tr>
          <td class="tabular"><strong>${esc(t.transaction_uid)}</strong></td>
          <td>${esc(t.customer_name)}<br><span style="font-size:0.76rem; color:var(--text-muted);" class="tabular">${esc(t.customer_code)} • ${esc(t.mobile_number)}</span></td>
          <td class="tabular">${MilkApi.formatLiters(t.quantity_liters)}</td>
          <td class="tabular">${MilkApi.formatCurrency(t.price_per_liter)}</td>
          <td class="tabular"><strong>${MilkApi.formatCurrency(t.total_amount)}</strong></td>
          <td>${esc(t.payment_method)}<br><span style="font-size:0.75rem; color:var(--text-muted);" class="tabular">${esc(t.payment_reference || '-')}</span></td>
          <td><span class="badge ${cls}">${esc(t.payment_status)}</span></td>
          <td class="tabular">${esc(t.created_at)}</td>
          <td><button type="button" class="btn btn-secondary btn-sm" data-txn-detail="${esc(t.transaction_uid)}">Inspect</button></td>
        </tr>
      `;
    }).join('');

    return `
      <div class="page-header">
        <div>
          <h2>Transaction Management</h2>
          <p>Search and filter all milk dispensing orders, demo payment references, and statuses.</p>
        </div>
      </div>

      <div class="panel">
        <div class="panel-header">
          <h3>Transactions (${state.transactions.length})</h3>
          <div class="filter-bar">
            <input type="text" class="form-control" id="txn-search" placeholder="Txn ID, Customer, Ref..." value="${esc(state.txnSearch)}">
            <input type="date" class="form-control" id="txn-date" value="${esc(state.txnDate)}">
            <select class="form-control" id="txn-cust">
              <option value="">All Customers</option>
              ${custOpts}
            </select>
            <select class="form-control" id="txn-status">
              <option value="ALL" ${state.txnStatus === 'ALL' ? 'selected' : ''}>All Statuses</option>
              <option value="SUCCESS" ${state.txnStatus === 'SUCCESS' ? 'selected' : ''}>SUCCESS</option>
              <option value="FAILED" ${state.txnStatus === 'FAILED' ? 'selected' : ''}>FAILED</option>
              <option value="CANCELLED" ${state.txnStatus === 'CANCELLED' ? 'selected' : ''}>CANCELLED</option>
            </select>
            <button type="button" class="btn btn-primary btn-sm" id="btn-txn-filter">Filter</button>
            <button type="button" class="btn btn-ghost btn-sm" id="btn-txn-reset">Reset</button>
          </div>
        </div>
        ${rows ? `
          <div class="table-wrap">
            <table class="data-table">
              <thead><tr><th>Txn ID</th><th>Customer</th><th>Qty</th><th>Rate/L</th><th>Total</th><th>Payment (DEMO)</th><th>Status</th><th>Timestamp</th><th>Order</th></tr></thead>
              <tbody>${rows}</tbody>
            </table>
          </div>` : `<p style="color:var(--text-muted);">No matching transactions found.</p>`}
      </div>
    `;
  }

  function renderReports() {
    const rep = state.reports;
    const d = rep.daily, w = rep.weekly, m = rep.monthly, all = rep.all_time;

    return `
      <div class="page-header">
        <div>
          <h2>Sales Reports &amp; Analytics</h2>
          <p>Daily, weekly, and monthly milk volume, revenue, and payment statistics.</p>
        </div>
        <div class="filter-bar">
          <select class="form-control" id="report-period">
            <option value="daily" ${state.reportPeriod === 'daily' ? 'selected' : ''}>Daily (Last 14 Days)</option>
            <option value="weekly" ${state.reportPeriod === 'weekly' ? 'selected' : ''}>Weekly (Last 12 Weeks)</option>
            <option value="monthly" ${state.reportPeriod === 'monthly' ? 'selected' : ''}>Monthly (Last 12 Months)</option>
          </select>
        </div>
      </div>

      <div class="kpi-grid">
        <div class="kpi-card">
          <div class="kpi-label">Daily Sales Report (Today)</div>
          <div class="kpi-value tabular">${MilkApi.formatCurrency(d.total_revenue)}</div>
          <div class="kpi-sub tabular">${MilkApi.formatLiters(d.total_liters)} • ${d.success_count} success</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Weekly Sales Report (7 Days)</div>
          <div class="kpi-value tabular">${MilkApi.formatCurrency(w.total_revenue)}</div>
          <div class="kpi-sub tabular">${MilkApi.formatLiters(w.total_liters)} • ${w.success_count} success</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Monthly Sales Report</div>
          <div class="kpi-value tabular">${MilkApi.formatCurrency(m.total_revenue)}</div>
          <div class="kpi-sub tabular">${MilkApi.formatLiters(m.total_liters)} • ${m.success_count} success</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">All-Time Total Milk Sold</div>
          <div class="kpi-value tabular" style="color:var(--brand-700);">${MilkApi.formatLiters(all.total_liters)}</div>
          <div class="kpi-sub tabular">Total Revenue: ${MilkApi.formatCurrency(all.total_revenue)}</div>
        </div>
      </div>

      <div class="grid-2">
        <div class="panel">
          <div class="panel-header"><h3>Revenue &amp; Volume Chart (${esc(rep.period.toUpperCase())})</h3></div>
          ${renderBarChartSvg(rep.series || [])}
        </div>
        <div class="panel">
          <div class="panel-header"><h3>Transaction &amp; Payment Breakdown (All-Time)</h3></div>
          <div style="display:flex; flex-direction:column; gap:12px; font-size:0.92rem;">
            <div class="receipt-row"><span>Total Order Attempts</span><strong class="tabular">${all.total_attempts}</strong></div>
            <div class="receipt-row"><span>Successful Orders</span><strong class="tabular" style="color:var(--success-600);">${all.success_count}</strong></div>
            <div class="receipt-row"><span>Failed Payments (No Stock Deducted)</span><strong class="tabular" style="color:var(--danger-600);">${all.failed_count}</strong></div>
            <div class="receipt-row"><span>Cancelled Orders</span><strong class="tabular" style="color:var(--warning-600);">${all.cancelled_count}</strong></div>
            <hr style="border:none; border-top:1px solid var(--border-subtle);">
            <div class="receipt-row"><span>Demo UPI Revenue</span><strong class="tabular">${MilkApi.formatCurrency(all.upi_revenue)}</strong></div>
            <div class="receipt-row"><span>Demo Cash Revenue</span><strong class="tabular">${MilkApi.formatCurrency(all.cash_revenue)}</strong></div>
          </div>
        </div>
      </div>
    `;
  }

  function renderAlerts() {
    const a = state.dashboard.alerts;
    const t = state.dashboard.tank;
    const invalid = a.invalid_refill_attempts || [];

    return `
      <div class="page-header">
        <div>
          <h2>System Alerts Center</h2>
          <p>Live monitoring for Low Stock (&le; 20 L), Tank Empty, and Invalid Refill Attempts.</p>
        </div>
      </div>

      <div class="kpi-grid">
        <div class="kpi-card">
          <div class="kpi-label">Low Stock Alert (&le; 20.00 L)</div>
          <div class="kpi-value">${a.low_stock_alert ? '<span class="badge badge-warning">ACTIVE</span>' : '<span class="badge badge-success">NORMAL</span>'}</div>
          <div class="kpi-sub tabular">Current stock: ${MilkApi.formatLiters(t.current_stock_liters)}</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Tank Empty Alert (0.00 L)</div>
          <div class="kpi-value">${a.tank_empty_alert ? '<span class="badge badge-danger">EMPTY</span>' : '<span class="badge badge-success">OK</span>'}</div>
          <div class="kpi-sub">Dispensing blocked when tank is empty</div>
        </div>
        <div class="kpi-card">
          <div class="kpi-label">Recent Invalid Refill Alerts</div>
          <div class="kpi-value tabular">${invalid.length}</div>
          <div class="kpi-sub">Attempts exceeding 200.00 L or &le; 0 L</div>
        </div>
      </div>

      <div class="panel">
        <div class="panel-header"><h3>Invalid Refill Attempt Log</h3></div>
        ${invalid.length ? `
          <div class="table-wrap">
            <table class="data-table">
              <thead><tr><th>Timestamp</th><th>Attempted Liters</th><th>Admin</th><th>Details</th></tr></thead>
              <tbody>
                ${invalid.map((x) => `
                  <tr>
                    <td class="tabular">${esc(x.created_at)}</td>
                    <td class="tabular"><span class="badge badge-danger">${Number(x.attempted_liters).toFixed(2)} L</span></td>
                    <td>${esc(x.admin_username || 'admin')}</td>
                    <td>${esc(x.notes)}</td>
                  </tr>
                `).join('')}
              </tbody>
            </table>
          </div>` : `<p style="color:var(--text-muted);">No invalid refill attempts recorded.</p>`}
      </div>
    `;
  }

  function renderBarChartSvg(series) {
    if (!series || series.length === 0) {
      return `<p style="color:var(--text-muted); padding:24px 0;">No completed sales data available for chart yet.</p>`;
    }
    const maxRev = Math.max(100, ...series.map((s) => Number(s.revenue || 0)));
    const w = Math.max(500, series.length * 56);
    const h = 230;
    const padL = 50, padB = 42, padT = 18, padR = 16;
    const plotW = w - padL - padR;
    const plotH = h - padT - padB;
    const step = plotW / series.length;
    const barW = Math.min(34, step * 0.58);

    const bars = series.map((s, idx) => {
      const val = Number(s.revenue || 0);
      const bh = Math.max(4, (val / maxRev) * plotH);
      const x = padL + idx * step + (step - barW) / 2;
      const y = padT + (plotH - bh);
      return `
        <g>
          <rect x="${x.toFixed(1)}" y="${y.toFixed(1)}" width="${barW.toFixed(1)}" height="${bh.toFixed(1)}" rx="5" fill="#0284c7" opacity="0.88">
            <title>${esc(s.label)}: ₹${val.toFixed(2)} (${Number(s.liters).toFixed(2)} L)</title>
          </rect>
          <text x="${(x + barW / 2).toFixed(1)}" y="${(y - 5).toFixed(1)}" text-anchor="middle" font-size="10" fill="#0369a1" font-weight="700">₹${Math.round(val)}</text>
          <text x="${(x + barW / 2).toFixed(1)}" y="${h - 14}" text-anchor="middle" font-size="10" fill="#64748b">${esc(s.label.slice(-5))}</text>
        </g>
      `;
    }).join('');

    return `
      <div class="chart-box">
        <svg class="chart-svg" viewBox="0 0 ${w} ${h}">
          <line x1="${padL}" y1="${padT + plotH}" x2="${w - padR}" y2="${padT + plotH}" stroke="#cbd5e1" stroke-width="1"/>
          <line x1="${padL}" y1="${padT}" x2="${padL}" y2="${padT + plotH}" stroke="#cbd5e1" stroke-width="1"/>
          <text x="${padL - 8}" y="${padT + 8}" text-anchor="end" font-size="10" fill="#64748b">₹${Math.round(maxRev)}</text>
          <text x="${padL - 8}" y="${padT + plotH}" text-anchor="end" font-size="10" fill="#64748b">₹0</text>
          ${bars}
        </svg>
      </div>
    `;
  }

  function bindTabEvents() {
    document.querySelectorAll('[data-goto-milk]').forEach((b) => {
      b.onclick = async () => {
        state.tab = 'milk';
        await loadAllForTab();
        renderApp();
      };
    });

    const refBtn = document.getElementById('btn-refresh-dash');
    if (refBtn) {
      refBtn.onclick = async () => {
        await loadAllForTab();
        MilkApi.toast('Dashboard refreshed', 'info');
        renderApp();
      };
    }

    const gotoTxns = document.getElementById('btn-goto-txns');
    if (gotoTxns) {
      gotoTxns.onclick = async () => {
        state.tab = 'transactions';
        await loadAllForTab();
        renderApp();
      };
    }

    const refillForm = document.getElementById('refill-form');
    if (refillForm) {
      refillForm.onsubmit = async (e) => {
        e.preventDefault();
        const liters = Number(document.getElementById('refill-liters').value);
        const notes = document.getElementById('refill-notes').value;
        const ok = await MilkApi.confirmDialog({
          title: 'Confirm Tank Refill',
          message: `Attempt to refill ${liters.toFixed(2)} L into the milk tank?`,
          confirmText: 'Proceed Refill'
        });
        if (!ok) return;
        try {
          await MilkApi.request('POST', '/api/admin/milk/refill', { refill_liters: liters, notes }, 'ADMIN');
          MilkApi.toast(`Refilled ${liters.toFixed(2)} L successfully.`, 'success');
          await loadAllForTab();
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error', 'Invalid Refill Alert');
          await loadAllForTab();
          renderApp();
        }
      };
    }

    const priceForm = document.getElementById('price-form');
    if (priceForm) {
      priceForm.onsubmit = async (e) => {
        e.preventDefault();
        const price = Number(document.getElementById('new-price').value);
        const notes = document.getElementById('price-notes').value;
        const ok = await MilkApi.confirmDialog({
          title: 'Update Milk Price',
          message: `Set the new milk price to ₹${price.toFixed(2)} per liter for all future orders?`,
          confirmText: 'Update Price'
        });
        if (!ok) return;
        try {
          await MilkApi.request('PUT', '/api/admin/milk/price', { price_per_liter: price, notes }, 'ADMIN');
          MilkApi.toast(`Milk price updated to ₹${price.toFixed(2)}/L.`, 'success');
          await loadAllForTab();
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    }

    const custFilter = document.getElementById('btn-cust-filter');
    if (custFilter) {
      custFilter.onclick = async () => {
        state.custSearch = document.getElementById('cust-search').value;
        state.custStatus = document.getElementById('cust-status').value;
        await loadAllForTab();
        renderApp();
      };
    }

    document.querySelectorAll('[data-toggle-cust]').forEach((btn) => {
      btn.onclick = async () => {
        const id = btn.dataset.toggleCust;
        const nextActive = btn.dataset.nextActive === 'true';
        const ok = await MilkApi.confirmDialog({
          title: nextActive ? 'Activate Customer' : 'Deactivate Customer',
          message: nextActive ? 'Re-enable this customer account?' : 'Deactivate this customer? Their active sessions will be terminated immediately.',
          confirmText: nextActive ? 'Activate' : 'Deactivate',
          danger: !nextActive
        });
        if (!ok) return;
        try {
          await MilkApi.request('PATCH', `/api/admin/customers/${id}/status`, { is_active: nextActive }, 'ADMIN');
          MilkApi.toast(`Customer account ${nextActive ? 'activated' : 'deactivated'}.`, 'success');
          await loadAllForTab();
          renderApp();
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    document.querySelectorAll('[data-cust-detail]').forEach((btn) => {
      btn.onclick = async () => {
        try {
          const detail = await MilkApi.request('GET', `/api/admin/customers/${btn.dataset.custDetail}`, null, 'ADMIN');
          showCustomerDetailModal(detail);
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    const txnFilter = document.getElementById('btn-txn-filter');
    if (txnFilter) {
      txnFilter.onclick = async () => {
        state.txnSearch = document.getElementById('txn-search').value;
        state.txnDate = document.getElementById('txn-date').value;
        state.txnCustomerId = document.getElementById('txn-cust').value;
        state.txnStatus = document.getElementById('txn-status').value;
        await loadAllForTab();
        renderApp();
      };
      document.getElementById('btn-txn-reset').onclick = async () => {
        state.txnSearch = '';
        state.txnDate = '';
        state.txnCustomerId = '';
        state.txnStatus = 'ALL';
        await loadAllForTab();
        renderApp();
      };
    }

    document.querySelectorAll('[data-txn-detail]').forEach((btn) => {
      btn.onclick = async () => {
        try {
          const detail = await MilkApi.request('GET', `/api/admin/transactions/${encodeURIComponent(btn.dataset.txnDetail)}`, null, 'ADMIN');
          MilkReceipt.showModal(detail);
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    const repPeriod = document.getElementById('report-period');
    if (repPeriod) {
      repPeriod.onchange = async () => {
        state.reportPeriod = repPeriod.value;
        await loadAllForTab();
        renderApp();
      };
    }
  }

  function showCustomerDetailModal(detail) {
    const c = detail.customer;
    const txns = detail.transactions || [];
    const backdrop = document.createElement('div');
    backdrop.className = 'modal-backdrop';
    backdrop.innerHTML = `
      <div class="modal-card" style="max-width:680px;">
        <div class="modal-header">
          <h3 class="modal-title">${esc(c.full_name)} (${esc(c.customer_code)})</h3>
          <button type="button" class="btn btn-ghost btn-sm" data-close>&times;</button>
        </div>
        <div style="display:grid; grid-template-columns:1fr 1fr; gap:10px; font-size:0.88rem; margin-bottom:16px;">
          <div><strong>Mobile:</strong> <span class="tabular">${esc(c.mobile_number)}</span></div>
          <div><strong>Email:</strong> ${esc(c.email || '-')}</div>
          <div><strong>Today Used:</strong> <span class="tabular">${MilkApi.formatLiters(c.today_purchased_liters)} / 5.00 L</span></div>
          <div><strong>Total Purchased:</strong> <span class="tabular">${MilkApi.formatLiters(c.total_liters)} (${MilkApi.formatCurrency(c.total_spent)})</span></div>
        </div>
        <h4 style="margin:0 0 8px;">Purchase History (${txns.length})</h4>
        ${txns.length ? `
          <div class="table-wrap" style="max-height:280px; overflow-y:auto;">
            <table class="data-table">
              <thead><tr><th>Txn ID</th><th>Qty</th><th>Total</th><th>Method</th><th>Status</th><th>Date</th></tr></thead>
              <tbody>
                ${txns.map((t) => `
                  <tr>
                    <td class="tabular">${esc(t.transaction_uid)}</td>
                    <td class="tabular">${MilkApi.formatLiters(t.quantity_liters)}</td>
                    <td class="tabular">${MilkApi.formatCurrency(t.total_amount)}</td>
                    <td>${esc(t.payment_method)}</td>
                    <td><span class="badge ${t.payment_status === 'SUCCESS' ? 'badge-success' : 'badge-danger'}">${esc(t.payment_status)}</span></td>
                    <td class="tabular">${esc(t.created_at)}</td>
                  </tr>
                `).join('')}
              </tbody>
            </table>
          </div>` : `<p style="color:var(--text-muted);">No orders yet.</p>`}
      </div>
    `;
    document.body.appendChild(backdrop);
    backdrop.querySelector('[data-close]').onclick = () => backdrop.remove();
    backdrop.addEventListener('click', (e) => { if (e.target === backdrop) backdrop.remove(); });
  }

  init();
})();
