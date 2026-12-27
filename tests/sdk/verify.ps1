param(
    [Parameter(Mandatory)][string]$Archive,
    [switch]$RequireBoardBaseline,
    [string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles')
)
$ErrorActionPreference = 'Stop'
$originalPath = $env:Path
$archiveFile = (Resolve-Path -LiteralPath $Archive).Path
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$work = Join-Path $repo ('build/sdk-test/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
if (Test-Path -LiteralPath $work) { throw 'Test directory already exists' }
[IO.Compression.ZipFile]::ExtractToDirectory($archiveFile,$work)
Push-Location $work
try {
    $env:Path = "$Bundles/cmake/4.4.0+st.1/bin;$Bundles/ninja/1.13.2+st.1/bin;$Bundles/gnu-tools-for-stm32/14.3.1+st.2/bin;$originalPath"
    $files = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($entry in Get-ChildItem -LiteralPath $work -Recurse -Force -File) {
        $local = [IO.Path]::GetRelativePath($work,$entry.FullName).Replace('\','/')
        if ($local -cne 'SHA256SUMS') { [void]$files.Add($local) }
    }
    $count = $files.Count
    foreach ($line in Get-Content -LiteralPath 'SHA256SUMS') {
        if ($line -cnotmatch '^([A-F0-9]{64})  (.+)$') { throw 'Malformed manifest' }
        $hash = $Matches[1]
        $name = $Matches[2]
        if (!$files.Remove($name)) { throw "Duplicate or unknown manifest path: $name" }
        if ((Get-FileHash -LiteralPath $name).Hash -cne $hash) { throw "Mismatch: $name" }
    }
    if ($count -eq 0 -or $files.Count -ne 0) { throw 'Incomplete manifest' }
    "SHA-256 verified for $count files"
    # Older source archives predate the documentation check.
    if (Test-Path -LiteralPath 'tests/config/docs.test.cjs') {
        node --test tests/config/docs.test.cjs
        if ($LASTEXITCODE) { throw 'Broken SDK documentation link' }
    }
    $presets = @('Debug','Release','Hboot1','AppA','EflsBoardTest','FlsBoardTest','McalBoardTest','WdgBoardTest')
    $audits = @(Import-Csv -LiteralPath 'build-audit.csv')
    if ($audits.Count -ne $presets.Count) { throw 'Unexpected audit count' }
    foreach ($preset in $presets) {
        $row = @($audits | Where-Object Preset -CEQ $preset)
        if ($row.Count -ne 1 -or [int]$row[0].DriverFrames -lt 1 -or [int]$row[0].LoadSegments -lt 1) {
            throw "Missing or ambiguous audit: $preset"
        }
        $stack = Get-Content "stack/$preset.json" -Raw | ConvertFrom-Json
        if (!$stack.roots.main -or !$stack.budget -or !$stack.mainWithOneException -or
            $stack.mainWithOneException -gt $stack.budget) { throw "Missing or excessive stack estimate: $preset" }
        if ($preset -eq 'McalBoardTest') {
            foreach ($root in @($stack.roots.main,$stack.roots.SPI1_IRQHandler)) {
                if (!$root -or ($root.unresolved -match '__indirect_call')) { throw 'Unbound MCAL callbacks' }
            }
        }
        if ($RequireBoardBaseline) {
            $expected = if ($preset -in 'Debug','FlsBoardTest') { 'untested' } else { 'True' }
            if ($row[0].MatchesBoardImage -cne $expected) { throw "Board audit mismatch: $preset" }
        }
    }
    'Verified eight image audits and MCAL callback bindings'
    foreach ($item in 'Release/NUCLEO-H7S3L8','Hboot1/Hboot1','AppA/AppA') {
        $preset = $item.Split('/')[0]
        cmake --preset $preset
        if ($LASTEXITCODE) { throw "Configure failed: $preset" }
        cmake --build --preset $preset
        if ($LASTEXITCODE) { throw "Rebuild failed: $preset" }
        foreach ($source in 'images','build') {
            arm-none-eabi-objcopy -O binary "$source/$item.elf" "build/$source.bin"
            if ($LASTEXITCODE) { throw "Cannot read $source/$item.elf" }
        }
        if ((Get-FileHash build/images.bin).Hash -ne (Get-FileHash build/build.bin).Hash) {
            throw "Firmware byte mismatch: $preset"
        }
        "Verified rebuilt image $preset"
    }
    if ((Get-FileHash images/AppA/AppA.slot.bin).Hash -ne (Get-FileHash build/AppA/AppA.slot.bin).Hash) {
        throw 'Slot mismatch'
    }

    $hashes = @{}
    foreach ($item in $audits) { $hashes[$item.Preset] = $item.ImageSha256 }
    $hashes | ConvertTo-Json | Set-Content build/payloads.json -Encoding utf8
    node tools/requirements.cjs build/payloads.json build/rebuilt-trace.json
    if ($LASTEXITCODE -or (Get-FileHash build/rebuilt-trace.json).Hash -ne (Get-FileHash config/Requirements.trace.json).Hash) {
        throw 'Trace does not match the source and audit'
    }
    if ($RequireBoardBaseline) {
        $evidence = Get-Content docs/drivers/baseline.json -Raw | ConvertFrom-Json -AsHashtable
        foreach ($item in $audits) {
            if ($evidence.images.ContainsKey($item.Preset) -and $item.ImageSha256 -cne $evidence.images[$item.Preset].sha256) {
                throw "Audit digest differs from board evidence: $($item.Preset)"
            }
        }
    }
    foreach ($name in 'BoardValues.arxml','BoardValues.trace.json') {
        if ((Get-FileHash "config/$name").Hash -ne (Get-FileHash "build/Release/generated/$name").Hash) {
            throw "ECUC rebuild differs: $name"
        }
    }
    & .\tests\config\ecuc.ps1 -Folder 'build/Release/generated'
    $flags = @('-mcpu=cortex-m7','-mfpu=fpv5-d16','-mfloat-abi=hard','-mthumb','-Wall','-Werror','-Os','-std=c11')
    $manual = Get-Content docs/drivers/manual.md -Raw
    $examples = [regex]::Matches($manual, '(?ms)^\x60{3}c\r?\n(.*?)^\x60{3}[ \t]*\r?$')
    if ($examples.Count -lt 5) { throw "Manual examples missing" }
    foreach ($example in $examples) {
        $example.Groups[1].Value | Set-Content build/example.c -Encoding utf8
        arm-none-eabi-gcc @flags -Wextra -Wpedantic -I include -c build/example.c -o build/example.o
        if ($LASTEXITCODE) { throw "User manual does not compile" }
    }
    "Verified $($examples.Count) C examples against the SDK"
    foreach ($file in 'Src/main','Board/NucleoDemo') {
        $name = Split-Path -Leaf $file
        arm-none-eabi-gcc @flags -I include -I Board -c "$file.c" -o "build/$name.o"
        if ($LASTEXITCODE) { throw "SDK compile failed: $file" }
    }
    $obj = 'build/Release/CMakeFiles/NUCLEO-H7S3L8.dir/Src'
    $argsToLink = @('-T','build/Release/image.ld','--specs=nosys.specs',
                    "$obj/startup_stm32h7sxx.S.obj","$obj/FaultEntry.S.obj","$obj/syscall.c.obj","$obj/sysmem.c.obj",
                    'build/main.o','build/NucleoDemo.o','-Wl,--whole-archive','lib/libH7Drivers.a',
                    '-Wl,--no-whole-archive','-Wl,-z,max-page-size=8,-z,separate-code','-Wl,-Map=build/all.map',
                    '-o','build/all.elf')
    arm-none-eabi-gcc @flags @argsToLink
    if ($LASTEXITCODE) { throw 'Whole-archive link failed' }
    node tools/audit-memory.cjs build/all.elf
    if ($LASTEXITCODE) { throw "Invalid memory map" }
    $flags = arm-none-eabi-readelf -lW build/all.elf
    if ($LASTEXITCODE -or ($flags -match "^\s+LOAD.*\sRWE\s")) { throw "Invalid whole-archive permissions" }
    $undefined = arm-none-eabi-nm -u build/all.elf
    if ($LASTEXITCODE -or $undefined) { throw "Unresolved symbols: $undefined" }
    arm-none-eabi-size build/all.elf
    if ($RequireBoardBaseline) {
        & .\tests\sdk\baseline.ps1 -Bundles $Bundles
    }
    "SDK test passed in $work"
} finally {
    $env:Path = $originalPath
    Pop-Location
}
