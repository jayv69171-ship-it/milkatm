# Smart Milk ATM Management System

A full-stack, software-simulated **Automated Milk ATM Management System** built with a **C++17 REST API backend**, **MySQL 8 relational database**, and a modern **HTML5 / CSS3 / Vanilla JavaScript** frontend featuring three distinct interfaces:

1. **Full-Screen Milk ATM Kiosk** (`/atm/`) — Interactive vending machine interface with live tank telemetry, Customer ID/Mobile login, preset quantities (`0.5L`–`5L`), Demo Cash & UPI payment simulations, animated milk dispensing chamber, and printable/downloadable digital receipts.
2. **Customer Dashboard** (`/customer/`) — Registration with auto-generated `CUST-XXXXX` ID, daily `5.00 L` purchase limit tracker, live milk price & stock viewer, profile management, and transaction history with digital receipts.
3. **Admin Dashboard** (`/admin/`) — Live KPIs, 200L milk tank refill & price controls, stock audit history, customer search & activation/deactivation, transaction filtering, SVG sales analytics charts (daily/weekly/monthly), and operational alerts (Low Stock `<= 20L`, Tank Empty, Invalid Refill Attempts).

---

## Technology Stack

- **Frontend:** HTML5, CSS3, Vanilla JavaScript (zero frameworks)
- **Backend:** C++17 (custom multi-threaded WinSock2 HTTP/1.1 REST & static server, OpenSSL PBKDF2-HMAC-SHA256 & CSPRNG, `nlohmann/json`)
- **Database:** MySQL 8.x (`DECIMAL` precision for quantities & currency, InnoDB transactions, `SELECT ... FOR UPDATE` row locking, prepared statements via `mysql.h` / MariaDB C Client)

---

## Project Structure

```text
milkatm/
├── frontend/
│   ├── index.html                  # Portal Launcher
│   ├── atm/index.html              # Full-Screen Milk ATM Kiosk
│   ├── customer/index.html         # Customer Dashboard SPA
│   ├── admin/index.html            # Admin Dashboard SPA
│   ├── css/                        # shared.css, atm.css, dashboard.css
│   ├── js/                         # api.js, receipt.js, atm.js, customer.js, admin.js
│   └── assets/logo.svg
├── backend/
│   ├── config/db.example.env       # Environment configuration template
│   ├── include/                    # config.hpp, database.hpp, http_server.hpp, security.hpp, json_helpers.hpp
│   ├── models/models.hpp
│   ├── database/database.cpp       # Thread-safe MySQL pool + PreparedStatement + TransactionGuard
│   ├── services/                   # auth_service, milk_service, order_service, report_service
│   ├── controllers/                # auth_controller, atm_controller, customer_controller, admin_controller
│   ├── src/                        # main.cpp, config.cpp, security.cpp, http_server.cpp
│   ├── build.bat / build.ps1
├── database/
│   └── milk_atm.sql                # Schema, constraints, indexes, initial tank & demo admin
├── tests/
│   └── test_business_rules.ps1     # Automated REST integration test suite
├── docs/
│   ├── API_DOCUMENTATION.md
│   └── TESTING_GUIDE.md
└── run_server.bat
```

---

## Setup & Execution Instructions

### 1. Prerequisites (Windows + MSYS2 UCRT64 + MySQL 8.4)
- **MySQL Server 8.4** running on `127.0.0.1:3306`
- **MSYS2 UCRT64** (`C:\msys64\ucrt64\bin\g++.exe`) with:
  - `mingw-w64-ucrt-x86_64-gcc`
  - `mingw-w64-ucrt-x86_64-libmariadbclient`
  - `mingw-w64-ucrt-x86_64-nlohmann-json`
  - `mingw-w64-ucrt-x86_64-openssl`

*(To install missing MSYS2 packages, run in MSYS2 UCRT64 shell: `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libmariadbclient mingw-w64-ucrt-x86_64-nlohmann-json mingw-w64-ucrt-x86_64-openssl`)*

### 2. Initialize MySQL Database
Run `database/milk_atm.sql` in MySQL:
```powershell
& "C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root -p < database\milk_atm.sql
```

### 3. Configure Backend Credentials
Copy `backend/config/db.example.env` to `backend/config/db.env` and set your MySQL password:
```env
DB_HOST=127.0.0.1
DB_PORT=3306
DB_USER=root
DB_PASS=YOUR_MYSQL_PASSWORD
DB_NAME=smart_milk_atm
SERVER_HOST=127.0.0.1
SERVER_PORT=8080
STATIC_DIR=frontend
```

### 4. Compile & Run Backend
```bat
backend\build.bat
run_server.bat
```
Then open in your browser:
- **Portal Home:** `http://127.0.0.1:8080/`
- **Milk ATM Kiosk:** `http://127.0.0.1:8080/atm/`
- **Customer Portal:** `http://127.0.0.1:8080/customer/`
- **Admin Dashboard:** `http://127.0.0.1:8080/admin/`

### 5. Demo Admin Credentials
- **Username:** `admin`
- **Password:** `Admin@123`

### 6. Run Tests
See [docs/TESTING_GUIDE.md](docs/TESTING_GUIDE.md) and run `tests/test_business_rules.ps1` while the server is running.
