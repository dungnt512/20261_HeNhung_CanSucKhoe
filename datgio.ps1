# Gui gio cua may tinh xuong kit qua cong ST-LINK. Dong Hercules truoc khi chay.
param([string]$Port)

if (-not $Port) {
    $dev = Get-CimInstance Win32_PnPEntity | Where-Object Name -match 'STLink Virtual COM Port \((COM\d+)\)' | Select-Object -First 1
    if ($dev -and $dev.Name -match '(COM\d+)') { $Port = $Matches[1] }
}
if (-not $Port) { Write-Host 'Khong thay cong ST-LINK. Cam USB, hoac chay: .\dat_gio.ps1 -Port COM3'; exit 1 }

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200
try {
    $sp.Open()
    $sp.Write("`r")                  # xoa ky tu thua dang nam trong bo dem cua kit
    Start-Sleep -Milliseconds 500
    $sp.DiscardInBuffer()
    # Kit mat khoang 0.28 giay de do LSI roi moi dat gio, nen gui som hon dung giay chan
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
else { Write-Host "Kit khong tra loi. Kiem tra code chang 6 va ngat USART1."; exit 1 }
