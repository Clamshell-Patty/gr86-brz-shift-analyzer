param([string]$in, [string]$out, [int]$w = 1200, [int]$h = 640, [int]$vt = 4000)
$d = Split-Path -Parent $MyInvocation.MyCommand.Path
$prof = Join-Path $env:TEMP 'rs_gauge_edge_profile'   # throwaway headless profile, outside the repository
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
$url = "file:///" + ((Join-Path $d $in).Replace([char]92, [char]47))
if (Test-Path "$d\$out") { Remove-Item "$d\$out" }
Start-Process -FilePath $edge -ArgumentList @('--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1', '--allow-file-access-from-files', "--user-data-dir=$prof", "--window-size=$w,$h", "--virtual-time-budget=$vt", "--screenshot=$d\$out", $url) | Out-Null
$t = 0; while (-not (Test-Path "$d\$out") -and $t -lt 60) { Start-Sleep -Milliseconds 500; $t++ }
Start-Sleep -Milliseconds 400
Get-CimInstance Win32_Process -Filter "Name='msedge.exe'" | Where-Object { $_.CommandLine -match 'rs_gauge_edge_profile' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
