param(
  [string]$Port = "",         # optional manual override, e.g. -Port COM5
  [int]$Baud = 115200,
  [int]$AdvanceSec = 2        # RTC is set this many seconds AHEAD of Windows
)

# Load System.IO.Ports assembly
try {
  Add-Type -AssemblyName System.IO.Ports -ErrorAction SilentlyContinue
} catch {
  [void][System.Reflection.Assembly]::LoadWithPartialName("System.IO.Ports")
}

# Returns USB-serial COM ports (FTDI/CH340/CP210x/Prolific/Arduino first)
function Get-UsbSerialPorts {
  $found = @()
  try {
    $devs = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match '\(COM\d+\)' }
    foreach ($d in $devs) {
      if ($d.Name -match '\((COM\d+)\)') { $com = $Matches[1] } else { continue }
      $id = "$($d.DeviceID)"
      # USB devices only
      if ($id -match 'VID_[0-9A-F]{4}') {
        $score = 1
        if ($id -match 'VID_(0403|1A86|10C4|067B|2341|2A03)') { $score = 0 }
        $found += [pscustomobject]@{ Port = $com; Name = $d.Name; Score = $score }
      }
    }
  } catch { }
  $found | Sort-Object Score, Port
}

# Open a port and check if the sketch responds to '?'
function Open-ClockPort([string]$portName, [int]$baudRate, [int]$waitSec = 3) {
  try {
    $sp = New-Object System.IO.Ports.SerialPort $portName, $baudRate, 'None', 8, 'One'
    $sp.ReadTimeout = 400
    $sp.WriteTimeout = 400
    $sp.DtrEnable = $true
    $sp.RtsEnable = $true
    $sp.Open()

    # Allow Arduino bootloader to complete if auto-reset occurred
    Start-Sleep -Milliseconds 1800

    $sp.DiscardInBuffer()
    $sp.Write("?`n")

    $deadline = (Get-Date).AddSeconds($waitSec)
    while ((Get-Date) -lt $deadline) {
      try {
        $line = $sp.ReadLine().Trim()
        if ($line -match "READY") {
          return $sp
        }
      } catch [System.TimeoutException] { }
    }

    $sp.Close()
  } catch {
    if ($sp -and $sp.IsOpen) { $sp.Close() }
  }
  return $null
}

# ---------- Find and Open Port ----------
$sp = $null

if ($Port -ne "") {
  Write-Host "Connecting to specified port: $Port"
  $sp = Open-ClockPort $Port $Baud 4
} else {
  Write-Host "Scanning for USB serial ports..."
  $cands = Get-UsbSerialPorts
  if ($cands.Count -eq 0) {
    Write-Error "No USB COM ports detected. Connect Arduino or use -Port COMx."
    exit 1
  }

  foreach ($c in $cands) { Write-Host "  Found: $($c.Name) [$($c.Port)]" }
  Write-Host "Probing for RTC sketch..."

  foreach ($c in $cands) {
    Write-Host "Probing $($c.Port)..."
    $sp = Open-ClockPort $c.Port $Baud 3
    if ($sp) {
      $Port = $c.Port
      break
    }
  }
}

if (-not $sp) {
  Write-Error "No port answered 'READY'. Make sure the sketch is uploaded, baud is 115200, and Arduino IDE Serial Monitor is closed."
  exit 1
}
Write-Host "Connected to clock on $Port" -ForegroundColor Green

# ---------- Set the RTC Time ----------

# Calculate next whole second boundary, at least 1.5 s ahead to allow time to ARM
$now      = Get-Date
$boundary = $now.AddMilliseconds(1000 - $now.Millisecond).AddSeconds(2)
$target   = $boundary.AddSeconds($AdvanceSec)

$sp.DiscardInBuffer()
$cmd = "T" + $target.ToString("yyyy-MM-dd HH:mm:ss") + "`n"
$sp.Write($cmd)

$armed = $false
$deadline = (Get-Date).AddMilliseconds(800)
while ((Get-Date) -lt $deadline) {
  try {
    $line = $sp.ReadLine().Trim()
    if ($line -eq "ARMED") {
      $armed = $true
      break
    }
  } catch [System.TimeoutException] { }
}

if (-not $armed) {
  Write-Error "Arduino did not confirm 'ARMED'."
  $sp.Close()
  exit 1
}
Write-Host "Arduino ARMED. Waiting for trigger boundary..."

# Wait until 15 ms before the exact target second, then spin-wait for precision
$early = $boundary.AddMilliseconds(-15)
while ((Get-Date) -lt $early) {
  Start-Sleep -Milliseconds 1
}
while ((Get-Date) -lt $boundary) {
  # precision spin wait
}

# Fire trigger NOW!
$sp.Write("!`n")

Write-Host ("Windows boundary : " + $boundary.ToString("HH:mm:ss.fff"))
Write-Host ("RTC programmed to: " + $target.ToString("yyyy-MM-dd HH:mm:ss") + " (Offset: +$AdvanceSec s)") -ForegroundColor Cyan

# Monitor 5 seconds of Arduino output to verify
Write-Host "`nVerifying live clock:"
$end = (Get-Date).AddSeconds(5)
while ((Get-Date) -lt $end) {
  try {
    $line = $sp.ReadLine().Trim()
    if ($line) {
      Write-Host ("Arduino: $line | PC: " + (Get-Date).ToString("HH:mm:ss.fff"))
    }
  } catch [System.TimeoutException] { }
}

$sp.Close()
Write-Host "Done." -ForegroundColor Green
Write-Host "`nPress any key to exit..." -ForegroundColor Gray
$null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
