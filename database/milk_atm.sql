-- ============================================================================
-- SMART MILK ATM MANAGEMENT SYSTEM - MySQL 8.x Database Schema & Seed Data
-- ============================================================================
-- Rules enforced at schema & engine level:
--   - Single milk type (milk_inventory locked to id = 1)
--   - Tank max capacity: 200.00 liters
--   - Low stock threshold: 20.00 liters
--   - Daily customer limit: 5.00 liters per calendar day
--   - DECIMAL types for all quantities and monetary amounts
-- ============================================================================

CREATE DATABASE IF NOT EXISTS smart_milk_atm
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE smart_milk_atm;

-- ----------------------------------------------------------------------------
-- 1. Administrators
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS admins (
    admin_id      INT AUTO_INCREMENT PRIMARY KEY,
    username      VARCHAR(50)  NOT NULL,
    full_name     VARCHAR(100) NOT NULL,
    email         VARCHAR(120) NOT NULL,
    password_hash VARCHAR(255) NOT NULL,
    is_active     TINYINT(1)   NOT NULL DEFAULT 1,
    created_at    TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at    TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT uq_admins_username UNIQUE (username),
    CONSTRAINT uq_admins_email    UNIQUE (email)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 2. Customers
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS customers (
    id            INT AUTO_INCREMENT PRIMARY KEY,
    customer_code VARCHAR(20)  NOT NULL,
    full_name     VARCHAR(100) NOT NULL,
    mobile_number VARCHAR(15)  NOT NULL,
    email         VARCHAR(120) NULL,
    address       VARCHAR(255) NULL,
    password_hash VARCHAR(255) NOT NULL,
    is_active     TINYINT(1)   NOT NULL DEFAULT 1,
    created_at    TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at    TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT uq_customers_code   UNIQUE (customer_code),
    CONSTRAINT uq_customers_mobile UNIQUE (mobile_number),
    INDEX idx_customers_active (is_active),
    INDEX idx_customers_name   (full_name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 3. Milk Inventory (Single Tank, Single Milk Type)
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS milk_inventory (
    id                    INT          PRIMARY KEY,
    milk_name             VARCHAR(80)  NOT NULL DEFAULT 'Fresh Pure Cow Milk',
    current_stock_liters  DECIMAL(8,2) NOT NULL DEFAULT 0.00,
    max_capacity_liters   DECIMAL(8,2) NOT NULL DEFAULT 200.00,
    low_stock_threshold   DECIMAL(8,2) NOT NULL DEFAULT 20.00,
    price_per_liter       DECIMAL(8,2) NOT NULL DEFAULT 60.00,
    daily_limit_liters    DECIMAL(8,2) NOT NULL DEFAULT 5.00,
    updated_at            TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT chk_single_tank       CHECK (id = 1),
    CONSTRAINT chk_max_capacity      CHECK (max_capacity_liters = 200.00),
    CONSTRAINT chk_stock_bounds      CHECK (current_stock_liters >= 0.00 AND current_stock_liters <= max_capacity_liters),
    CONSTRAINT chk_price_positive    CHECK (price_per_liter > 0.00),
    CONSTRAINT chk_daily_limit       CHECK (daily_limit_liters = 5.00)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 4. Transactions
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS transactions (
    id               BIGINT AUTO_INCREMENT PRIMARY KEY,
    transaction_uid  VARCHAR(32)  NOT NULL,
    customer_id      INT          NOT NULL,
    quantity_liters  DECIMAL(6,2) NOT NULL,
    price_per_liter  DECIMAL(8,2) NOT NULL,
    total_amount     DECIMAL(10,2) NOT NULL,
    payment_method   ENUM('CASH', 'UPI') NOT NULL,
    payment_status   ENUM('PENDING', 'SUCCESS', 'FAILED', 'CANCELLED') NOT NULL DEFAULT 'PENDING',
    dispense_status  ENUM('NOT_STARTED', 'DISPENSING', 'COMPLETED', 'ABORTED') NOT NULL DEFAULT 'NOT_STARTED',
    idempotency_key  VARCHAR(64)  NOT NULL,
    purchase_date    DATE         NOT NULL,
    created_at       TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at       TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT uq_transactions_uid   UNIQUE (transaction_uid),
    CONSTRAINT uq_transactions_idemp UNIQUE (idempotency_key),
    CONSTRAINT fk_transactions_customer FOREIGN KEY (customer_id) REFERENCES customers(id) ON UPDATE CASCADE ON DELETE RESTRICT,
    CONSTRAINT chk_txn_qty_positive    CHECK (quantity_liters > 0.00 AND quantity_liters <= 5.00),
    CONSTRAINT chk_txn_price_positive  CHECK (price_per_liter > 0.00),
    CONSTRAINT chk_txn_amount_positive CHECK (total_amount > 0.00),
    INDEX idx_txn_customer_date_status (customer_id, purchase_date, payment_status),
    INDEX idx_txn_created_at           (created_at),
    INDEX idx_txn_purchase_date        (purchase_date),
    INDEX idx_txn_payment_status       (payment_status)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 5. Payments (1-to-1 with Transactions, Simulated Demo Payments)
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS payments (
    id                BIGINT AUTO_INCREMENT PRIMARY KEY,
    transaction_id    BIGINT       NOT NULL,
    payment_reference VARCHAR(64)  NOT NULL,
    payment_method    ENUM('CASH', 'UPI') NOT NULL,
    amount            DECIMAL(10,2) NOT NULL,
    cash_tendered     DECIMAL(10,2) NULL,
    change_returned   DECIMAL(10,2) NULL,
    upi_vpa           VARCHAR(100) NULL,
    status            ENUM('PENDING', 'SUCCESS', 'FAILED', 'CANCELLED') NOT NULL,
    is_demo           TINYINT(1)   NOT NULL DEFAULT 1,
    failure_reason    VARCHAR(255) NULL,
    paid_at           TIMESTAMP    NULL,
    created_at        TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    CONSTRAINT uq_payments_txn_id    UNIQUE (transaction_id),
    CONSTRAINT uq_payments_reference UNIQUE (payment_reference),
    CONSTRAINT fk_payments_transaction FOREIGN KEY (transaction_id) REFERENCES transactions(id) ON UPDATE CASCADE ON DELETE CASCADE,
    INDEX idx_payments_status (status),
    INDEX idx_payments_method (payment_method)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 6. Stock History (Audit log of refills, purchases, price updates, alerts)
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS stock_history (
    id                      BIGINT AUTO_INCREMENT PRIMARY KEY,
    event_type              ENUM('INITIAL', 'REFILL', 'PURCHASE', 'PRICE_UPDATE', 'INVALID_REFILL_ATTEMPT') NOT NULL,
    quantity_change_liters  DECIMAL(8,2) NOT NULL DEFAULT 0.00,
    stock_before_liters     DECIMAL(8,2) NOT NULL,
    stock_after_liters      DECIMAL(8,2) NOT NULL,
    price_per_liter         DECIMAL(8,2) NOT NULL,
    admin_id                INT          NULL,
    transaction_id          BIGINT       NULL,
    notes                   VARCHAR(255) NOT NULL,
    created_at              TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    CONSTRAINT fk_stock_admin       FOREIGN KEY (admin_id)       REFERENCES admins(admin_id)    ON UPDATE CASCADE ON DELETE SET NULL,
    CONSTRAINT fk_stock_transaction FOREIGN KEY (transaction_id) REFERENCES transactions(id)    ON UPDATE CASCADE ON DELETE SET NULL,
    INDEX idx_stock_event_created (event_type, created_at),
    INDEX idx_stock_created_at    (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- 7. Sessions (Persistent Role-Based Auth Tokens)
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS sessions (
    token_hash CHAR(64) PRIMARY KEY,
    user_role  ENUM('ADMIN', 'CUSTOMER') NOT NULL,
    user_id    INT       NOT NULL,
    expires_at DATETIME  NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_sessions_user    (user_role, user_id),
    INDEX idx_sessions_expires (expires_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ============================================================================
-- INITIAL SEED DATA
-- ============================================================================

-- Initial Tank Inventory (150.00 L out of 200.00 L, INR 60.00 / Liter)
INSERT IGNORE INTO milk_inventory (
    id, milk_name, current_stock_liters, max_capacity_liters,
    low_stock_threshold, price_per_liter, daily_limit_liters
) VALUES (
    1, 'Fresh Pure Cow Milk', 150.00, 200.00, 20.00, 60.00, 5.00
);

-- Demo Admin Account (username: admin, password: Admin@123)
INSERT IGNORE INTO admins (admin_id, username, full_name, email, password_hash, is_active)
VALUES (
    1,
    'admin',
    'System Administrator',
    'admin@smartmilkatm.local',
    'pbkdf2_sha256$100000$fa72748d8b01aadade4e702e232e0bfa$cfc430d38ab74e143830311281f18c8a6237d17ec47acf3fadf9451e9ebcc461',
    1
);

-- Initial Stock History Entry (only if stock_history is empty)
INSERT INTO stock_history (
    event_type, quantity_change_liters, stock_before_liters, stock_after_liters,
    price_per_liter, admin_id, notes
)
SELECT 'INITIAL', 150.00, 0.00, 150.00, 60.00, 1, 'Initial tank setup (150.00 L at 60.00/L)'
WHERE NOT EXISTS (SELECT 1 FROM stock_history);
