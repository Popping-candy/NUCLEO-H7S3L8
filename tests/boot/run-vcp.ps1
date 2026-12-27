param(
    [switch]$RestoreFlash,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]+$')][string]$ProbeSerial,
    [Parameter(Mandatory)][ValidatePattern('^COM[0-9]+$')][string]$Port,
    [switch]$GuardTest,
    [string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles')
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$bin = Join-Path $Bundles 'programmer/2.23.0/bin'
$cube = Join-Path $bin 'STM32_Programmer_CLI.exe'
$loader = Join-Path $bin 'ExternalLoader/MX25UW25645G_NUCLEO-H7S3L8.stldr'
$tools = Join-Path $Bundles 'gnu-tools-for-stm32/14.3.1+st.2/bin'
$conn = @('-c', 'port=SWD', "sn=$ProbeSerial", 'ap=1', 'freq=1000', 'mode=UR')
$dir = Join-Path $repo ('flash-backups/vcp-tests/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $dir | Out-Null
"Artifacts: $dir"
$list = (& $cube -l stlink) -join [char]10
$found = @($list -split '(?m)^ST-Link Probe \d+ :' | Where-Object {
    $_ -match "(?m)ST-LINK SN\s*:\s*$ProbeSerial\s*$" -and $_ -match '(?m)Board Name\s*:\s*NUCLEO-H7S3L8\s*$'
})
if ($found.Count -ne 1) { throw 'Probe or board mismatch' }

function Export-Firmware([string]$Image, [string]$Name) {
    $elf = Join-Path $repo "build/$Image.elf"
    $loads = & "$tools/arm-none-eabi-readelf.exe" -lW $elf
    if ($LASTEXITCODE) { throw 'Invalid ELF' }
    $first = $false
    foreach ($line in $loads) {
        if ($line -match '^\s+LOAD\s+\S+\s+\S+\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)') {
            $addr = [Convert]::ToInt64($Matches[1],16)
            $size = [Convert]::ToInt64($Matches[2],16)
            if ($size -eq 0) { continue }
            if ($addr -lt 0x08000000 -or $addr+$size -gt 0x08004000) { throw "Unexpected LOAD $line" }
            if ($addr -eq 0x08000000) { $first = $true }
        }
    }
    if (!$first) { throw 'Missing vectors' }
    & "$tools/arm-none-eabi-objcopy.exe" -O binary $elf "$dir/$Name.bin"
    if ($LASTEXITCODE -or (Get-Item "$dir/$Name.bin").Length -gt 16384) { throw 'Image out of range' }
}

function Read-Region([string]$Name, [bool]$Nor) {
    $options = if ($Nor) { @('-el',$loader,'-u','0x70000000','131072') } else { @('-u','0x08000000','65536') }
    $out = & $cube @conn @options "$dir/$Name.bin" -rst
    $out | Set-Content "$dir/$Name.log" -Encoding utf8
    if ($LASTEXITCODE -or ($out -join ' ') -notmatch 'Data read successfully' -or
        (Get-Item "$dir/$Name.bin").Length -ne (65536 * (1 + [int]$Nor))) {
        $out
        throw "Read failed $Name"
    }
}

function Write-Region([string]$Name, [bool]$Nor) {
    $options = if ($Nor) { @('-el',$loader,'-d',"$dir/$Name.bin",'0x70000000') }
               else { @('-d',"$dir/$Name.bin",'0x08000000') }
    $out = & $cube @conn @options -v -rst
    if ($LASTEXITCODE -or ($out -join ' ') -notmatch 'Download verified successfully') {
        $out
        throw "Write failed $Name"
    }
    "Verified $Name"
}

function Test-Echo([bool]$Xip) {
    Start-Sleep -Milliseconds 700
    $banner = $serial.ReadExisting()
    $banner | Add-Content "$dir/test.log" -Encoding utf8
    $banner
    if (!$banner.Contains('USART3 ready') -or ($Xip -and
        (!$banner.Contains('CRC OK, XIP vector OK, jump') -or !$banner.Contains('I-cache ON') -or !$banner.Contains('.data, .bss, PendSV OK')))) {
        throw 'Startup failed'
    }
    if ($Xip -and $GuardTest -and !$banner.Contains('XIP guard OK')) { throw 'XIP protection failed' }
    $serial.DiscardInBuffer()
    $tx = [byte[]](0..255)
    $rx = [byte[]]::new(256)
    foreach ($i in 1..4) {
        $serial.Write($tx,0,256)
        $n = 0
        try {
            while ($n -lt 256) { $n += $serial.Read($rx,$n,256-$n) }
        } catch { throw "Echo batch $i stopped at $n bytes" }
        if ([Convert]::ToBase64String($tx) -cne [Convert]::ToBase64String($rx)) { throw 'Echo mismatch' }
    }
    "XIP=$Xip Echo passed 1024 bytes" | Tee-Object -FilePath "$dir/test.log" -Append
}

Export-Firmware 'Release/NUCLEO-H7S3L8' 'release'
Export-Firmware 'Hboot1/Hboot1' 'boot'
$target = if ($GuardTest) { 'XipGuard' } else { 'AppA' }
$app = [IO.File]::ReadAllBytes((Join-Path $repo "build/$target/AppA.slot.bin"))
if ($app.Length -le 4096 -or $app.Length -gt 65536) { throw 'Invalid App size' }
[IO.File]::WriteAllBytes("$dir/slot.bin",$app)
if ($RestoreFlash) {
    Read-Region 'before' $false
    if ((Get-Content "$dir/before.log" -Raw) -notmatch 'Device ID\s*:\s*0x485\b') { throw 'Unexpected MCU' }
    Read-Region 'external' $true
    $int = [IO.File]::ReadAllBytes("$dir/before.bin")
    $ext = [IO.File]::ReadAllBytes("$dir/external.bin")
    [IO.File]::WriteAllBytes("$dir/restore-int.bin",[byte[]]$int[0..16383])
    [IO.File]::WriteAllBytes("$dir/restore-ext.bin",[byte[]]$ext[0..65535])
    $app.CopyTo($ext,0)
    [IO.File]::WriteAllBytes("$dir/app.bin",[byte[]]$ext[0..65535])
} else {
    $identity = & $cube @conn -rst
    if ($LASTEXITCODE -or ($identity -join ' ') -notmatch 'Device ID\s*:\s*0x485\b') { throw 'Unexpected MCU' }
    $identity | Set-Content "$dir/target.log"
    Write-Warning 'Direct programming: the previous firmware will not be restored.'
}
$serial = [IO.Ports.SerialPort]::new($Port,115200,'None',8,'One')
$serial.ReadTimeout = 2000
$serial.WriteTimeout = 2000
$serial.Open()
$externalTouched = $false
try {
    $serial.DiscardInBuffer()
    Write-Region 'release' $false
    Test-Echo $false
    if ($RestoreFlash) {
        $externalTouched = $true
        Write-Region 'app' $true
    } else {
        # Merge only the affected erase block and discard the transient buffer.
        try {
            $read = & $cube @conn -el $loader -u 0x70000000 65536 "$dir/app.bin" -rst
            if ($LASTEXITCODE -or ($read -join ' ') -notmatch 'Data read successfully' -or
                (Get-Item "$dir/app.bin").Length -ne 65536) { throw 'NOR block read failed' }
            $block = [IO.File]::ReadAllBytes("$dir/app.bin")
            $app.CopyTo($block,0)
            [IO.File]::WriteAllBytes("$dir/app.bin",$block)
            Write-Region 'app' $true
        } finally {
            if (Test-Path -LiteralPath "$dir/app.bin") { Remove-Item -LiteralPath "$dir/app.bin" }
        }
    }
    Start-Sleep -Milliseconds 300
    $serial.DiscardInBuffer()
    Write-Region 'boot' $false
    Test-Echo $true
} finally {
    $serial.Close()
    if ($externalTouched) {
        Write-Region 'restore-ext' $true
        Read-Region 'external-after' $true
        if ((Get-FileHash "$dir/external.bin").Hash -ne (Get-FileHash "$dir/external-after.bin").Hash) {
            throw 'External restore mismatch. Retain the backup.'
        }
        'NOR first 128 KiB restored'
    }
    if ($RestoreFlash) {
        Write-Region 'restore-int' $false
        Read-Region 'after' $false
        if ((Get-FileHash "$dir/before.bin").Hash -ne (Get-FileHash "$dir/after.bin").Hash) {
            throw 'Internal restore mismatch. Retain the backup.'
        }
        'Internal 64 KiB restored'
    }
}
if ($RestoreFlash) {
    [ordered]@{ suite=$target; original=(Get-FileHash "$dir/before.bin").Hash
        external=(Get-FileHash "$dir/external.bin").Hash; log=(Get-FileHash "$dir/test.log").Hash
        release=(Get-FileHash "$dir/release.bin").Hash; boot=(Get-FileHash "$dir/boot.bin").Hash
        slot=(Get-FileHash "$dir/slot.bin").Hash
    } | ConvertTo-Json | Set-Content "$dir/pass.json" -Encoding utf8
} else {
    "PASS $target (Hboot1 and slot A retained)"
}
