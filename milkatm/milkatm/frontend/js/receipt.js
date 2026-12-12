// Digital Receipt renderer, print, and download utilities
const MilkReceipt = (() => {
  const esc = MilkApi.escapeHtml;

  function renderHtml(r) {
    const statusClass =
      r.payment_status === 'SUCCESS' ? 'badge-success' :
      r.payment_status === 'FAILED' ? 'badge-danger' : 'badge-warning';

    const cashExtra = r.payment_method === 'CASH' && r.cash_tendered !== null && r.cash_tendered !== undefined
      ? `
        <div class="receipt-row"><span>Cash Tendered</span><span class="tabular">${MilkApi.formatCurrency(r.cash_tendered)}</span></div>
        <div class="receipt-row"><span>Change Returned</span><span class="tabular">${MilkApi.formatCurrency(r.change_returned || 0)}</span></div>
      ` : '';

    const upiExtra = r.payment_method === 'UPI' && r.upi_vpa
      ? `<div class="receipt-row"><span>Demo UPI VPA</span><span>${esc(r.upi_vpa)}</span></div>`
      : '';

    return `
      <div class="receipt-sheet printable-receipt" id="digital-receipt-sheet">
        <div class="receipt-brand">
          <h3>${esc(r.application_name || 'Smart Milk ATM Management System')}</h3>
          <p>Automated Fresh Milk Dispensing Receipt</p>
        </div>
        <div class="receipt-rows">
          <div class="receipt-row"><span>Transaction ID</span><span class="tabular">${esc(r.transaction_uid)}</span></div>
          <div class="receipt-row"><span>Date &amp; Time</span><span class="tabular">${esc(r.created_at)}</span></div>
          <div class="receipt-row"><span>Customer ID</span><span class="tabular">${esc(r.customer_code)}</span></div>
          <div class="receipt-row"><span>Customer Name</span><span>${esc(r.customer_name)}</span></div>
          <div class="receipt-row"><span>Milk Type</span><span>${esc(r.milk_name || 'Fresh Pure Cow Milk')}</span></div>
          <div class="receipt-row"><span>Purchased Quantity</span><span class="tabular">${MilkApi.formatLiters(r.quantity_liters)}</span></div>
          <div class="receipt-row"><span>Applied Price / Liter</span><span class="tabular">${MilkApi.formatCurrency(r.price_per_liter)}</span></div>
          <div class="receipt-row"><span>Payment Method</span><span>${esc(r.payment_method)} (DEMO)</span></div>
          <div class="receipt-row"><span>Payment Ref</span><span class="tabular">${esc(r.payment_reference || '-')}</span></div>
          <div class="receipt-row"><span>Payment Status</span><span><span class="badge ${statusClass}">${esc(r.payment_status)}</span></span></div>
          <div class="receipt-row"><span>Dispense Status</span><span>${esc(r.dispense_status || '-')}</span></div>
          ${cashExtra}
          ${upiExtra}
        </div>
        <div class="receipt-total">
          <span>Total Amount</span>
          <span class="tabular">${MilkApi.formatCurrency(r.total_amount)}</span>
        </div>
        <div class="receipt-demo-note">
          EDUCATIONAL DEMO PAYMENT — NO REAL MONEY PROCESSED
        </div>
      </div>
    `;
  }

  function downloadReceipt(r) {
    const htmlDoc = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<title>Receipt ${esc(r.transaction_uid)}</title>
<style>
  body { font-family: 'Segoe UI', Arial, sans-serif; background: #f3f8fd; padding: 32px; color: #0f172a; }
  .box { max-width: 460px; margin: 0 auto; background: #fff; border: 1.5px dashed #93c5fd; border-radius: 12px; padding: 24px; }
  h2 { margin: 0 0 4px; color: #0369a1; text-align: center; font-size: 18px; }
  .sub { text-align: center; color: #64748b; font-size: 12px; margin-bottom: 16px; border-bottom: 1px dashed #cbd5e1; padding-bottom: 12px; }
  .row { display: flex; justify-content: space-between; margin: 7px 0; font-size: 14px; }
  .row span:first-child { color: #475569; }
  .row span:last-child { font-weight: 600; }
  .total { display: flex; justify-content: space-between; border-top: 2px solid #e2e8f0; margin-top: 14px; padding-top: 12px; font-size: 17px; font-weight: 800; color: #0369a1; }
  .note { margin-top: 16px; background: #f0f9ff; border: 1px solid #bae6fd; padding: 8px; border-radius: 8px; text-align: center; font-size: 11px; font-weight: 700; color: #0369a1; }
</style>
</head>
<body>
  <div class="box">
    <h2>${esc(r.application_name || 'Smart Milk ATM Management System')}</h2>
    <div class="sub">Official Digital Transaction Receipt</div>
    <div class="row"><span>Transaction ID</span><span>${esc(r.transaction_uid)}</span></div>
    <div class="row"><span>Date &amp; Time</span><span>${esc(r.created_at)}</span></div>
    <div class="row"><span>Customer ID</span><span>${esc(r.customer_code)}</span></div>
    <div class="row"><span>Customer Name</span><span>${esc(r.customer_name)}</span></div>
    <div class="row"><span>Milk Product</span><span>${esc(r.milk_name || 'Fresh Pure Cow Milk')}</span></div>
    <div class="row"><span>Purchased Quantity</span><span>${Number(r.quantity_liters).toFixed(2)} L</span></div>
    <div class="row"><span>Price Per Liter</span><span>₹${Number(r.price_per_liter).toFixed(2)}</span></div>
    <div class="row"><span>Payment Method</span><span>${esc(r.payment_method)} (DEMO)</span></div>
    <div class="row"><span>Payment Reference</span><span>${esc(r.payment_reference || '-')}</span></div>
    <div class="row"><span>Payment Status</span><span>${esc(r.payment_status)}</span></div>
    <div class="total"><span>Total Amount</span><span>₹${Number(r.total_amount).toFixed(2)}</span></div>
    <div class="note">EDUCATIONAL DEMO PAYMENT — NO REAL MONEY PROCESSED</div>
  </div>
</body>
</html>`;

    const blob = new Blob([htmlDoc], { type: 'text/html;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `${r.transaction_uid}.html`;
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(url);
  }

  function showModal(r) {
    const backdrop = document.createElement('div');
    backdrop.className = 'modal-backdrop';
    backdrop.innerHTML = `
      <div class="modal-card" style="max-width:500px;">
        <div class="modal-header">
          <h3 class="modal-title">Digital Receipt</h3>
          <button type="button" class="btn btn-ghost btn-sm" data-close>&times;</button>
        </div>
        ${renderHtml(r)}
        <div style="display:flex; justify-content:flex-end; gap:10px; margin-top:18px;">
          <button type="button" class="btn btn-secondary" data-download>Download Receipt</button>
          <button type="button" class="btn btn-primary" data-print>Print Receipt</button>
        </div>
      </div>
    `;
    document.body.appendChild(backdrop);
    backdrop.querySelector('[data-close]').onclick = () => backdrop.remove();
    backdrop.querySelector('[data-download]').onclick = () => downloadReceipt(r);
    backdrop.querySelector('[data-print]').onclick = () => window.print();
    backdrop.addEventListener('click', (e) => {
      if (e.target === backdrop) backdrop.remove();
    });
  }

  return { renderHtml, downloadReceipt, showModal };
})();
