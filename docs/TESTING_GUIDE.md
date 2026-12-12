# Testing Guide — Smart Milk ATM Management System

## 1. Automated Business-Rule Integration Test Suite

Ensure MySQL is initialized (`database/milk_atm.sql`) and the C++ backend is running (`run_server.bat`). Then run:

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\test_business_rules.ps1
```

## 2. Manual & Automated Test Cases Checklist

| # | Test Case | Expected Behavior |
|---|-----------|-------------------|
| 1 | Customer registration | Validates 10-digit mobile & password (>=6 chars), hashes password with PBKDF2-SHA256, generates unique `CUST-XXXXX`. |
| 2 | Login using mobile number | Authenticates via `mobile_number + password`. |
| 3 | Login using Customer ID | Authenticates via `CUST-XXXXX + password`. |
| 4 | Purchase 0.5 Liter | Calculates `0.5 * current_price`, succeeds, deducts 0.50 L from tank, reduces daily limit to 4.50 L. |
| 5 | Purchase 5 Liters | Fresh customer purchases 5.00 L; remaining daily limit becomes 0.00 L. |
| 6 | Exceed 5 Liters per calendar day | Blocked with HTTP 409 (`DAILY_LIMIT_EXCEEDED`); button disabled in ATM UI & enforced by C++ backend. |
| 7 | Daily limit reset next day | Next calendar day (`CURDATE()` advances), `SUM(quantity_liters)` for today becomes `0.00 L`, restoring 5.00 L limit. (Can also be verified in SQL by shifting a test row's `purchase_date` to `DATE_SUB(CURDATE(), INTERVAL 1 DAY)`.) |
| 8 | Tank stock decreases after purchase | `milk_inventory.current_stock_liters` drops atomically and `PURCHASE` entry appears in `stock_history`. |
| 9 | Failed / Cancelled payment | Transaction & payment logged as `FAILED`/`CANCELLED`; tank stock and daily limit are **not** deducted. |
| 10 | Tank capacity limit (200 L) | Refill attempting `current_stock + refill > 200.00` is rejected (HTTP 400) and logged as `INVALID_REFILL_ATTEMPT` alert. |
| 11 | Low stock alert (<= 20 L) | When `current_stock_liters <= 20.00`, `low_stock_alert = true` and Admin Dashboard displays Low Stock Alert banner. |
| 12 | Admin updates milk price | Admin updates price via Milk Management; logged in `stock_history` (`PRICE_UPDATE`). |
| 13 | Customer sees updated price | Customer Dashboard & ATM Kiosk immediately display new price; older receipts keep historical `price_per_liter`. |
| 14 | Concurrent stock protection | `SELECT ... FOR UPDATE` locks `milk_inventory` row inside DB transaction so multiple concurrent customers cannot overdraw tank stock. |
| 15 | Role-based authorization | Customer Bearer token calling `/api/admin/*` receives HTTP 403 `FORBIDDEN`. |
