# Checks that this Windows PC has everything docs/bench/bring_up.md needs.
# Run from the repository folder (Windows PowerShell 5.1 or PowerShell 7):
#   powershell -ExecutionPolicy Bypass -File tools\check_env.ps1
# Optional: -Build also compiles node_a and node_b (first run downloads the
# ESP32 toolchain, several hundred MB).
param([switch]$Build)

$ErrorActionPreference = 'Continue'
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
$script:fails = 0
$script:warns = 0

function Ok($m)   { Write-Host "  [OK]   $m" -ForegroundColor Green }
function Warn($m) { Write-Host "  [WARN] $m" -ForegroundColor Yellow; $script:warns++ }
function Fail($m) { Write-Host "  [FAIL] $m" -ForegroundColor Red; $script:fails++ }
function Section($m) { Write-Host ""; Write-Host "== $m" -ForegroundColor Cyan }

# ---------------------------------------------------------------- PlatformIO
Section "Part 1/2 - PlatformIO (flash Node A / Node B)"
$pio = Join-Path $env:USERPROFILE ".platformio\penv\Scripts\pio.exe"
if (Test-Path $pio) {
    Ok ("pio.exe found: " + (& $pio --version 2>$null))
    $plat = & $pio pkg list -g -p espressif32 2>$null | Out-String
    if ($plat -match 'espressif32 @ 6\.12\.0') { Ok "platform espressif32@6.12.0 installed" }
    else { Warn "espressif32@6.12.0 not installed yet (downloaded automatically on first build/upload, needs internet)" }
} else {
    Fail "pio.exe not found at $pio - install the PlatformIO IDE extension in VS Code (or: pip install platformio)"
}

$secrets = "firmware\include\secrets.h"
if (Test-Path $secrets) {
    $s = Get-Content $secrets -Raw
    if ($s -match 'your-wifi-ssid|your-wifi-password') { Fail "$secrets still has placeholder Wi-Fi values" }
    else { Ok "$secrets has Wi-Fi values filled in" }
    if ($s -match 'MQTT_HOST\s+"([0-9.]+)"') {
        $mqttHost = $Matches[1]
        $myIps = @(Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue | ForEach-Object { $_.IPAddress })
        if ($myIps -contains $mqttHost) { Ok "MQTT_HOST $mqttHost is an IP of this PC" }
        else { Warn ("MQTT_HOST $mqttHost is not an IP of this PC right now (this PC has: " + ($myIps -join ', ') + ")") }
    }
    if ($s -notmatch 'MQTT_PORT\s+1885') { Warn "MQTT_PORT is not 1885" }
} else {
    Fail "$secrets missing - copy firmware\include\secrets.example.h to it and fill it in"
}

# ------------------------------------------------------------ USB / COM ports
Section "USB serial ports (plug the board in before running)"
$ports = @(Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '\(COM\d+\)' })
if ($ports.Count -gt 0) {
    foreach ($p in $ports) { Ok $p.Name }
} else {
    Warn "no COM port seen - plug in the board; Yolo:Bit may need the CH340/CP210x driver, YoloUNO uses native USB (hold BOOT + press RESET if it does not appear)"
}
$bad = @(Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
    Where-Object { $_.ConfigManagerErrorCode -ne 0 -and $_.Name -match 'USB|Serial|CH340|CP210|UART' })
foreach ($b in $bad) { Fail ("device without a working driver: " + $b.Name) }

# --------------------------------------------------------------------- Python
Section "Part 3/4 - Python gateway"
$py = "gateway\.venv\Scripts\python.exe"
if (Test-Path $py) {
    $ver = & $py -c "import sys;print('%d.%d' % sys.version_info[:2])"
    if ([version]$ver -ge [version]'3.12') { Ok "gateway venv Python $ver" } else { Fail "gateway venv Python $ver, need >= 3.12" }
    & $py -c "import paho.mqtt, fastapi, uvicorn, httpx, yaml, dotenv, smart_gateway" 2>$null
    if ($LASTEXITCODE -eq 0) { Ok "gateway dependencies importable" }
    else { Fail "gateway dependencies missing - run: gateway\.venv\Scripts\pip install -e gateway[dev]" }
    Push-Location gateway
    $out = & ..\$py -m pytest -q 2>&1 | Select-Object -Last 1
    Pop-Location
    if ($LASTEXITCODE -eq 0) { Ok "gateway tests: $out" } else { Fail "gateway tests: $out" }
} else {
    Fail "gateway\.venv missing - run: py -3.12 -m venv gateway\.venv ; gateway\.venv\Scripts\pip install -e gateway[dev]"
}

# --------------------------------------------------------------------- Docker
Section "Part 3 - Docker / Mosquitto"
$docker = Get-Command docker -ErrorAction SilentlyContinue
if ($docker) {
    docker info *> $null
    if ($LASTEXITCODE -eq 0) {
        Ok "Docker engine running"
        $mq = docker compose -f infra/docker-compose.yml ps --status running --services 2>$null
        if ($mq -match 'mosquitto') { Ok "mosquitto container running" }
        else { Warn "mosquitto not running - run: docker compose -f infra/docker-compose.yml up -d mosquitto" }
    } else { Fail "docker found but engine not running - start Docker Desktop" }
} else {
    Fail "docker not installed - install Docker Desktop"
}
$listen = Get-NetTCPConnection -LocalPort 1885 -State Listen -ErrorAction SilentlyContinue
if ($listen) { Ok "something is listening on TCP 1885" } else { Warn "nothing listening on TCP 1885 yet (broker not started)" }

# ------------------------------------------------------------------- Firewall
Section "Part 3 - Windows firewall"
foreach ($r in @("Smart Garden MQTT", "Smart Garden gateway UI")) {
    $rule = Get-NetFirewallRule -DisplayName $r -ErrorAction SilentlyContinue
    if ($rule -and $rule.Enabled -eq 'True') { Ok "firewall rule '$r' present" }
    else { Fail "firewall rule '$r' missing - see bring_up.md Part 3 step 1 (PowerShell as Administrator)" }
}
$prof = Get-NetConnectionProfile -ErrorAction SilentlyContinue
foreach ($c in $prof) {
    if ($c.NetworkCategory -eq 'Public') { Warn ("network '" + $c.Name + "' is Public - the rules only allow Private; set it to Private") }
    else { Ok ("network '" + $c.Name + "' is " + $c.NetworkCategory) }
}

# -------------------------------------------------------------------- CoreIOT
Section "Part 4 - CoreIOT"
if (Test-Path "coreiot\.env") { Ok "coreiot\.env exists (contents not checked)" } else { Warn "coreiot\.env missing (needed before provision.py)" }
if (Test-Path "gateway\.env") { Ok "gateway\.env exists (provision.py writes the tokens here)" } else { Warn "gateway\.env not created yet (provision.py creates it)" }
try {
    $r = Invoke-WebRequest -Uri "https://app.coreiot.io" -UseBasicParsing -TimeoutSec 10
    Ok ("app.coreiot.io reachable (HTTP " + $r.StatusCode + ")")
} catch { Fail "cannot reach https://app.coreiot.io - check internet" }

# ---------------------------------------------------------------- Build (opt)
if ($Build -and (Test-Path $pio)) {
    Section "Firmware build"
    New-Item -ItemType Directory -Force -Path "firmware\.pio" | Out-Null
    foreach ($e in @("node_a", "node_b")) {
        & $pio run -e $e -d firmware *> "firmware\.pio\build_$e.log"
        if ($LASTEXITCODE -eq 0) { Ok "$e builds" } else { Fail "$e build failed - see firmware\.pio\build_$e.log" }
    }
}

Write-Host ""
if ($script:fails -eq 0) { Write-Host "Done: 0 failures, $($script:warns) warnings." -ForegroundColor Green }
else { Write-Host "Done: $($script:fails) failures, $($script:warns) warnings." -ForegroundColor Red }
