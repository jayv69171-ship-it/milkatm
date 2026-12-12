# Smart Milk ATM Management System — REST API Documentation

Base URL: `http://127.0.0.1:8080`
Content-Type: `application/json`
Authentication: `Authorization: Bearer <token>`

All responses follow a uniform JSON envelope:
- Success: `{ "success": true, "data": { ... } }`
- Error: `{ "success": false, "error": { "code": "ERROR_CODE", "message": "Human readable message" } }`

---

## 1. Health & Telemetry

### `GET /api/health`
Returns server and MySQL pool health.

### `GET /api/atm/status`
Public ATM tank telemetry (`current_stock_liters`, `max_capacity_liters`, `price_per_liter`, `low_stock_alert`, `tank_empty_alert`, `is_available`, `server_time`). If a valid Customer Bearer token is provided, also includes `customer` daily limit summary.

---

## 2. Authentication

### `POST /api/auth/customer/register`
Registers a new customer, auto-generates a unique `CUST-XXXXX` Customer ID, hashes password with PBKDF2-HMAC-SHA256, and returns a session token.
- Body: `{ "full_name", "mobile_number", "email?", "address?", "password" }`

### `POST /api/auth/customer/login`
Authenticates a customer using either `mobile_number` or `customer_code` (`CUST-XXXXX`) + `password`.
- Body: `{ "identifier", "password" }`

### `POST /api/auth/admin/login`
Authenticates an administrator.
- Body: `{ "username", "password" }`

### `POST /api/auth/logout`
Invalidates the current Bearer token in MySQL `sessions`.

### `GET /api/auth/me`
Returns the current authenticated principal (`user_id`, `role`, `identifier`, `full_name`).

---

## 3. Milk ATM Endpoints (Customer Role Required)

### `POST /api/atm/preview`
Validates selected quantity (`0.5, 1, 1.5, 2, 3, 5`), checks stock & 5L daily limit, and calculates `total_amount` from the live backend price.
- Body: `{ "quantity_liters": 1.5 }`

### `POST /api/atm/purchase`
Executes an atomic purchase inside a MySQL transaction (`START TRANSACTION` with `SELECT ... FOR UPDATE`).
- Body:
  ```json
  {
    "quantity_liters": 1.5,
    "payment_method": "UPI",
    "simulate_outcome": "SUCCESS",
    "cash_tendered": 0,
    "upi_vpa": "customer@demoupi",
    "idempotency_key": "uuid-v4"
  }
  ```
- Deducts tank stock and updates daily limit **only** when `simulate_outcome` is `SUCCESS`.
- Replaying the same `idempotency_key` returns the original record without charging or deducting twice.

### `POST /api/atm/dispense-complete`
Marks `dispense_status = 'COMPLETED'` after the ATM dispensing animation finishes.
- Body: `{ "transaction_uid": "TXN-..." }`

---

## 4. Customer Portal Endpoints (Customer Role Required)

- `GET /api/customer/dashboard` — Profile, today's purchased liters, remaining daily limit, current milk price, available tank stock, lifetime stats.
- `GET /api/customer/profile` — Customer profile details.
- `PUT /api/customer/profile` — Update `full_name`, `email`, `address`, and optionally change password (`current_password`, `new_password`).
- `GET /api/customer/transactions?date=YYYY-MM-DD&status=ALL|SUCCESS|FAILED|CANCELLED` — Customer's transaction history.
- `GET /api/customer/receipt/:uid` — Digital receipt JSON (strictly scoped to the owning customer).

---

## 5. Admin Dashboard Endpoints (Admin Role Required)

- `GET /api/admin/dashboard` — KPIs (`total_registered_customers`, `milk_sold_today`, `remaining_milk_in_tank`, `total_revenue_today`, `total_transactions`, `current_milk_price`) + `alerts` (`low_stock_alert`, `tank_empty_alert`, `invalid_refill_attempts`).
- `GET /api/admin/milk?limit=50` — Tank state & `stock_history` audit log.
- `POST /api/admin/milk/refill` — `{ "refill_liters", "notes" }`. Enforces `> 0` and `<= 200.00 L`; logs `INVALID_REFILL_ATTEMPT` on violation.
- `PUT /api/admin/milk/price` — `{ "price_per_liter", "notes" }`. Updates price and logs `PRICE_UPDATE`.
- `GET /api/admin/customers?search=&status=ALL|ACTIVE|INACTIVE` — List/search customers.
- `GET /api/admin/customers/:id` — Customer details & purchase history.
- `PATCH /api/admin/customers/:id/status` — `{ "is_active": true|false }`. Deactivating immediately revokes active customer sessions.
- `GET /api/admin/transactions?search=&date=&customer_id=&status=` — Search & filter all transactions.
- `GET /api/admin/transactions/:uid` — Full order, payment, and receipt details.
- `GET /api/admin/reports?period=daily|weekly|monthly` — Daily/weekly/monthly summaries, payment method totals, and time-series chart data.
