# RG DDS Setup - guided root, firmware update prep and overdrive install for Windows.
# Start it with RG-DDS-Setup.bat. Plain Windows PowerShell 5.1, nothing to install first.
#
# Safety rules this script keeps to:
#  - it only ever flashes one partition: init_boot, on the slot the device is running
#  - it only flashes a file whose SHA-256 is listed in firmware.json for that exact firmware
#  - anything unexpected stops it before the flash, not after
param([string]$Action = '', [switch]$Yes)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$Here  = Split-Path -Parent $MyInvocation.MyCommand.Path
$Cache = Join-Path $Here 'downloads'
$Repo  = 'https://github.com/ctyldsley/rg-dds-overdrive'
$Log   = Join-Path $Here 'setup-log.txt'
$script:Serial = ''

# The log is a nice-to-have. A file held open by a virus scanner must never stop a flash.
function Log($t) {
    foreach ($try in 1..5) {
        try { Add-Content -Path $Log -Value ((Get-Date -Format 'HH:mm:ss ') + $t) -Encoding UTF8 -ErrorAction Stop; return } catch { Start-Sleep -Milliseconds 100 }
    }
}
function Say($t)  { Write-Host $t; Log $t }
function Step($t) { Write-Host ''; Write-Host $t -ForegroundColor Cyan; Log "== $t" }
function Good($t) { Write-Host "  OK  $t" -ForegroundColor Green; Log "OK $t" }
function Todo($t) { Write-Host "  >>  $t" -ForegroundColor Yellow; Log "TODO $t" }
function Stop-Setup($t) { throw "SETUP: $t" }
function Read-Answer($q) {
    $a = Read-Host $q
    if ($null -eq $a) { Stop-Setup 'No answer, so I stopped here.' }
    Log "$q -> $a"
    return $a.Trim().ToLower()
}
function Ask($q) {
    if ($Yes) { return $true }
    while ($true) {
        $a = Read-Answer "$q (y/n)"
        if ($a -eq 'y') { return $true }
        if ($a -eq 'n') { return $false }
    }
}

# Run a program and return its exit code and everything it printed.
function Run($exe, $arguments, $timeout = 120) {
    $i = New-Object Diagnostics.ProcessStartInfo
    $i.FileName = $exe; $i.Arguments = $arguments
    $i.UseShellExecute = $false; $i.CreateNoWindow = $true
    $i.RedirectStandardOutput = $true; $i.RedirectStandardError = $true
    $i.RedirectStandardInput = $true   # or adb shell swallows whatever the user types next
    $p = [Diagnostics.Process]::Start($i)
    $p.StandardInput.Close()
    $o = $p.StandardOutput.ReadToEndAsync(); $e = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit($timeout * 1000)) { try { $p.Kill() } catch {}; Log "timeout: $arguments"; return @{ Code = 999; Out = '' } }
    $p.WaitForExit()
    $text = ($o.Result + $e.Result).Trim()
    Log "[$($p.ExitCode)] $([IO.Path]::GetFileNameWithoutExtension($exe)) $arguments`r`n$text"
    return @{ Code = $p.ExitCode; Out = $text }
}
function Adb($arguments, $timeout = 120) {
    $s = ''; if ($script:Serial) { $s = "-s $($script:Serial) " }
    return Run $script:AdbExe ($s + $arguments) $timeout
}
function Fastboot($arguments, $timeout = 120) { return Run $script:FastbootExe "-s $($script:Serial) $arguments" $timeout }
function Copy-Adb($arguments, $what) {
    foreach ($try in 1..3) {
        if ((Adb $arguments 180).Code -eq 0) { return }
        Start-Sleep 3; Run $script:AdbExe 'start-server' 30 | Out-Null
    }
    Stop-Setup "Could not copy $what. Check the USB cable and run this again. Nothing was flashed."
}
function Shell($cmd, $timeout = 60) { return (Adb "shell `"$cmd`"" $timeout).Out.Trim() }
function Root($cmd, $timeout = 60)  { return (Adb "shell su -c `"'$cmd'`"" $timeout).Out.Trim() }
function Has-Root { return ((Root 'id') -match 'uid=0') }

function Hash($path) { return (Get-FileHash -Algorithm SHA256 -Path $path).Hash.ToLower() }
function Fetch($url, $name, $sha) {
    New-Item -ItemType Directory -Force -Path $Cache | Out-Null
    $dest = Join-Path $Cache $name
    if ((Test-Path $dest) -and $sha -and ((Hash $dest) -eq $sha)) { Good "$name (already downloaded)"; return $dest }
    Say "  Downloading $name"
    try { Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing }
    catch { Stop-Setup "Could not download $name from $url. Check your internet connection and try again." }
    if ($sha -and ((Hash $dest) -ne $sha)) {
        Remove-Item $dest -Force
        Stop-Setup "$name did not match its expected checksum, so it was deleted and nothing was flashed. Please report this at $Repo/issues"
    }
    Good $name
    return $dest
}

function Get-Tools {
    $local = Join-Path $Here 'platform-tools\adb.exe'
    $found = Get-Command adb.exe -ErrorAction SilentlyContinue
    if (Test-Path $local) { $script:AdbExe = $local }
    elseif ($found -and (Test-Path (Join-Path (Split-Path $found.Source) 'fastboot.exe'))) { $script:AdbExe = $found.Source }
    else {
        Say '  This needs Google''s Android platform tools (adb and fastboot), a free download of about 8 MB.'
        Say '  Google''s terms: https://developer.android.com/tools/releases/platform-tools'
        if (-not (Ask '  Download them from Google now?')) { Stop-Setup 'Stopped. Nothing was changed.' }
        $zip = Fetch 'https://dl.google.com/android/repository/platform-tools-latest-windows.zip' 'platform-tools.zip' $null
        Expand-Archive -Path $zip -DestinationPath $Here -Force
        $sig = Get-AuthenticodeSignature $local
        if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'Google') { Stop-Setup 'The downloaded adb.exe is not signed by Google, so it was not used.' }
        $script:AdbExe = $local
    }
    $script:FastbootExe = Join-Path (Split-Path $script:AdbExe) 'fastboot.exe'
    Good "adb and fastboot ($(Split-Path $script:AdbExe))"
}

function Get-Table {
    $file = Join-Path $Here 'firmware.json'
    # A newer list on GitHub means new firmware can be supported without a new download.
    try {
        $t = (Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/ctyldsley/rg-dds-overdrive/main/setup/firmware.json' -UseBasicParsing -TimeoutSec 15).Content | ConvertFrom-Json
        if ($t.firmware) { return $t }
    } catch { Log "online firmware list not used: $_" }
    return (Get-Content $file -Raw | ConvertFrom-Json)
}

# -Restarting: we caused the disconnect, so give it a while before asking the user to do anything.
function Find-Device($seconds = 300, [switch]$Restarting) {
    $script:Serial = ''; $told = ''; $last = ''
    $end = (Get-Date).AddSeconds($seconds); $speak = (Get-Date).AddSeconds($(if ($Restarting) { 90 } else { 0 }))
    while ((Get-Date) -lt $end) {
        $state = 'none'
        foreach ($line in ((Run $script:AdbExe 'devices').Out -split "`r?`n")) {
            if ($line -match '^(\S+)\s+(device|unauthorized|offline)\s*$') {
                $s = $Matches[1]; $st = $Matches[2]
                if ($st -eq 'device') {
                    if ((Run $script:AdbExe "-s $s shell getprop ro.product.model").Out.Trim() -eq 'RG DDS') { $script:Serial = $s; return }
                    if ($state -eq 'none') { $state = 'other' }
                } else { $state = $st }
            }
        }
        # adb often reports a passing state for a second or two, so only speak up if it holds.
        if ($state -ne $told -and $state -eq $last -and (Get-Date) -gt $speak) {
            switch ($state) {
                'none'         { Todo 'Plug the DDS in with a USB data cable, switched on and unlocked, with USB debugging turned on.'
                                 Todo 'How to turn on USB debugging: see step 1 of the guide (GUIDE.md).' }
                'unauthorized' { Todo 'Look at the DDS screen: tick "Always allow from this computer", then tap Allow.' }
                'offline'      { Todo 'Unplug the USB cable and plug it back in.' }
                'other'        { Todo 'I can see an Android device, but it is not an RG DDS. Plug in the DDS.' }
            }
            $told = $state
        }
        $last = $state
        Start-Sleep 2
    }
    Stop-Setup 'No RG DDS found. Try another USB cable or port (some cables only charge), then run this again.'
}

function Wait-Boot($seconds = 240) {
    $end = (Get-Date).AddSeconds($seconds)
    while ((Get-Date) -lt $end) {
        if ((Shell 'getprop sys.boot_completed' 10) -eq '1') { Start-Sleep 4; return }
        Start-Sleep 3
    }
    Stop-Setup 'The DDS has not come back yet. Give it another minute. If it is stuck, see "If something goes wrong" in GUIDE.md.'
}

function Read-Device($table) {
    $d = @{ Fw = (Shell 'getprop ro.build.display.id'); Slot = (Shell 'getprop ro.boot.slot_suffix')
            Locked = (Shell 'getprop ro.boot.flash.locked'); Rooted = (Has-Root) }
    $lvl = Shell 'dumpsys battery'
    $d.Battery = 0; if ($lvl -match '(?m)^\s*level:\s*(\d+)') { $d.Battery = [int]$Matches[1] }
    $d.Entry = $null
    if ($d.Fw -and ($table.firmware.PSObject.Properties.Name -contains $d.Fw)) { $d.Entry = $table.firmware.($d.Fw) }
    return $d
}

function Show-Device($d) {
    Say "  Firmware:        $($d.Fw)$(if ($d.Entry) { ' (supported)' } else { ' (NOT in the supported list)' })"
    Say "  Running slot:    $($d.Slot)"
    Say "  Bootloader:      $(if ($d.Locked -eq '0') { 'unlocked' } else { 'locked or unknown' })"
    Say "  Battery:         $($d.Battery)%"
    Say "  Rooted:          $(if ($d.Rooted) { 'yes' } else { 'no (or Shell is not switched on in Magisk)' })"
    if ($d.Rooted) {
        $v = Root 'grep ^version= /data/adb/modules/ddsod/module.prop'
        Say "  Overdrive:       $(if ($v -match 'version=(\S+)') { $Matches[1] + ', mode ' + (Shell 'getprop persist.ddsod.mode') } else { 'not installed' })"
    }
}

function Test-Safe($d) {
    if (-not $d.Entry) { Stop-Setup "Firmware $($d.Fw) is not in the supported list yet, so nothing was changed. Check $Repo for an update, or open an issue there with that version number." }
    if ($d.Slot -notmatch '^_[ab]$') { Stop-Setup "Could not tell which slot is running ('$($d.Slot)'). Nothing was changed." }
    if ($d.Entry.slot -and $d.Entry.slot -ne $d.Slot) { Stop-Setup "Firmware $($d.Fw) should be running on slot $($d.Entry.slot) but this device is on $($d.Slot). Nothing was changed. Please open an issue at $Repo/issues" }
    if ($d.Locked -ne '0') { Stop-Setup 'The bootloader looks locked. Every RG DDS I know of ships unlocked, so stop here and open an issue. Unlocking would wipe the device.' }
    if ($d.Battery -lt 30) { Stop-Setup "Battery is at $($d.Battery)%. Charge it past 30% first." }
}

# Flash one checked image to init_boot on the running slot.
function Flash-InitBoot($d, $image, $sha) {
    if ((Hash $image) -ne $sha) { Stop-Setup 'The image failed its checksum. Nothing was flashed.' }
    $slot = $d.Slot.Substring(1)
    Step 'Restarting the DDS into its flashing mode (fastboot)'
    Adb 'reboot fastboot' | Out-Null
    $end = (Get-Date).AddSeconds(120); $seen = $false; $hint = (Get-Date).AddSeconds(45)
    while ((Get-Date) -lt $end) {
        if ((Run $script:FastbootExe 'devices' 15).Out -match [regex]::Escape($script:Serial)) { $seen = $true; break }
        if ($hint -and (Get-Date) -gt $hint) { Todo 'Still waiting. If the DDS shows a "fastbootd" screen, unplug the cable and plug it back in.'; $hint = $null }
        Start-Sleep 2
    }
    if (-not $seen) {
        Todo 'Windows cannot see the DDS in flashing mode. Nothing has been changed.'
        Todo 'On the DDS, use the volume buttons to pick "Reboot system now" and press power.'
        Stop-Setup 'See "Windows cannot see the DDS in fastboot" in GUIDE.md for the driver fix.'
    }
    $us = (Fastboot 'getvar is-userspace').Out; $cur = (Fastboot 'getvar current-slot').Out
    if ($us -notmatch 'is-userspace:\s*yes' -or $cur -notmatch "current-slot:\s*$slot\b") {
        Fastboot 'reboot' | Out-Null
        Stop-Setup 'Flashing mode did not report the slot I expected. Nothing was flashed and the DDS is restarting.'
    }
    Good "connected, slot $slot"
    $r = Fastboot "flash init_boot_$slot `"$image`"" 120
    if ($r.Code -ne 0) {
        Say $r.Out
        Stop-Setup 'The flash did not finish. Leave the DDS on this screen, reconnect the cable and run this tool again.'
    }
    Good "flashed init_boot_$slot"
    Fastboot 'reboot' | Out-Null
    Say '  Restarting the DDS. This can take a minute or two.'
    Start-Sleep 15
    $serial = $script:Serial
    Find-Device 240 -Restarting
    if ($script:Serial -ne $serial) { Stop-Setup 'A different DDS answered after the restart. Unplug the other one and run this again.' }
    Wait-Boot
    Good 'the DDS is back up'
}

function Push-Magisk($apk) {
    $x = Join-Path $Cache 'magisk'
    if (Test-Path $x) { Remove-Item $x -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $x | Out-Null
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::OpenRead($apk)
    try {
        foreach ($e in $z.Entries) {
            $n = $null
            if ($e.FullName -match '^lib/arm64-v8a/lib(.+)\.so$') { $n = $Matches[1] }
            elseif ($e.FullName -match '^assets/((boot_patch|util_functions|addon\.d)\.sh)$') { $n = $Matches[1] }
            if ($n) { [IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path $x $n), $true) }
        }
    } finally { $z.Dispose() }
    Shell 'rm -rf /data/local/tmp/ddsroot' | Out-Null
    Copy-Adb "push `"$x`" /data/local/tmp/ddsroot" 'Magisk to the DDS'
    Shell 'chmod -R 755 /data/local/tmp/ddsroot' | Out-Null
}

function Do-Root($table, $d) {
    Test-Safe $d
    Step 'Getting the files'
    $m = $table.magisk
    $apk   = Fetch $m.url "Magisk-v$($m.version).apk" $m.sha256
    $stock = Fetch $d.Entry.stock_url "init_boot-$($d.Fw)-stock.img" $d.Entry.stock_sha256

    Step 'Making the rooted image'
    Push-Magisk $apk
    Copy-Adb "push `"$stock`" /data/local/tmp/ddsroot/stock.img" 'the stock image to the DDS'
    # Same settings the Magisk app picks on this device, so the result is byte-identical to the app's.
    Shell 'cd /data/local/tmp/ddsroot && KEEPVERITY=true KEEPFORCEENCRYPT=true PATCHVBMETAFLAG=false RECOVERYMODE=false LEGACYSAR=false PREINITDEVICE=metadata sh boot_patch.sh stock.img' | Out-Null
    $patched = Join-Path $Cache "init_boot-$($d.Fw)-magisk$($m.version).img"
    if (Test-Path $patched) { Remove-Item $patched -Force }
    Copy-Adb "pull /data/local/tmp/ddsroot/new-boot.img `"$patched`"" 'the rooted image from the DDS'
    if (-not (Test-Path $patched) -or (Hash $patched) -ne $d.Entry.patched_sha256) { Stop-Setup 'The rooted image is not the one I expected, so nothing was flashed.' }
    Good 'the image matches the one known to work on this firmware'

    Write-Host ''
    Say '  Ready to root. Your games, saves and apps are not touched, but rooting is at your own risk.'
    Say '  Some banking and streaming apps refuse to run on a rooted device.'
    if (-not (Ask '  Go ahead?')) { Stop-Setup 'Stopped. Nothing was changed.' }
    Flash-InitBoot $d $patched $d.Entry.patched_sha256

    Step 'Finishing Magisk'
    Push-Magisk $apk
    $v = Shell 'dumpsys package com.topjohnwu.magisk'
    if ($v -notmatch "versionName=$([regex]::Escape($m.version))\b") {
        $r = Adb "install -r `"$apk`"" 180
        if ($r.Out -notmatch 'Success') { Say $r.Out; Stop-Setup 'The Magisk app would not install.' }
    }
    Good 'Magisk app installed'
    Wait-Root
    # What the Magisk app calls "additional setup": its own files in /data/adb/magisk.
    if ((Root "grep -c MAGISK_VER_CODE /data/adb/magisk/util_functions.sh") -notmatch '^1') {
        Root 'mkdir -p /data/adb/magisk && cd /data/local/tmp/ddsroot && rm -f stock.img new-boot.img stock_boot.img ramdisk.cpio* config kernel header && cp -af . /data/adb/magisk/ && chmod -R 755 /data/adb/magisk && chown -R 0:0 /data/adb/magisk && chmod 700 /data/adb' | Out-Null
        Good 'Magisk support files in place'
    }
    Good 'the DDS is rooted'
}

function Open-Magisk { Shell 'input keyevent WAKEUP; wm dismiss-keyguard; am start -n com.topjohnwu.magisk/.ui.MainActivity' | Out-Null }

# Root needs one tap from the user: Magisk 31 no longer asks, so Shell has to be added by hand.
function Wait-Root {
    if (Has-Root) { return }
    $boot = Shell 'cat /proc/sys/kernel/random/boot_id'
    Open-Magisk
    Todo 'Now look at the DDS. The Magisk app is open and it needs you to do this:'
    Todo '  1. If a "Use USB for" box is in the way, tap CANCEL. If Magisk asks about notifications, tap ALLOW.'
    Todo '  2. If it says "Requires additional setup", tap OK. The DDS restarts, and I will open Magisk again.'
    Todo '  3. Tap Superuser at the bottom, then the + button, then tick the box next to Shell.'
    Todo '     (If Shell is already in the Superuser list, switch it on there instead.)'
    Todo 'I will carry on by myself as soon as that is done.'
    $end = (Get-Date).AddMinutes(15)
    while ((Get-Date) -lt $end) {
        Start-Sleep 3
        if (Has-Root) { return }
        $now = Shell 'cat /proc/sys/kernel/random/boot_id' 10
        if ($now -match '^[0-9a-f-]{36}$' -and $now -ne $boot -and (Shell 'getprop sys.boot_completed' 10) -eq '1') {
            $boot = $now
            Start-Sleep 6; Open-Magisk
            Todo 'The DDS has restarted and Magisk is open again. Carry on from step 3: Superuser, +, tick Shell.'
        }
    }
    Stop-Setup 'Still no root after 15 minutes. In the Magisk app on the DDS tap Superuser, then +, then tick Shell. Then run this again.'
}

function Do-Overdrive {
    $zip = Get-ChildItem (Join-Path $Here 'rg-dds-overdrive-v*.zip') -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
    $tile = Join-Path $Here 'ddsod-tile.apk'
    if (-not $zip) { Stop-Setup "The overdrive module zip is missing from this folder. Download the full setup zip again from $Repo/releases/latest" }
    Step 'Installing overdrive'
    Copy-Adb "push `"$($zip.FullName)`" /data/local/tmp/ddsod.zip" 'the overdrive module to the DDS'
    $r = Root 'magisk --install-module /data/local/tmp/ddsod.zip' 120
    if ($r -notmatch 'Reboot to finish') { Say $r; Stop-Setup 'The module did not install.' }
    Good $zip.BaseName
    if (Test-Path $tile) {
        $r = Adb "install -r `"$tile`"" 120
        if ($r.Out -match 'Success') {
            $u = Shell 'cmd package list packages -U io.github.ctyldsley.ddsod'
            if ($u -match 'uid:(\d+)') { Root "magisk --sqlite \`"REPLACE INTO policies (uid,policy,until,logging,notification) VALUES ($($Matches[1]),2,0,1,0)\`"" | Out-Null }
            # Tiles already there stay where the user put them.
            $have = Shell 'settings get secure sysui_qs_tiles'
            foreach ($t in 'OdTile', 'ColourTile') {
                if ($have -notmatch "ddsod/\.$t") { Shell "cmd statusbar add-tile io.github.ctyldsley.ddsod/.$t" | Out-Null; Start-Sleep 1 }
            }
            Good 'Overdrive and Colour tiles added to Quick Settings'
        } else { Say '  The tile app did not install. Overdrive still works without it.' }
    }
    Say '  Restarting the DDS to switch it on.'
    Adb 'reboot' | Out-Null
    Start-Sleep 15; Find-Device 240 -Restarting; Wait-Boot
    Check-Overdrive
}

function Check-Overdrive {
    $mode = Shell 'getprop persist.ddsod.mode'
    $n = Root 'grep -c libddsod.so /proc/$(pidof surfaceflinger)/maps'
    if ($mode -eq '3' -and $n -match '^[1-9]') { Good 'overdrive is running'; return $true }
    Say "  Overdrive is not running (mode '$mode', library '$n')."
    return $false
}

function Do-Stock($table, $d) {
    Test-Safe $d
    Step 'Getting the stock image'
    $stock = Fetch $d.Entry.stock_url "init_boot-$($d.Fw)-stock.img" $d.Entry.stock_sha256
    Write-Host ''
    Say '  This puts Anbernic''s own init_boot back, which removes root. Magisk''s settings and the overdrive'
    Say '  module stay stored on the DDS but asleep, and wake up again when you next root it.'
    if (-not (Ask '  Go ahead?')) { Stop-Setup 'Stopped. Nothing was changed.' }
    Flash-InitBoot $d $stock $d.Entry.stock_sha256
    if (Has-Root) { Stop-Setup 'The DDS still reports root. Please open an issue.' }
    Step 'Done. The DDS is back on stock'
    Say '  To take a firmware update: do it on the DDS now, the normal way, and let it restart.'
    Say '  Then run this tool again and pick 1.'
}

try {
    try { Set-Content -Path $Log -Value "RG DDS Setup $(Get-Date)" -Encoding UTF8 } catch {}
    Write-Host ''
    Write-Host '  RG DDS Setup' -ForegroundColor White
    Write-Host '  Root, firmware updates and display fixes for the Anbernic RG DDS'
    Step 'Looking for what I need'
    Get-Tools
    $table = Get-Table
    Find-Device
    Wait-Boot
    Good 'found your RG DDS'
    $d = Read-Device $table
    Show-Device $d

    if (-not $Action) {
        Write-Host ''
        Write-Host '  1  Root the DDS and install overdrive (first time, or after a firmware update)'
        Write-Host '  2  Get ready for a firmware update, or remove root (puts the stock image back)'
        Write-Host '  3  Quit (nothing has been changed)'
        do { $Action = Read-Answer '  Type 1, 2 or 3 and press Enter' } until ($Action -match '^[123]$')
    }
    switch ($Action) {
        '1' {
            if ($d.Rooted) { Good 'already rooted, so I am skipping that part' } else { Do-Root $table $d }
            if (@(Do-Overdrive)[-1] -eq $true) {
                Step 'All done'
                Say '  Swipe down twice from the top of the DDS screen to find the Overdrive and Colour tiles.'
            } else {
                Say '  Everything installed, but overdrive did not start after the restart. Nothing is broken: the'
                Say '  screen is just behaving as it did before. Restart the DDS once and run this tool again.'
                Say "  If it still says this, open an issue at $Repo/issues and attach setup-log.txt (it has your serial number in it, so remove that first)."
                exit 1
            }
        }
        '2' { Do-Stock $table $d }
        'root'  { if ($d.Rooted) { Good 'already rooted' } else { Do-Root $table $d } }
        'check' { if ($d.Rooted) { Check-Overdrive | Out-Null } }
        default { Say '  Nothing was changed.' }
    }
} catch {
    $msg = "$($_.Exception.Message)"
    Log "ERROR $msg`r`n$($_.ScriptStackTrace)"
    Write-Host ''
    if ($msg -like 'SETUP: *') { Write-Host "  $($msg.Substring(7))" -ForegroundColor Red }
    else { Write-Host "  Something unexpected happened: $msg" -ForegroundColor Red }
    Write-Host "  The full log is in $Log"
    exit 1
}
