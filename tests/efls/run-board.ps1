param(
    [Parameter(Mandatory)]
    [ValidatePattern('^[0-9A-Fa-f]+$')]
    [string]$ProbeSerial,

    [string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles'),

    [ValidateRange(1024, 65535)]
    [int]$GdbPort = 61237
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$elf = Join-Path $repo 'build/EflsBoardTest/NUCLEO-H7S3L8.elf'
$commands = Join-Path $PSScriptRoot 'board.gdb'
$programmer = Join-Path $Bundles 'programmer/2.23.0/bin/STM32_Programmer_CLI.exe'
$serverExe = Join-Path $Bundles 'stlink-gdbserver/7.14.0+st.2/bin/ST-LINK_gdbserver.exe'
$gdb = Join-Path $Bundles 'gnu-gdb-for-stm32/14.3.1+st.2/bin/arm-none-eabi-gdb.exe'
$readelf = Join-Path $Bundles 'gnu-tools-for-stm32/14.3.1+st.2/bin/arm-none-eabi-readelf.exe'
foreach ($path in $elf, $commands, $programmer, $serverExe, $gdb, $readelf) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing file: $path" }
}
if (Get-NetTCPConnection -LocalPort $GdbPort -State Listen -ErrorAction SilentlyContinue) {
    throw "GDB port $GdbPort is occupied."
}

$loads = @(& $readelf -lW $elf)
if ($LASTEXITCODE -ne 0) { throw 'readelf failed.' }
$payloads = 0
foreach ($line in $loads) {
    if ($line -match '^\s+LOAD\s+\S+\s+\S+\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)') {
        $address = [Convert]::ToInt64($Matches[1], 16)
        $length = [Convert]::ToInt64($Matches[2], 16)
        if ($length -gt 0) {
            if ($address -lt 0x08000000 -or $address + $length -gt 0x08002000) {
                throw "Test image extends beyond sector 0: $line"
            }
            ++$payloads
        }
    }
}
if ($payloads -eq 0) { throw 'The test image contains no loadable data.' }

$probes = (& $programmer -l stlink) -join [char]10
if ($LASTEXITCODE -ne 0) { throw 'ST-LINK enumeration failed.' }
$probePattern = '(?m)^\s*ST-LINK SN\s*:\s*' + [regex]::Escape($ProbeSerial) + '\s*$'
$board = @($probes -split '(?m)^ST-Link Probe \d+ :' | Where-Object { $_ -match $probePattern })
if ($board.Count -ne 1 -or $board[0] -notmatch '(?m)^\s*Board Name\s*:\s*NUCLEO-H7S3L8\s*$') {
    throw 'The specified probe does not identify a NUCLEO-H7S3L8.'
}

$target = @('port=SWD', "sn=$ProbeSerial", 'ap=1', 'freq=1000')
$artifacts = Join-Path $repo ('flash-backups/efls-tests/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $artifacts | Out-Null
$before = Join-Path $artifacts 'internal-before.bin'
$after = Join-Path $artifacts 'internal-after.bin'
$sector0 = Join-Path $artifacts 'sector0-before.bin'
"Artifacts: $artifacts"

function Read-Flash([string]$File) {
    & $programmer -c @target mode=HOTPLUG -u 0x08000000 0x10000 $File
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $File) -or
        (Get-Item -LiteralPath $File).Length -ne 65536) {
        throw "Could not read 64 KiB to $File."
    }
}

function Write-SectorZero([string]$File) {
    $argsToProgrammer = @('-c') + $target + @('mode=UR', '-d', $File)
    if ($File.EndsWith('.bin')) { $argsToProgrammer += '0x08000000' }
    $out = & $programmer @argsToProgrammer -v -rst
    $status = $LASTEXITCODE
    $out
    if ($status -ne 0 -or ($out -join ' ') -notmatch 'Download verified successfully') {
        throw "Flash verification failed for $File."
    }
}

Read-Flash $before
$bytes = [IO.File]::ReadAllBytes($before)
[IO.File]::WriteAllBytes($sector0, [byte[]]$bytes[0..8191])
$expectedHash = (Get-FileHash -LiteralPath $before).Hash

try {
    Write-SectorZero $elf
    $serverOptions = @{
        FilePath = $serverExe
        ArgumentList = @('-cp', ('"{0}"' -f (Split-Path $programmer)), '-d', '-m', '1', '-g',
                         '-p', "$GdbPort", '--frequency', '1000', '-i', $ProbeSerial)
        RedirectStandardOutput = Join-Path $artifacts 'gdb-server.log'
        RedirectStandardError = Join-Path $artifacts 'gdb-server.err'
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    $server = Start-Process @serverOptions
    try {
        $ready = $false
        for ($poll = 0; $poll -lt 50 -and !$server.HasExited; ++$poll) {
            if (Get-NetTCPConnection -LocalPort $GdbPort -OwningProcess $server.Id -State Listen -ErrorAction SilentlyContinue) {
                $ready = $true
                break
            }
            Start-Sleep -Milliseconds 100
        }
        if (!$ready) { throw 'ST-LINK GDB Server did not listen. See gdb-server.log.' }

        $gdbLog = Join-Path $artifacts 'test.log'
        $gdbOptions = @{
            FilePath = $gdb
            ArgumentList = @('-nx', '-batch', '-ex', '"set tcp connect-timeout 5"', '-ex',
                             ('"target remote 127.0.0.1:{0}"' -f $GdbPort),
                             '-x', ('"{0}"' -f $commands), ('"{0}"' -f $elf))
            RedirectStandardOutput = $gdbLog
            RedirectStandardError = Join-Path $artifacts 'test.err'
            WindowStyle = 'Hidden'
            PassThru = $true
        }
        $client = Start-Process @gdbOptions
        try {
            if (!$client.WaitForExit(30000)) { throw 'The board test did not finish within 30 seconds.' }
            Get-Content -LiteralPath $gdbLog
            if ($client.ExitCode -ne 0) { throw 'Efls regression failed. See test.log and test.err.' }
        } finally {
            if (!$client.HasExited) { Stop-Process -Id $client.Id }
            $client.WaitForExit()
        }
    } finally {
        if (!$server.HasExited) { Stop-Process -Id $server.Id }
        $server.WaitForExit()
    }
} finally {
    Write-SectorZero $sector0
    Read-Flash $after
    if ((Get-FileHash -LiteralPath $after).Hash -cne $expectedHash) {
        throw "The original Flash content differs after the test. Keep the backup at $before."
    }
    "Original internal Flash restored and verified. SHA-256: $expectedHash"
}
