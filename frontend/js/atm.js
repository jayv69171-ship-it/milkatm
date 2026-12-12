// Full-Screen Milk ATM Kiosk State Machine
(() => {
  const QUANTITIES = [0.5, 1, 1.5, 2, 3, 5];

  const state = {
    view: 'welcome', // welcome | login | register | select | payment | failed | dispense | receipt
    status: null,
    customer: null,
    selectedQty: null,
    preview: null,
    paymentMethod: 'UPI',
    idempotencyKey: null,
    lastResult: null,
    busy: false
  };

  const stage = document.getElementById('atm-stage');

  function updateClock() {
    const now = new Date();
    document.getElementById('atm-time').textContent = now.toLocaleTimeString([], {
      hour: '2-digit', minute: '2-digit', second: '2-digit'
    });
    document.getElementById('atm-date').textContent = now.toLocaleDateString([], {
      weekday: 'short', year: 'numeric', month: 'short', day: 'numeric'
    });
  }

  async function refreshStatus() {
    try {
      const hasToken = Boolean(MilkApi.getToken('CUSTOMER'));
      const data = await MilkApi.request('GET', '/api/atm/status', null, hasToken ? 'CUSTOMER' : null);
      state.status = data;
      if (data.customer) {
        state.customer = data.customer;
      } else if (!hasToken) {
        state.customer = null;
      }
      renderHardwarePanel();
    } catch (e) {
      document.getElementById('hw-led').className = 'hw-led err';
      document.getElementById('hw-status-label').textContent = 'OFFLINE';
    }
  }

  function renderHardwarePanel() {
    const s = state.status;
    if (!s) return;
    document.getElementById('atm-milk-name').textContent = s.milk_name || 'Fresh Pure Cow Milk';
    const pct = Math.max(0, Math.min(100, (s.current_stock_liters / s.max_capacity_liters) * 100));
    document.getElementById('hw-tank-fill').style.height = `${pct}%`;
    document.getElementById('hw-tank-liters').textContent = `${Number(s.current_stock_liters).toFixed(2)} L`;
    document.getElementById('hw-tank-pct').textContent = `${pct.toFixed(0)}% of ${Number(s.max_capacity_liters).toFixed(0)} L`;
    document.getElementById('hw-price').textContent = MilkApi.formatCurrency(s.price_per_liter);

    const led = document.getElementById('hw-led');
    const lbl = document.getElementById('hw-status-label');
    if (s.tank_empty_alert || !s.is_available) {
      led.className = 'hw-led err';
      lbl.textContent = 'EMPTY';
    } else if (s.low_stock_alert) {
      led.className = 'hw-led warn';
      lbl.textContent = 'LOW STOCK';
    } else {
      led.className = 'hw-led';
      lbl.textContent = 'READY';
    }
  }

  function render() {
    if (state.view === 'welcome') renderWelcome();
    else if (state.view === 'login') renderLogin();
    else if (state.view === 'register') renderRegister();
    else if (state.view === 'select') renderSelect();
    else if (state.view === 'payment') renderPayment();
    else if (state.view === 'failed') renderFailed();
    else if (state.view === 'dispense') renderDispense();
    else if (state.view === 'receipt') renderReceipt();
  }

  function renderWelcome() {
    const s = state.status;
    const availBadge = !s
      ? `<span class="badge badge-neutral">Checking...</span>`
      : s.tank_empty_alert || !s.is_available
        ? `<span class="badge badge-danger">Unavailable (Tank Empty)</span>`
        : s.low_stock_alert
          ? `<span class="badge badge-warning">Available (Low Stock)</span>`
          : `<span class="badge badge-success">Available &amp; Ready</span>`;

    const tankText = s
      ? `${Number(s.current_stock_liters).toFixed(2)} / ${Number(s.max_capacity_liters).toFixed(0)} L`
      : '--';
    const priceText = s ? `${MilkApi.formatCurrency(s.price_per_liter)} / L` : '--';

    const quickResume = state.customer
      ? `<button class="btn btn-success btn-lg" id="btn-continue-cust">Continue as ${MilkApi.escapeHtml(state.customer.full_name)} (${MilkApi.escapeHtml(state.customer.customer_code)})</button>`
      : '';

    stage.innerHTML = `
      <div class="welcome-hero">
        <div class="welcome-pill">24×7 Automated Hygienic Milk Dispenser</div>
        <h1>Welcome to Smart Milk ATM</h1>
        <p>Chilled at 4.0°C and dispensed accurately to the drop. Log in with your Mobile Number or Customer ID to select a quantity and pay via Demo Cash or UPI.</p>

        <div class="welcome-indicators">
          <div class="ind-box">
            <span>Milk Availability</span>
            <div>${availBadge}</div>
          </div>
          <div class="ind-box">
            <span>Tank Status</span>
            <strong class="tabular">${tankText}</strong>
          </div>
          <div class="ind-box">
            <span>Today's Milk Price</span>
            <strong class="tabular" style="color:var(--brand-700);">${priceText}</strong>
          </div>
        </div>

        <div class="welcome-actions">
          ${quickResume}
          <button class="btn btn-primary btn-lg" id="btn-goto-login">${state.customer ? 'Switch Customer Login' : 'Customer Login'}</button>
          <button class="btn btn-secondary btn-lg" id="btn-goto-register">New Customer Registration</button>
        </div>
      </div>
    `;

    if (quickResume) {
      document.getElementById('btn-continue-cust').onclick = async () => {
        await refreshStatus();
        state.selectedQty = null;
        state.preview = null;
        state.view = 'select';
        render();
      };
    }
    document.getElementById('btn-goto-login').onclick = () => {
      state.view = 'login';
      render();
    };
    document.getElementById('btn-goto-register').onclick = () => {
      state.view = 'register';
      render();
    };
  }

  function renderLogin() {
    stage.innerHTML = `
      <div class="atm-auth-card">
        <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:14px;">
          <h2 style="margin:0; font-size:1.3rem;">ATM Customer Login</h2>
          <button type="button" class="btn btn-ghost btn-sm" id="btn-back-welcome">Back</button>
        </div>
        <p style="margin:0 0 18px; color:var(--text-secondary); font-size:0.9rem;">
          Enter your 10-digit Mobile Number or Customer ID (e.g. <code>CUST-10001</code>).
        </p>
        <form id="atm-login-form">
          <div class="form-group">
            <label class="form-label" for="atm-identifier">Mobile Number or Customer ID</label>
            <input class="form-control" id="atm-identifier" type="text" placeholder="9876543210 or CUST-10001" required>
          </div>
          <div class="form-group">
            <label class="form-label" for="atm-password">Password</label>
            <input class="form-control" id="atm-password" type="password" placeholder="Enter your password" required>
          </div>
          <button type="submit" class="btn btn-primary btn-lg" style="width:100%;" id="btn-login-submit">
            Login &amp; Proceed
          </button>
        </form>
      </div>
    `;

    document.getElementById('btn-back-welcome').onclick = () => {
      state.view = 'welcome';
      render();
    };

    document.getElementById('atm-login-form').onsubmit = async (e) => {
      e.preventDefault();
      const btn = document.getElementById('btn-login-submit');
      btn.disabled = true;
      btn.textContent = 'Verifying...';
      try {
        const res = await MilkApi.request('POST', '/api/auth/customer/login', {
          identifier: document.getElementById('atm-identifier').value,
          password: document.getElementById('atm-password').value
        });
        MilkApi.setToken('CUSTOMER', res.token);
        await refreshStatus();
        state.selectedQty = null;
        state.preview = null;
        state.view = 'select';
        MilkApi.toast(`Welcome, ${res.user.full_name}!`, 'success');
        render();
      } catch (err) {
        MilkApi.toast(err.message, 'error', 'Login Failed');
        btn.disabled = false;
        btn.textContent = 'Login & Proceed';
      }
    };
  }

  function renderRegister() {
    stage.innerHTML = `
      <div class="atm-auth-card" style="max-width:500px;">
        <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:12px;">
          <h2 style="margin:0; font-size:1.25rem;">Quick ATM Registration</h2>
          <button type="button" class="btn btn-ghost btn-sm" id="btn-back-welcome">Back</button>
        </div>
        <form id="atm-reg-form">
          <div class="form-group">
            <label class="form-label">Full Name</label>
            <input class="form-control" id="reg-name" required placeholder="e.g. Aarav Sharma">
          </div>
          <div class="form-group">
            <label class="form-label">Mobile Number (10 digits)</label>
            <input class="form-control" id="reg-mobile" required maxlength="10" placeholder="9876543210">
          </div>
          <div class="form-group">
            <label class="form-label">Email (optional)</label>
            <input class="form-control" id="reg-email" type="email" placeholder="aarav@example.com">
          </div>
          <div class="form-group">
            <label class="form-label">Password (min 6 characters)</label>
            <input class="form-control" id="reg-pass" type="password" minlength="6" required>
          </div>
          <button type="submit" class="btn btn-primary btn-lg" style="width:100%;" id="btn-reg-submit">
            Register &amp; Generate Customer ID
          </button>
        </form>
      </div>
    `;

    document.getElementById('btn-back-welcome').onclick = () => {
      state.view = 'welcome';
      render();
    };

    document.getElementById('atm-reg-form').onsubmit = async (e) => {
      e.preventDefault();
      const btn = document.getElementById('btn-reg-submit');
      btn.disabled = true;
      btn.textContent = 'Creating Account...';
      try {
        const res = await MilkApi.request('POST', '/api/auth/customer/register', {
          full_name: document.getElementById('reg-name').value,
          mobile_number: document.getElementById('reg-mobile').value,
          email: document.getElementById('reg-email').value,
          address: '',
          password: document.getElementById('reg-pass').value
        });
        MilkApi.setToken('CUSTOMER', res.token);
        await refreshStatus();
        state.selectedQty = null;
        state.preview = null;
        state.view = 'select';
        MilkApi.toast(`Registered! Your Customer ID is ${res.user.customer_code}`, 'success', 'Account Created');
        render();
      } catch (err) {
        MilkApi.toast(err.message, 'error', 'Registration Failed');
        btn.disabled = false;
        btn.textContent = 'Register & Generate Customer ID';
      }
    };
  }

  function renderSelect() {
    const c = state.customer;
    const s = state.status;
    if (!c || !s) {
      state.view = 'login';
      render();
      return;
    }

    const usedPct = Math.min(100, (c.today_purchased_liters / c.daily_limit_liters) * 100);

    const qtyCards = QUANTITIES.map((q) => {
      const est = q * s.price_per_liter;
      const exceedsStock = q > s.current_stock_liters + 1e-6;
      const exceedsLimit = q > c.remaining_daily_limit + 1e-6;
      const disabled = exceedsStock || exceedsLimit;
      let note = '';
      if (exceedsStock) note = 'Exceeds Tank Stock';
      else if (exceedsLimit) note = 'Exceeds Daily Limit';

      const selClass = state.selectedQty === q ? 'selected' : '';
      return `
        <button type="button" class="qty-btn ${selClass}" data-qty="${q}" ${disabled ? 'disabled' : ''}>
          <span class="qty-liters tabular">${q} ${q === 1 ? 'Liter' : 'Liters'}</span>
          <span class="qty-price tabular">${MilkApi.formatCurrency(est)}</span>
          ${note ? `<span class="qty-note">${note}</span>` : `<span style="font-size:0.73rem; color:var(--text-muted);">Tap to select</span>`}
        </button>
      `;
    }).join('');

    const pv = state.preview;
    const summaryBody = pv
      ? `
        <div class="summary-row"><span>Milk Type</span><strong>${MilkApi.escapeHtml(pv.milk_name)}</strong></div>
        <div class="summary-row"><span>Selected Quantity</span><strong class="tabular">${MilkApi.formatLiters(pv.quantity_liters)}</strong></div>
        <div class="summary-row"><span>Price Per Liter</span><strong class="tabular">${MilkApi.formatCurrency(pv.price_per_liter)}</strong></div>
        <div class="summary-row"><span>Remaining Limit After</span><strong class="tabular">${MilkApi.formatLiters(Math.max(0, pv.remaining_daily_limit - pv.quantity_liters))}</strong></div>
        <div class="summary-total">
          <span>Total Payable</span>
          <span class="tabular">${MilkApi.formatCurrency(pv.total_amount)}</span>
        </div>
        ${pv.allowed
          ? `<button type="button" class="btn btn-primary btn-lg" style="width:100%; margin-top:14px;" id="btn-proceed-pay">Proceed to Payment</button>`
          : `<div class="badge badge-danger" style="margin-top:12px; width:100%; justify-content:center; padding:10px;">${MilkApi.escapeHtml(pv.reason)}</div>`
        }
      `
      : `<p style="color:var(--text-muted); font-size:0.9rem; margin:0;">Select a milk quantity button on the left to calculate the live total and verify tank &amp; daily limit eligibility.</p>`;

    stage.innerHTML = `
      <div>
        <div class="cust-strip">
          <div>
            <strong>${MilkApi.escapeHtml(c.full_name)}</strong>
            <span class="badge badge-info" style="margin-left:6px;">${MilkApi.escapeHtml(c.customer_code)}</span>
          </div>
          <div>
            <div style="font-size:0.82rem; color:var(--text-secondary);">
              Remaining Daily Limit: <strong class="tabular" style="color:var(--brand-700);">${MilkApi.formatLiters(c.remaining_daily_limit)}</strong> / 5.00 L
            </div>
            <div class="limit-bar"><div class="limit-bar-fill" style="width:${usedPct}%"></div></div>
          </div>
          <div style="display:flex; gap:8px;">
            <button type="button" class="btn btn-secondary btn-sm" id="btn-atm-home">Welcome</button>
            <button type="button" class="btn btn-ghost btn-sm" id="btn-atm-logout">Logout</button>
          </div>
        </div>

        <div class="qty-layout">
          <div>
            <h3 style="margin:0 0 12px;">Select Milk Quantity</h3>
            <div class="qty-grid">${qtyCards}</div>
          </div>
          <div class="summary-card">
            <h3>Order Summary</h3>
            ${summaryBody}
          </div>
        </div>
      </div>
    `;

    document.querySelectorAll('.qty-btn').forEach((btn) => {
      btn.onclick = async () => {
        const qty = Number(btn.dataset.qty);
        try {
          const pvData = await MilkApi.request('POST', '/api/atm/preview', { quantity_liters: qty }, 'CUSTOMER');
          state.selectedQty = qty;
          state.preview = pvData;
          renderSelect();
        } catch (err) {
          MilkApi.toast(err.message, 'error');
        }
      };
    });

    const payBtn = document.getElementById('btn-proceed-pay');
    if (payBtn) {
      payBtn.onclick = () => {
        state.idempotencyKey = MilkApi.uuidV4();
        state.view = 'payment';
        render();
      };
    }

    document.getElementById('btn-atm-home').onclick = () => {
      state.view = 'welcome';
      render();
    };
    document.getElementById('btn-atm-logout').onclick = async () => {
      try { await MilkApi.request('POST', '/api/auth/logout', {}, 'CUSTOMER'); } catch {}
      MilkApi.clearToken('CUSTOMER');
      state.customer = null;
      state.selectedQty = null;
      state.preview = null;
      state.view = 'welcome';
      render();
    };
  }

  function renderPayment() {
    const pv = state.preview;
    if (!pv || !pv.allowed) {
      state.view = 'select';
      render();
      return;
    }

    const total = Number(pv.total_amount);

    const methodBody = state.paymentMethod === 'CASH'
      ? `
        <div class="form-group">
          <label class="form-label">Simulated Cash Tendered (₹)</label>
          <input type="number" step="0.01" min="${total.toFixed(2)}" class="form-control tabular" id="cash-tendered" value="${total.toFixed(2)}">
        </div>
        <div style="display:flex; gap:8px; flex-wrap:wrap; margin-bottom:12px;">
          <button type="button" class="btn btn-secondary btn-sm cash-preset" data-val="${total.toFixed(2)}">Exact (${MilkApi.formatCurrency(total)})</button>
          <button type="button" class="btn btn-secondary btn-sm cash-preset" data-val="100">₹100</button>
          <button type="button" class="btn btn-secondary btn-sm cash-preset" data-val="200">₹200</button>
          <button type="button" class="btn btn-secondary btn-sm cash-preset" data-val="500">₹500</button>
        </div>
        <div style="font-size:0.9rem; margin-bottom:16px; color:var(--text-secondary);">
          Estimated Change: <strong class="tabular" id="cash-change">₹0.00</strong>
        </div>
        <div style="display:flex; flex-direction:column; gap:10px;">
          <button type="button" class="btn btn-success btn-lg" id="btn-pay-success">Confirm Demo Cash Payment</button>
          <div style="display:grid; grid-template-columns:1fr 1fr; gap:10px;">
            <button type="button" class="btn btn-danger" id="btn-pay-fail">Simulate Cash Failure</button>
            <button type="button" class="btn btn-secondary" id="btn-pay-cancel">Cancel Order</button>
          </div>
        </div>
      `
      : `
        <div class="upi-qr-box">
          <svg class="qr-graphic" viewBox="0 0 60 60" xmlns="http://www.w3.org/2000/svg">
            <rect width="60" height="60" fill="#fff"/>
            <rect x="4" y="4" width="18" height="18" fill="#0f172a"/><rect x="7" y="7" width="12" height="12" fill="#fff"/><rect x="10" y="10" width="6" height="6" fill="#0f172a"/>
            <rect x="38" y="4" width="18" height="18" fill="#0f172a"/><rect x="41" y="7" width="12" height="12" fill="#fff"/><rect x="44" y="10" width="6" height="6" fill="#0f172a"/>
            <rect x="4" y="38" width="18" height="18" fill="#0f172a"/><rect x="7" y="41" width="12" height="12" fill="#fff"/><rect x="10" y="44" width="6" height="6" fill="#0f172a"/>
            <rect x="26" y="8" width="6" height="6" fill="#0284c7"/><rect x="26" y="20" width="8" height="8" fill="#0f172a"/>
            <rect x="38" y="28" width="14" height="6" fill="#0f172a"/><rect x="28" y="36" width="10" height="10" fill="#0284c7"/>
            <rect x="42" y="42" width="14" height="14" fill="#0f172a"/><rect x="46" y="46" width="6" height="6" fill="#fff"/>
          </svg>
          <div style="font-size:0.86rem;">
            <div style="font-weight:700; color:var(--brand-700);">DEMO UPI QR SCAN</div>
            <div style="color:var(--text-secondary);">Merchant VPA: <code>smartmilkatm@demoupi</code></div>
            <div style="color:var(--text-secondary);">Amount: <strong class="tabular">${MilkApi.formatCurrency(total)}</strong></div>
          </div>
        </div>
        <div class="form-group">
          <label class="form-label">Your Demo UPI ID (optional)</label>
          <input type="text" class="form-control" id="upi-vpa" value="customer@demoupi" placeholder="name@bank">
        </div>
        <div style="display:flex; flex-direction:column; gap:10px;">
          <button type="button" class="btn btn-success btn-lg" id="btn-pay-success">Simulate UPI Payment Success</button>
          <div style="display:grid; grid-template-columns:1fr 1fr; gap:10px;">
            <button type="button" class="btn btn-danger" id="btn-pay-fail">Simulate UPI Failure</button>
            <button type="button" class="btn btn-secondary" id="btn-pay-cancel">Cancel Payment</button>
          </div>
        </div>
      `;

    stage.innerHTML = `
      <div>
        <div class="demo-banner">
          EDUCATIONAL DEMO PAYMENT — NO REAL BANKING SYSTEM OR REAL MONEY INVOLVED
        </div>
        <div class="payment-grid">
          <div class="summary-card">
            <h3>Order Summary</h3>
            <div class="summary-row"><span>Customer</span><strong>${MilkApi.escapeHtml(state.customer.full_name)}</strong></div>
            <div class="summary-row"><span>Customer ID</span><strong class="tabular">${MilkApi.escapeHtml(state.customer.customer_code)}</strong></div>
            <div class="summary-row"><span>Quantity</span><strong class="tabular">${MilkApi.formatLiters(pv.quantity_liters)}</strong></div>
            <div class="summary-row"><span>Rate / Liter</span><strong class="tabular">${MilkApi.formatCurrency(pv.price_per_liter)}</strong></div>
            <div class="summary-total">
              <span>Total Amount</span>
              <span class="tabular">${MilkApi.formatCurrency(total)}</span>
            </div>
            <button type="button" class="btn btn-ghost btn-sm" style="margin-top:14px;" id="btn-back-qty">&larr; Change Quantity</button>
          </div>

          <div class="summary-card">
            <h3>Choose Demo Payment Method</h3>
            <div class="pay-tabs">
              <button type="button" class="pay-tab ${state.paymentMethod === 'UPI' ? 'active' : ''}" data-method="UPI">UPI Simulation</button>
              <button type="button" class="pay-tab ${state.paymentMethod === 'CASH' ? 'active' : ''}" data-method="CASH">Cash Simulation</button>
            </div>
            ${methodBody}
          </div>
        </div>
      </div>
    `;

    document.getElementById('btn-back-qty').onclick = () => {
      state.view = 'select';
      render();
    };
    document.querySelectorAll('.pay-tab').forEach((tab) => {
      tab.onclick = () => {
        state.paymentMethod = tab.dataset.method;
        renderPayment();
      };
    });

    if (state.paymentMethod === 'CASH') {
      const cashInput = document.getElementById('cash-tendered');
      const changeEl = document.getElementById('cash-change');
      const updateChange = () => {
        const val = Number(cashInput.value || 0);
        changeEl.textContent = MilkApi.formatCurrency(Math.max(0, val - total));
      };
      cashInput.oninput = updateChange;
      document.querySelectorAll('.cash-preset').forEach((b) => {
        b.onclick = () => {
          cashInput.value = b.dataset.val;
          updateChange();
        };
      });
    }

    const submitOutcome = async (outcome) => {
      if (state.busy) return;
      state.busy = true;
      try {
        const payload = {
          quantity_liters: pv.quantity_liters,
          payment_method: state.paymentMethod,
          simulate_outcome: outcome,
          cash_tendered: state.paymentMethod === 'CASH' ? Number(document.getElementById('cash-tendered').value || 0) : 0,
          upi_vpa: state.paymentMethod === 'UPI' ? (document.getElementById('upi-vpa').value || '') : '',
          idempotency_key: state.idempotencyKey
        };

        const res = await MilkApi.request('POST', '/api/atm/purchase', payload, 'CUSTOMER');
        state.lastResult = res;
        state.status = res.tank;
        state.customer = res.daily_summary;
        renderHardwarePanel();

        if (res.receipt.payment_status === 'SUCCESS') {
          state.view = 'dispense';
          render();
        } else {
          state.view = 'failed';
          render();
        }
      } catch (err) {
        MilkApi.toast(err.message, 'error', 'Payment Error');
      } finally {
        state.busy = false;
      }
    };

    document.getElementById('btn-pay-success').onclick = () => submitOutcome('SUCCESS');
    document.getElementById('btn-pay-fail').onclick = () => submitOutcome('FAILED');
    document.getElementById('btn-pay-cancel').onclick = () => submitOutcome('CANCELLED');
  }

  function renderFailed() {
    const r = state.lastResult?.receipt;
    stage.innerHTML = `
      <div class="welcome-hero">
        <span class="badge badge-danger" style="font-size:0.9rem; padding:8px 16px; margin-bottom:14px;">
          PAYMENT ${MilkApi.escapeHtml(r?.payment_status || 'FAILED')} (DEMO)
        </span>
        <h2 style="margin:0 0 8px;">Order Was Not Completed</h2>
        <p style="margin-bottom:20px;">
          ${MilkApi.escapeHtml(r?.failure_reason || 'Payment did not succeed.')}<br>
          <strong>Tank stock was NOT deducted and your daily limit remains unchanged.</strong>
        </p>
        <div class="summary-card" style="max-width:420px; margin:0 auto 22px; text-align:left;">
          <div class="summary-row"><span>Transaction ID</span><strong class="tabular">${MilkApi.escapeHtml(r?.transaction_uid || '-')}</strong></div>
          <div class="summary-row"><span>Payment Ref</span><strong class="tabular">${MilkApi.escapeHtml(r?.payment_reference || '-')}</strong></div>
          <div class="summary-row"><span>Tank Stock</span><strong class="tabular">${MilkApi.formatLiters(state.status?.current_stock_liters)}</strong></div>
          <div class="summary-row"><span>Remaining Daily Limit</span><strong class="tabular">${MilkApi.formatLiters(state.customer?.remaining_daily_limit)}</strong></div>
        </div>
        <div class="welcome-actions">
          <button type="button" class="btn btn-primary btn-lg" id="btn-retry-order">Try Again</button>
          <button type="button" class="btn btn-secondary btn-lg" id="btn-exit-welcome">Exit to Welcome</button>
        </div>
      </div>
    `;
    document.getElementById('btn-retry-order').onclick = () => {
      state.idempotencyKey = MilkApi.uuidV4();
      state.view = 'select';
      render();
    };
    document.getElementById('btn-exit-welcome').onclick = () => {
      state.view = 'welcome';
      render();
    };
  }

  function renderDispense() {
    const r = state.lastResult?.receipt;
    if (!r) {
      state.view = 'welcome';
      render();
      return;
    }
    const targetQty = Number(r.quantity_liters);

    stage.innerHTML = `
      <div class="dispense-stage">
        <div class="badge badge-info" style="margin-bottom:10px;">PAYMENT CONFIRMED • ${MilkApi.escapeHtml(r.transaction_uid)}</div>
        <h2 style="margin:0 0 6px;" id="disp-title">Dispensing ${MilkApi.formatLiters(targetQty)} Fresh Milk...</h2>
        <p style="margin:0 0 16px; color:var(--text-secondary);" id="disp-status">Sanitizing &amp; opening automated dispensing valve...</p>

        <div class="chamber">
          <div class="nozzle-head"><div class="nozzle-tip"></div></div>
          <div class="milk-stream pouring" id="milk-stream"></div>
          <div class="virtual-container">
            <div class="container-liquid" id="container-liquid"></div>
            <div class="container-scale">
              <span>100%</span>
              <span>50%</span>
              <span>0%</span>
            </div>
          </div>
        </div>

        <div style="display:flex; justify-content:space-between; font-weight:700; font-size:0.95rem;">
          <span>Dispensed: <span class="tabular" id="disp-liters">0.00 L</span> / ${MilkApi.formatLiters(targetQty)}</span>
          <span class="tabular" id="disp-pct">0%</span>
        </div>
        <div class="dispense-progress-wrap">
          <div class="dispense-progress-bar" id="disp-bar"></div>
        </div>

        <div id="disp-actions" class="hidden" style="margin-top:16px; display:flex; justify-content:center; gap:12px;">
          <button type="button" class="btn btn-primary btn-lg" id="btn-view-receipt">View Digital Receipt</button>
          <button type="button" class="btn btn-secondary btn-lg" id="btn-disp-more">Buy More Milk</button>
        </div>
      </div>
    `;

    const valveEl = document.getElementById('hw-valve');
    valveEl.textContent = 'OPEN';

    const durationMs = 3600;
    const start = performance.now();
    const liquid = document.getElementById('container-liquid');
    const stream = document.getElementById('milk-stream');
    const bar = document.getElementById('disp-bar');
    const litersEl = document.getElementById('disp-liters');
    const pctEl = document.getElementById('disp-pct');
    const statusEl = document.getElementById('disp-status');
    const titleEl = document.getElementById('disp-title');
    const actionsEl = document.getElementById('disp-actions');

    function tick(now) {
      const elapsed = now - start;
      const t = Math.min(1, elapsed / durationMs);
      const pct = Math.round(t * 100);
      const curLiters = targetQty * t;

      liquid.style.height = `${Math.max(2, t * 88)}%`;
      bar.style.width = `${pct}%`;
      pctEl.textContent = `${pct}%`;
      litersEl.textContent = `${curLiters.toFixed(2)} L`;

      if (t < 0.2) {
        statusEl.textContent = 'Sanitizing nozzle & initiating chilled flow...';
      } else if (t < 0.85) {
        statusEl.textContent = 'Pouring fresh chilled pure cow milk into container...';
      } else if (t < 1) {
        statusEl.textContent = 'Precision cut-off & sealing hygienic valve...';
      }

      if (t < 1) {
        requestAnimationFrame(tick);
      } else {
        stream.classList.remove('pouring');
        valveEl.textContent = 'SEALED';
        titleEl.textContent = `Dispensed ${MilkApi.formatLiters(targetQty)} Successfully!`;
        statusEl.textContent = 'Dispensing complete. Please collect your container and digital receipt.';
        statusEl.style.color = 'var(--success-600)';
        statusEl.style.fontWeight = '700';
        actionsEl.classList.remove('hidden');

        MilkApi.request('POST', '/api/atm/dispense-complete', {
          transaction_uid: r.transaction_uid
        }, 'CUSTOMER').then(() => {
          r.dispense_status = 'COMPLETED';
        }).catch(() => {});
      }
    }

    requestAnimationFrame(tick);

    document.getElementById('btn-view-receipt').onclick = () => {
      state.view = 'receipt';
      render();
    };
    document.getElementById('btn-disp-more').onclick = async () => {
      await refreshStatus();
      state.selectedQty = null;
      state.preview = null;
      state.view = 'select';
      render();
    };
  }

  function renderReceipt() {
    const r = state.lastResult?.receipt;
    if (!r) {
      state.view = 'welcome';
      render();
      return;
    }
    stage.innerHTML = `
      <div style="max-width:520px; width:100%; margin:0 auto;">
        ${MilkReceipt.renderHtml(r)}
        <div style="display:flex; flex-wrap:wrap; justify-content:center; gap:10px; margin-top:16px;">
          <button type="button" class="btn btn-secondary" id="btn-dl-rec">Download Receipt</button>
          <button type="button" class="btn btn-primary" id="btn-pr-rec">Print Receipt</button>
          <button type="button" class="btn btn-success" id="btn-buy-again">Buy More</button>
          <button type="button" class="btn btn-ghost" id="btn-finish-exit">Finish &amp; Exit</button>
        </div>
      </div>
    `;

    document.getElementById('btn-dl-rec').onclick = () => MilkReceipt.downloadReceipt(r);
    document.getElementById('btn-pr-rec').onclick = () => window.print();
    document.getElementById('btn-buy-again').onclick = async () => {
      await refreshStatus();
      state.selectedQty = null;
      state.preview = null;
      state.view = 'select';
      render();
    };
    document.getElementById('btn-finish-exit').onclick = () => {
      state.selectedQty = null;
      state.preview = null;
      state.view = 'welcome';
      render();
    };
  }

  // Boot
  updateClock();
  setInterval(updateClock, 1000);
  refreshStatus().then(() => render());
  setInterval(refreshStatus, 10000);
})();
