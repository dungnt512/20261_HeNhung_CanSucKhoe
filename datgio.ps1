# Sends the PC time to the kit over the ST-LINK serial port. Close Hercules first.
param([string]$Port)

if (-not $Port) {
    $dev = Get-CimInstance Win32_PnPEntity | Where-Object Name -match 'STLink Virtual COM Port \((COM\d+)\)' | Select-Object -First 1
    if ($dev -and $dev.Name -match '(COM\d+)') { $Port = $Matches[1] }
}
if (-not $Port) { Write-Host 'Khong thay cong ST-LINK. Cam USB, hoac chay: .\datgio.ps1 -Port COM3'; exit 1 }

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200
try {
    $sp.Open()
    $sp.Write("`r")                  # flush stray characters in the kit's buffer
    Start-Sleep -Milliseconds 500
    $sp.DiscardInBuffer()
    # The kit needs about 0.28 s to measure the LSI, so send that early
    $now = Get-Date
    $target = $now.AddMilliseconds(1000 - $now.Millisecond)
    if (($target - $now).TotalMilliseconds -lt 330) { $target = $target.AddSeconds(1) }
    Start-Sleep -Milliseconds ([int](($target - (Get-Date)).TotalMilliseconds - 280))
    $sp.Write("T$($target.ToString('yyMMddHHmmss'))`r")
    Start-Sleep -Milliseconds 1000
    $reply = $sp.ReadExisting()
} catch {
    Write-Host "Loi mo $Port (Hercules con dang mo?): $($_.Exception.Message)"
    exit 1
} finally {
    $sp.Close()
}
if ($reply -match 'Da dat gio') { Write-Host "Da dat gio cho kit qua $Port" }
else { Write-Host "Kit khong tra loi. Kiem tra kit da nap chuong trinh va dang chay, roi thu lai."; exit 1 }
