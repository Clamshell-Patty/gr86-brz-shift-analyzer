param([switch]$SelfTest)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $PSScriptRoot 'LilygoUsbReplay.cs')
[System.Windows.Forms.Application]::EnableVisualStyles()

$form = New-Object System.Windows.Forms.Form
$form.Text = 'ZD8 bench simulator'
$form.ClientSize = New-Object System.Drawing.Size(830, 770)
$form.StartPosition = 'CenterScreen'
$form.Font = New-Object System.Drawing.Font('Segoe UI', 10)
$script:links = @{}
$script:sliders = @{}
$script:dirty = $false
$script:modeDirty = $false

function Label($text, $x, $y, $w, $h=25) {
    $control = New-Object System.Windows.Forms.Label
    $control.Text=$text; $control.SetBounds($x,$y,$w,$h); $form.Controls.Add($control)
    return $control
}
$null = Label 'LAB ONLY: fake values over radio. No CAN connection.' 15 10 780
$null = Label 'Enter the COM port Arduino IDE shows for each board (for example COM3).' 15 37 780
foreach ($role in @('SIM','LINK')) {
    $y = if ($role -eq 'SIM') { 75 } else { 115 }
    $null = Label $role 15 $y 60
    $port = New-Object System.Windows.Forms.TextBox
    $port.Text = ''
    $port.SetBounds(80,$y,80,28); $form.Controls.Add($port)
    $button = New-Object System.Windows.Forms.Button
    $button.Text='Connect'; $button.Tag=$role; $button.SetBounds(170,$y-2,110,32)
    $button.Add_Click({ Toggle-Link $this.Tag }); $form.Controls.Add($button)
    $message = Label 'Disconnected' 295 $y 500
    $script:links[$role] = @{Port=$null; Input=$port; Button=$button; Message=$message; Buffer=''; Verified=$false; Last=[datetime]::MinValue}
}
$mode = New-Object System.Windows.Forms.ComboBox
$mode.DropDownStyle='DropDownList'; $mode.SetBounds(130,160,240,30)
[void]$mode.Items.AddRange(@('Manual','Auto random','Heartbeat only','Radio off'))
$mode.SelectedIndex=0; $form.Controls.Add($mode)
$null = Label 'Mode' 15 163 110
$mode.Add_SelectedIndexChanged({ $script:modeDirty=$true })
$spec = @(
    @('rpm','RPM',0,8000,900), @('speed','Speed km/h',0,250,0),
    @('gear','Gear (-1=R, 0=N)',-1,6,0), @('throttle','Throttle %',0,100,0),
    @('brake','Brake fill %',0,100,0), @('clutch','Clutch pressed',0,1,0),
    @('oil','Oil C',0,150,90), @('coolant','Coolant C',0,130,85)
)
$row=0
foreach ($s in $spec) {
    $y=205+($row*43); $row++
    $null=Label $s[1] 15 $y 160
    $value=Label ([string]$s[4]) 740 $y 65
    $slider=New-Object System.Windows.Forms.TrackBar
    $slider.Minimum=$s[2]; $slider.Maximum=$s[3]; $slider.Value=$s[4]
    $slider.TickStyle='None'; $slider.SmallChange=1
    $slider.LargeChange=[Math]::Max(1,[int](($s[3]-$s[2])/20))
    $slider.SetBounds(180,$y-5,550,40); $slider.Tag=$value
    $slider.Add_ValueChanged({ $this.Tag.Text=[string]$this.Value; $script:dirty=$true; $mode.SelectedIndex=0 })
    $form.Controls.Add($slider); $script:sliders[$s[0]]=$slider
}
$null=Label 'Simulator reports (local send completion does not prove reception):' 15 553 785
$simReport=Label 'Waiting for simulator firmware.' 15 580 785 55
$simReport.Font=New-Object System.Drawing.Font('Consolas',9)
$null=Label 'Waveshare reports (link test or AMOLED dashboard):' 15 637 785
$linkReport=Label 'Waiting for link-test firmware.' 15 665 785 60
$linkReport.Font=New-Object System.Drawing.Font('Consolas',9)

$tabs = New-Object System.Windows.Forms.TabControl
$tabs.Dock = 'Fill'
$driveTab = New-Object System.Windows.Forms.TabPage
$driveTab.Text = 'Recorded drive over USB'
$radioTab = New-Object System.Windows.Forms.TabPage
$radioTab.Text = 'Synthetic radio simulator'
foreach ($oldControl in @($form.Controls)) { $radioTab.Controls.Add($oldControl) }
$tabs.TabPages.Add($driveTab)
$tabs.TabPages.Add($radioTab)
$form.Controls.Add($tabs)
$tabs.SelectedIndex = 0

function Drive-Control($type, $caption, $x, $y, $w, $h) {
    $control = New-Object ("System.Windows.Forms." + $type)
    $control.Text = $caption
    $control.SetBounds($x,$y,$w,$h)
    $driveTab.Controls.Add($control)
    return $control
}
$null = Drive-Control Label 'Recorded CAN packets from PC to LILYGO over USB' 20 20 775 28
$null = Drive-Control Label 'Recording (.ZD8)' 20 75 160 28
$recording = Drive-Control TextBox '' 20 108 615 30
$browse = Drive-Control Button 'Browse...' 650 105 125 34
$null = Drive-Control Label 'LILYGO USB port' 20 164 170 28
$usbPort = Drive-Control ComboBox '' 20 195 145 32
$usbPort.Add_DropDown({
    $previous = $usbPort.Text
    $usbPort.Items.Clear()
    foreach ($name in [System.IO.Ports.SerialPort]::GetPortNames()) { [void]$usbPort.Items.Add($name) }
    $usbPort.Text = $previous
})
$startReplay = Drive-Control Button 'Play recording' 20 262 180 42
$stopReplay = Drive-Control Button 'Stop' 215 262 115 42
$stopReplay.Enabled = $false
# Playback slider: pick a start point before Play, or drag while playing. Orange marks are gear changes.
$positionText = Drive-Control Label 'Position: select a recording' 20 322 560 26
$shiftCount = Drive-Control Label '' 585 322 190 26
$shiftCount.TextAlign = 'TopRight'
$timeline = Drive-Control TrackBar '' 20 348 755 45
$timeline.TickStyle = 'None'; $timeline.Minimum = 0; $timeline.Maximum = 0
$timeline.SmallChange = 10; $timeline.LargeChange = 100   # tenths of a second
$marks = Drive-Control Panel '' 20 378 755 10
$back10 = Drive-Control Button '-10 s' 20 400 85 34
$fwd10 = Drive-Control Button '+10 s' 112 400 85 34
$prevShift = Drive-Control Button 'Previous shift' 215 400 150 34
$nextShift = Drive-Control Button 'Next shift' 372 400 150 34
$null = Drive-Control Label 'Jumps land 3 s before a shift.' 535 406 245 26
$driveStatus = Drive-Control Label 'Select the port shown for your LILYGO in Arduino IDE.' 20 458 765 62
$null = Drive-Control Label 'On the LILYGO, tap GPIO0 for the Wi-Fi details. Open the displayed address in Safari.' 20 525 760 50
$selectFile = New-Object System.Windows.Forms.OpenFileDialog
$selectFile.Filter = 'Waveshare recording (*.ZD8)|*.ZD8'
$captureDir = Join-Path $PSScriptRoot '../recordings'
$selectFile.InitialDirectory = [IO.Path]::GetFullPath($captureDir)
$browse.Add_Click({
    if ($selectFile.ShowDialog($form) -eq 'OK') { $recording.Text = $selectFile.FileName }
})
$script:replayJob = $null
$script:scanJob = $null
$script:overview = $null
$script:dragging = $false
$script:settingTimeline = $false
$shiftLeadUs = 3000000
function Format-Time([long]$us) {
    $s = [Math]::Max(0, $us) / 1e6
    return ('{0}:{1:00.0}' -f [Math]::Floor($s / 60), ($s % 60))
}
function Timeline-Us { return [long]$timeline.Value * 100000 }
function Set-Timeline([long]$us) {
    $script:settingTimeline = $true
    try { $timeline.Value = [int][Math]::Min($timeline.Maximum, [Math]::Max(0, [Math]::Floor($us / 100000))) }
    finally { $script:settingTimeline = $false }
    Show-Position
}
function Show-Position {
    if ($script:overview) { $positionText.Text = 'Position ' + (Format-Time (Timeline-Us)) + ' of ' + (Format-Time $script:overview.DurationUs) }
}
function Seek-To([long]$us) {
    if (!$script:overview) { return }
    Set-Timeline $us
    if ($script:replayJob) { Send-Seek }
}
# While the sender repositions, keep the slider where the user put it.
$script:seekTarget = -1; $script:seekAt = [datetime]::MinValue
function Send-Seek {
    $script:seekTarget = Timeline-Us; $script:seekAt = [datetime]::UtcNow
    $script:replayJob.Seek($script:seekTarget)
}
function Follow-Replay {
    if (!$script:replayJob -or !$script:overview -or $script:dragging) { return }
    $at = $script:replayJob.PositionUs
    if ($script:seekTarget -ge 0) {
        if ([Math]::Abs($at - $script:seekTarget) -gt 1000000 -and ([datetime]::UtcNow - $script:seekAt).TotalSeconds -lt 3) { return }
        $script:seekTarget = -1
    }
    Set-Timeline $at
}
function Shift-Target([int]$direction) {
    if (!$script:overview) { return $null }
    $now = Timeline-Us
    $targets = @($script:overview.ShiftsUs | ForEach-Object { [Math]::Max(0, $_ - $shiftLeadUs) })
    if ($direction -gt 0) { return ($targets | Where-Object { $_ -gt $now + 500000 } | Select-Object -First 1) }
    return ($targets | Where-Object { $_ -lt $now - 1000000 } | Select-Object -Last 1)
}
function Start-Scan {
    if ($script:scanJob) { $script:scanJob.Cancel(); $script:scanJob = $null }
    $script:overview = $null
    $timeline.Maximum = 0; $shiftCount.Text = ''; $marks.Invalidate()
    if (Test-Path -LiteralPath $recording.Text -PathType Leaf) {
        $positionText.Text = 'Reading recording...'
        $script:scanJob = [ZD8.LilygoUsbReplay+ScanJob]::Start($recording.Text)
    } else { $positionText.Text = 'Position: select a recording' }
}
function Use-Overview($overview) {
    $script:overview = $overview
    $timeline.Maximum = [int][Math]::Max(1, [Math]::Ceiling($overview.DurationUs / 100000))
    $shiftCount.Text = '{0} gear changes' -f $overview.ShiftsUs.Length
    Set-Timeline 0
    $marks.Invalidate()
}
$marks.Add_Paint({
    param($sender, $e)
    if (!$script:overview -or $script:overview.DurationUs -le 0) { return }
    # The TrackBar thumb travels inside a margin of about 13 px on each side.
    $left = 13; $span = $marks.Width - 26
    $pen = New-Object System.Drawing.Pen([System.Drawing.Color]::DarkOrange, 2)
    try {
        foreach ($s in $script:overview.ShiftsUs) {
            $x = $left + [int]($span * $s / $script:overview.DurationUs)
            $e.Graphics.DrawLine($pen, $x, 0, $x, $marks.Height)
        }
    } finally { $pen.Dispose() }
})
$recording.Add_TextChanged({ Start-Scan })
$timeline.Add_MouseDown({ $script:dragging = $true })
$timeline.Add_MouseUp({ $script:dragging = $false; Seek-To (Timeline-Us) })
$timeline.Add_ValueChanged({
    Show-Position
    if (!$script:settingTimeline -and !$script:dragging -and $script:replayJob) { Send-Seek }
})
function Jump-Shift([int]$direction) { $t = Shift-Target $direction; if ($null -ne $t) { Seek-To $t } }
$back10.Add_Click({ Seek-To ((Timeline-Us) - 10000000) })
$fwd10.Add_Click({ Seek-To ((Timeline-Us) + 10000000) })
$prevShift.Add_Click({ Jump-Shift -1 })
$nextShift.Add_Click({ Jump-Shift 1 })
function Replay-Buttons($playing) {
    $startReplay.Enabled = $browse.Enabled = $recording.Enabled = $usbPort.Enabled = !$playing
    $stopReplay.Enabled = $playing
}
$startReplay.Add_Click({
    if ($usbPort.Text.Trim() -notmatch '^COM[1-9][0-9]*$') { $driveStatus.Text='Select the USB port for the LILYGO.'; return }
    if (!(Test-Path -LiteralPath $recording.Text -PathType Leaf)) { $driveStatus.Text='Select an existing .ZD8 recording.'; return }
    $from = if ($script:overview) { Timeline-Us } else { 0 }
    $script:replayJob = [ZD8.LilygoUsbReplay]::Start($usbPort.Text.Trim(),$recording.Text,$from)
    Replay-Buttons $true
    $driveStatus.Text=$script:replayJob.Status
})
$stopReplay.Add_Click({ if ($script:replayJob) { $script:replayJob.Stop() } })

function Disconnect-Link($role) {
    $s=$script:links[$role]
    if($null -ne $s.Port) { try { $s.Port.Close() } finally { $s.Port.Dispose(); $s.Port=$null } }
    $s.Verified=$false; $s.Buffer=''; $s.Button.Text='Connect'; $s.Input.Enabled=$true
    $s.Message.Text='Disconnected'
}
function Toggle-Link($role) {
    $s=$script:links[$role]
    if($null -ne $s.Port) { Disconnect-Link $role; return }
    try {
        if($s.Input.Text -notmatch '^COM[1-9][0-9]*$') { throw 'Enter a COM port name.' }
        $p=New-Object System.IO.Ports.SerialPort($s.Input.Text,115200,'None',8,'One')
        $s.Port=$p; $p.DtrEnable=$false; $p.RtsEnable=$false; $p.Handshake='None'
        $p.WriteTimeout=100; $p.ReadTimeout=100; $p.NewLine="`n"; $p.Open()
        $s.Button.Text='Disconnect'; $s.Input.Enabled=$false; $s.Last=[datetime]::UtcNow
        $s.Message.Text='Waiting for correct lab firmware...'
    } catch { $reason=$_.Exception.Message; Disconnect-Link $role; $s.Message.Text=$reason }
}
function Consume-Line($role, [string]$line) {
    $s=$script:links[$role]
    if($line.StartsWith("$role v=0.3.1 ") -or $line.StartsWith("$role v=0.3.2 ") -or ($role -eq 'LINK' -and ($line.StartsWith("LINK v=0.3.3 ") -or $line.StartsWith("LINK v=0.3.4-test ")))) {
        $s.Verified=$true; $s.Last=[datetime]::UtcNow; $s.Message.Text='Connected - lab firmware identified'
        if($role -eq 'SIM') { $simReport.Text=$line } else { $linkReport.Text=$line }
    } elseif($line.StartsWith('ERR')) { $s.Message.Text=$line }
}
function Controls-Line {
    $numbers=foreach($key in @('rpm','speed','gear','throttle','brake','clutch','oil','coolant')) { $script:sliders[$key].Value }
    return 'SET '+($numbers -join ' ')
}
$timer=New-Object System.Windows.Forms.Timer
$timer.Interval=100
$timer.Add_Tick({
    if ($script:scanJob -and $script:scanJob.Done) {
        if ($script:scanJob.Result) { Use-Overview $script:scanJob.Result }
        elseif ($script:scanJob.Error -ne 'cancelled') { $positionText.Text = 'Cannot read recording: ' + $script:scanJob.Error }
        $script:scanJob = $null
    }
    if ($script:replayJob) {
        Follow-Replay
        $driveStatus.Text=$script:replayJob.Status
        if ($script:replayJob.Done) {
            $driveStatus.Text=$script:replayJob.Status
            $script:replayJob=$null
            Replay-Buttons $false
        }
    }
    foreach($role in @('SIM','LINK')) {
        $s=$script:links[$role]
        if($null -eq $s.Port) { continue }
        try {
            $s.Buffer += $s.Port.ReadExisting()
            if($s.Buffer.Length -gt 4096) { $s.Buffer=''; throw 'Unexpected serial stream; disconnected.' }
            while(($end=$s.Buffer.IndexOf("`n")) -ge 0) {
                Consume-Line $role ($s.Buffer.Substring(0,$end).TrimEnd("`r"))
                $s.Buffer=$s.Buffer.Substring($end+1)
            }
            if(([datetime]::UtcNow-$s.Last).TotalSeconds -gt 2.5) {
                $s.Verified=$false; $s.Message.Text='No recent lab status (wrong firmware, reset or unplugged)'
            }
            if($role -eq 'SIM' -and $s.Verified) {
                if($script:dirty -and $mode.SelectedIndex -eq 0) { $s.Port.WriteLine((Controls-Line)); $script:dirty=$false; $script:modeDirty=$false }
                elseif($script:modeDirty) { $s.Port.WriteLine('MODE '+$mode.SelectedIndex); $script:modeDirty=$false; $script:dirty=$false }
            }
        } catch { $reason=$_.Exception.Message; Disconnect-Link $role; $s.Message.Text=$reason }
    }
})
try {
    if($SelfTest) {
        if ($tabs.TabPages[0] -ne $driveTab -or $usbPort.Text) { throw 'Replay must open without a selected port' }
        $startReplay.PerformClick()
        if ($script:replayJob) { throw 'No replay may start without a user-selected port' }
        $tabs.SelectedTab=$radioTab
        $script:sliders.rpm.Value=3456
        if((Controls-Line) -ne 'SET 3456 0 0 0 0 0 90 85' -or !$script:dirty) { throw 'Slider/command check failed' }
        $mode.SelectedIndex=3
        if(!$script:modeDirty) { throw 'Mode event failed' }
        Consume-Line 'SIM' 'some unrelated factory message'
        if($script:links.SIM.Verified) { throw 'Wrong firmware accepted' }
        Consume-Line 'SIM' 'SIM v=0.3.1 ready=1'
        Consume-Line 'LINK' 'LINK v=0.3.1 state=LIVE rpm=3456'
        if(!$script:links.SIM.Verified -or !$script:links.LINK.Verified -or !$linkReport.Text.Contains('rpm=3456')) { throw 'Status check failed' }
        Consume-Line 'LINK' 'LINK v=0.3.3 state=LIVE rpm=900 panel=1'
        if(!$script:links.LINK.Verified -or !$linkReport.Text.Contains('panel=1')) { throw 'AMOLED status check failed' }
        Consume-Line 'LINK' 'LINK v=0.3.4-test state=LIVE rpm=900 touch=1'
        if(!$linkReport.Text.Contains('touch=1')) { throw 'Touch UI status check failed' }
        $fake = New-Object 'ZD8.LilygoUsbReplay+Overview'
        $fake.DurationUs = 120000000; $fake.ShiftsUs = [long[]]@(20000000, 50000000, 90000000); $fake.Packets = 1
        Use-Overview $fake
        if ($timeline.Maximum -ne 1200 -or $shiftCount.Text -ne '3 gear changes') { throw 'Timeline setup failed' }
        Jump-Shift 1; if ((Timeline-Us) -ne 17000000) { throw 'Next shift failed' }
        Jump-Shift 1; if ((Timeline-Us) -ne 47000000) { throw 'Second next shift failed' }
        Jump-Shift -1; if ((Timeline-Us) -ne 17000000) { throw 'Previous shift failed' }
        Seek-To ((Timeline-Us) - 10000000); Seek-To ((Timeline-Us) - 10000000)
        if ((Timeline-Us) -ne 0) { throw 'Seek below zero not clamped' }
        Seek-To 999000000; if ((Timeline-Us) -ne 120000000) { throw 'Seek past end not clamped' }
        Jump-Shift 1; if ((Timeline-Us) -ne 120000000) { throw 'Next shift past the last one moved' }
        if ($positionText.Text -ne 'Position 2:00.0 of 2:00.0') { throw "Position text: $($positionText.Text)" }
        Set-Timeline 47000000
        if($script:links.SIM.Port -or $script:links.LINK.Port) { throw 'Self-test opened a port' }
        $tabs.SelectedTab=$driveTab   # preview shows the replay tab with its timeline
        $form.StartPosition='Manual'; $form.Location=New-Object System.Drawing.Point(-30000,-30000)
        $form.Show(); [System.Windows.Forms.Application]::DoEvents(); $form.PerformLayout()
        $bitmap=New-Object System.Drawing.Bitmap($form.Width,$form.Height)
        try {
            $form.DrawToBitmap($bitmap,(New-Object System.Drawing.Rectangle(0,0,$form.Width,$form.Height)))
            $preview=Join-Path $PSScriptRoot '../recordings/radio-lab-panel.png'
            [void](New-Item -ItemType Directory -Force (Split-Path $preview))
            $bitmap.Save([System.IO.Path]::GetFullPath($preview),[System.Drawing.Imaging.ImageFormat]::Png)
        } finally { $bitmap.Dispose() }
        Write-Output 'Control panel self-test passed: sliders, modes, command and role/status handling. No ports opened.'
    } else { Start-Scan; $timer.Start(); [void]$form.ShowDialog() }
} finally {
    if ($script:replayJob) { $script:replayJob.Stop() }
    if ($script:scanJob) { $script:scanJob.Cancel() }
    $selectFile.Dispose()
    $timer.Stop(); $timer.Dispose()
    Disconnect-Link 'SIM'; Disconnect-Link 'LINK'; $form.Dispose()
}
