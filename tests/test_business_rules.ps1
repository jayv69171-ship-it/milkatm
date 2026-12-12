param(
    [string]$BaseUrl = "http://127.0.0.1:8080",
    [string]$AdminUser = "admin",
    [string]$AdminPass = "Admin@123"
)

$ErrorActionPreference = "Stop"
$passed = 0
$failed = 0

function Invoke-Api {
    param(
        [string]$Method,
        [string]$Path,
        [object]$Body = $null,
        [string]$Token = ""
    )
    $headers = @{}
    if ($Token) { $headers["Authorization"] = "Bearer $Token" }
    $uri = "$BaseUrl$Path"
    $jsonBody = if ($null -ne $Body) { ($Body | ConvertTo-Json -Depth 6) } else { $null }

    try {
        if ($null -ne $jsonBody) {
            $resp = Invoke-RestMethod -Method $Method -Uri $uri -Headers $headers -ContentType "application/json" -Body $jsonBody
        } else {
            $resp = Invoke-RestMethod -Method $Method -Uri $uri -Headers $headers
        }
        return @{ ok = $true; status = 200; body = $resp }
    } catch {
        $statusCode = 0
        $errBody = $null
        if ($_.Exception.Response) {
            $statusCode = [int]$_.Exception.Response.StatusCode
            $reader = New-Object System.IO.StreamReader($_.Exception.Response.GetResponseStream())
            $raw = $reader.ReadToEnd()
            try { $errBody = $raw | ConvertFrom-Json } catch { $errBody = $raw }
        }
        return @{ ok = $false; status = $statusCode; body = $errBody }
    }
}

function Assert-True {
    param([bool]$Cond, [string]$Name)
    if ($Cond) {
        Write-Host "[PASS] $Name" -ForegroundColor Green
        $script:passed++
    } else {
        Write-Host "[FAIL] $Name" -ForegroundColor Red
        $script:failed++
    }
}

Write-Host "=== Smart Milk ATM Automated Business Rules Test Suite ===" -ForegroundColor Cyan

# 0. Health Check
$h = Invoke-Api -Method "GET" -Path "/api/health"
Assert-True ($h.ok -and $h.body.data.database -eq "connected") "Health check & MySQL connectivity"

# 1. Admin Login & Reset tank to known state (150 L, price 60)
$admLogin = Invoke-Api -Method "POST" -Path "/api/auth/admin/login" -Body @{ username = $AdminUser; password = $AdminPass }
Assert-True ($admLogin.ok -and $admLogin.body.data.role -eq "ADMIN") "Admin authentication"
$admToken = $admLogin.body.data.token

# 2. Customer Registration (Test Case 1)
$rndMobile = "98" + (Get-Random -Minimum 10000000 -Maximum 99999999)
$reg = Invoke-Api -Method "POST" -Path "/api/auth/customer/register" -Body @{
    full_name = "Test Customer One"
    mobile_number = $rndMobile
    email = "test1@example.com"
    address = "Hostel Block A"
    password = "Password123"
}
Assert-True ($reg.ok -and $reg.body.data.user.customer_code -match "^CUST-\d+$") "Customer registration generates unique Customer ID ($($reg.body.data.user.customer_code))"
$custCode = $reg.body.data.user.customer_code
$custToken = $reg.body.data.token

# 3. Login using Mobile Number (Test Case 2)
$loginMob = Invoke-Api -Method "POST" -Path "/api/auth/customer/login" -Body @{
    identifier = $rndMobile
    password = "Password123"
}
Assert-True ($loginMob.ok -and $loginMob.body.data.user.customer_code -eq $custCode) "Login using Mobile Number"

# 4. Login using Customer ID (Test Case 3)
$loginId = Invoke-Api -Method "POST" -Path "/api/auth/customer/login" -Body @{
    identifier = $custCode
    password = "Password123"
}
Assert-True ($loginId.ok -and $loginId.body.data.user.mobile_number -eq $rndMobile) "Login using Customer ID"
$custToken = $loginId.body.data.token

# 5. Role-based Authorization: Customer cannot access Admin endpoints (Test Case 15)
$custToAdmin = Invoke-Api -Method "GET" -Path "/api/admin/dashboard" -Token $custToken
Assert-True (-not $custToAdmin.ok -and $custToAdmin.status -eq 403) "Admin endpoints reject Customer token (HTTP 403)"

# Capture initial tank stock
$initStatus = (Invoke-Api -Method "GET" -Path "/api/atm/status").body.data
$stockBefore = [double]$initStatus.current_stock_liters

# 6. Purchase 0.5 Liter (Test Case 4 & 8: Tank stock decreases)
$idemp1 = [guid]::NewGuid().ToString()
$buyHalf = Invoke-Api -Method "POST" -Path "/api/atm/purchase" -Token $custToken -Body @{
    quantity_liters = 0.5
    payment_method = "UPI"
    simulate_outcome = "SUCCESS"
    upi_vpa = "test@demoupi"
    idempotency_key = $idemp1
}
Assert-True ($buyHalf.ok -and $buyHalf.body.data.receipt.payment_status -eq "SUCCESS") "Purchase 0.5 Liter succeeds"
$stockAfterHalf = [double]$buyHalf.body.data.tank.current_stock_liters
Assert-True ([Math]::Abs(($stockBefore - 0.5) - $stockAfterHalf) -lt 0.01) "Tank stock decreased by 0.50 L"

# 7. Idempotency / Duplicate payment protection (Rule 7)
$replay = Invoke-Api -Method "POST" -Path "/api/atm/purchase" -Token $custToken -Body @{
    quantity_liters = 0.5
    payment_method = "UPI"
    simulate_outcome = "SUCCESS"
    upi_vpa = "test@demoupi"
    idempotency_key = $idemp1
}
Assert-True ($replay.ok -and $replay.body.data.idempotent_replay -eq $true -and [Math]::Abs([double]$replay.body.data.tank.current_stock_liters - $stockAfterHalf) -lt 0.01) "Duplicate payment request prevented via idempotency_key"

# 8. Failed payment does NOT decrease stock or daily limit (Test Case 9)
$failPay = Invoke-Api -Method "POST" -Path "/api/atm/purchase" -Token $custToken -Body @{
    quantity_liters = 2.0
    payment_method = "CASH"
    simulate_outcome = "FAILED"
    idempotency_key = ([guid]::NewGuid().ToString())
}
Assert-True ($failPay.ok -and $failPay.body.data.receipt.payment_status -eq "FAILED") "Failed demo payment recorded as FAILED"
$stockAfterFail = [double]$failPay.body.data.tank.current_stock_liters
Assert-True ([Math]::Abs($stockAfterFail - $stockAfterHalf) -lt 0.01) "Failed payment did NOT decrease tank stock"
Assert-True ([Math]::Abs([double]$failPay.body.data.daily_summary.remaining_daily_limit - 4.5) -lt 0.01) "Failed payment did NOT consume daily limit"

# 9. Customer cannot exceed 5 liters per day (Test Case 6)
$overLimit = Invoke-Api -Method "POST" -Path "/api/atm/purchase" -Token $custToken -Body @{
    quantity_liters = 5.0
    payment_method = "UPI"
    simulate_outcome = "SUCCESS"
    idempotency_key = ([guid]::NewGuid().ToString())
}
Assert-True (-not $overLimit.ok -and $overLimit.status -eq 409) "Blocked purchase exceeding 5 L daily limit (0.5 + 5.0 > 5.0)"

# 10. Second customer purchases exact 5 Liters (Test Case 5)
$rndMobile2 = "97" + (Get-Random -Minimum 10000000 -Maximum 99999999)
$reg2 = Invoke-Api -Method "POST" -Path "/api/auth/customer/register" -Body @{
    full_name = "Test Customer Two"
    mobile_number = $rndMobile2
    password = "Password123"
}
$cust2Token = $reg2.body.data.token
$buyFive = Invoke-Api -Method "POST" -Path "/api/atm/purchase" -Token $cust2Token -Body @{
    quantity_liters = 5.0
    payment_method = "CASH"
    simulate_outcome = "SUCCESS"
    cash_tendered = 500
    idempotency_key = ([guid]::NewGuid().ToString())
}
Assert-True ($buyFive.ok -and [double]$buyFive.body.data.daily_summary.remaining_daily_limit -eq 0.0) "Purchase 5 Liters succeeds and leaves 0.00 L daily limit"

# 11. Admin updates milk price & Customer sees updated price (Test Cases 12 & 13)
$updPrice = Invoke-Api -Method "PUT" -Path "/api/admin/milk/price" -Token $admToken -Body @{
    price_per_liter = 65.00
    notes = "Automated test price update"
}
Assert-True ($updPrice.ok -and [double]$updPrice.body.data.price_per_liter -eq 65.00) "Admin updates milk price to 65.00"
$custDash = Invoke-Api -Method "GET" -Path "/api/customer/dashboard" -Token $custToken
Assert-True ($custDash.ok -and [double]$custDash.body.data.current_milk_price -eq 65.00) "Customer sees updated milk price 65.00"

# Restore original price 60.00
Invoke-Api -Method "PUT" -Path "/api/admin/milk/price" -Token $admToken -Body @{ price_per_liter = 60.00; notes = "Restore test price" } | Out-Null

# 12. Tank cannot exceed 200 Liters (Test Case 10)
$badRefill = Invoke-Api -Method "POST" -Path "/api/admin/milk/refill" -Token $admToken -Body @{
    refill_liters = 250.00
    notes = "Oversize refill test"
}
Assert-True (-not $badRefill.ok -and $badRefill.status -eq 400) "Tank refill exceeding 200 L capacity is rejected (HTTP 400)"

# Verify invalid refill alert logged on Admin Dashboard
$admDash = Invoke-Api -Method "GET" -Path "/api/admin/dashboard" -Token $admToken
Assert-True ($admDash.ok -and $admDash.body.data.alerts.invalid_refill_attempts.Count -ge 1) "Invalid refill attempt logged in Admin Alerts"

Write-Host "`n=== Test Summary: $passed Passed, $failed Failed ===" -ForegroundColor Cyan
if ($failed -gt 0) { exit 1 }
