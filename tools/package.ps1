param([string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles'))
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$originalPath = $env:Path
Push-Location $repo
try {
    $env:Path = "$Bundles/cmake/4.4.0+st.1/bin;$Bundles/ninja/1.13.2+st.1/bin;$Bundles/gnu-tools-for-stm32/14.3.1+st.2/bin;$originalPath"
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $root = Join-Path $repo "build/packages/$stamp"
    $stage = Join-Path $root 'H7Drivers'
    New-Item -ItemType Directory -Path $stage | Out-Null
    node --test tests/config/docs.test.cjs tests/boot/pack.test.cjs tests/config/profile.test.cjs tests/config/ecuc.test.cjs tests/config/trace.test.cjs tests/sdk/memmap.test.cjs tests/config/stack.test.cjs tests/sdk/evidence.test.cjs
    if ($LASTEXITCODE) { throw 'Host tests failed' }
    $baseline = Get-Content docs/drivers/baseline.json -Raw | ConvertFrom-Json -AsHashtable
    $audit = @()
    New-Item -ItemType Directory -Path "$stage/stack" | Out-Null
    foreach ($preset in 'Release','Debug','Hboot1','AppA','EflsBoardTest','FlsBoardTest','McalBoardTest','WdgBoardTest') {
        $dir = Join-Path $root $preset
        cmake --preset $preset -B $dir -DSTACK_ANALYSIS=ON
        if ($LASTEXITCODE) { throw "Configure failed $preset" }
        cmake --build $dir
        if ($LASTEXITCODE) { throw "Build failed $preset" }
        $elf = (Get-ChildItem "$dir/*.elf").FullName
        arm-none-eabi-size $elf
        if ($LASTEXITCODE) { throw "Invalid ELF $preset" }
        node tools/stack-report.cjs $dir $elf "$stage/stack/$preset.json"
        if ($LASTEXITCODE) { throw "Stack analysis failed: $preset" }
        node tools/audit-memory.cjs $elf
        if ($LASTEXITCODE) { throw "Layout mismatch: $preset" }
        $loads = @(arm-none-eabi-readelf -lW $elf | Select-String "^\s+LOAD\s")
        if ($LASTEXITCODE -or !$loads.Count -or ($loads -match "\sRWE\s")) { throw "Invalid LOAD flags: $preset" }
        $frames = @(Get-ChildItem "$dir/CMakeFiles/H7Drivers.dir" -Recurse -Filter *.su |
            ForEach-Object { Get-Content -LiteralPath $_.FullName } | ForEach-Object {
                $symbol, $bytes, $kind = $_ -split "\t"
                if ($kind -notmatch "^static(,|$)" -or $bytes -notmatch "^\d+$") { throw "Review stack frame: $_" }
                [pscustomobject]@{ Symbol = ($symbol -split ":")[-1]; Bytes = [int]$bytes }
            })
        if (!$frames.Count) { throw "Missing driver stack evidence: $preset" }
        $peak = $frames | Sort-Object Bytes -Descending | Select-Object -First 1
        if ($preset -eq 'AppA') {
            node tools/pack-image.cjs $elf "$dir/audit.bin" --payload-only
        } else {
            arm-none-eabi-objcopy -O binary $elf "$dir/audit.bin"
        }
        if ($LASTEXITCODE) { throw "Cannot export image bytes: $preset" }
        $digest = (Get-FileHash "$dir/audit.bin").Hash
        $match = if ($baseline.images.ContainsKey($preset)) { $digest -eq $baseline.images[$preset].sha256 } else { "untested" }
        $audit += [pscustomobject]@{ Preset = $preset; LoadSegments = $loads.Count; DriverFrames = $frames.Count
            LargestFrame = $peak.Symbol; Bytes = $peak.Bytes; ImageSha256 = $digest; MatchesBoardImage = $match }
        if ($preset -in 'Release','Hboot1','AppA') {
            $dest = New-Item -ItemType Directory -Path "$stage/images/$preset"
            Copy-Item "$dir/*.elf","$dir/*.map" -Destination $dest.FullName
            if ($preset -eq 'AppA') { Copy-Item "$dir/AppA.slot.bin" -Destination $dest.FullName }
        }
    }
    $audit | Export-Csv -Encoding utf8 "$stage/build-audit.csv"
    cmake --install "$root/Release" --prefix $stage
    if ($LASTEXITCODE) { throw 'Install failed' }
    & .\tests\config\ecuc.ps1 -Folder "$root/Release/generated"
    $hashes = @{}
    foreach ($item in $audit) { $hashes[$item.Preset] = $item.ImageSha256 }
    $hashes | ConvertTo-Json | Set-Content "$root/payloads.json" -Encoding utf8
    node tools/requirements.cjs "$root/payloads.json" "$stage/config/Requirements.trace.json"
    if ($LASTEXITCODE) { throw 'Trace export failed' }
    $headers = Get-ChildItem "$stage/include/*.h" -Exclude MemMap.h | ForEach-Object { '#include "' + $_.Name + '"' }
    $headers | Set-Content "$root/headers.c" -Encoding ascii
    arm-none-eabi-gcc -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb -std=c11 -Wall -Werror -I "$stage/include" -fsyntax-only "$root/headers.c"
    if ($LASTEXITCODE) { throw 'Public header smoke test failed' }
    foreach ($directive in $headers) {
        @($directive,'typedef int HeaderProbe;') | Set-Content "$root/headers.c" -Encoding ascii
        arm-none-eabi-gcc -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb -std=c11 -Wall -Wextra -Wpedantic -Werror -I "$stage/include" -fsyntax-only "$root/headers.c"
        if ($LASTEXITCODE) { throw "Standalone public header failed $directive" }
    }
    "Verified $($headers.Count) public headers separately"
    $inputs = @('App','Board','Drivers','Hboot1','Inc','Src','cmake','ld','tools','tests','docs',
                'CMakeLists.txt','CMakePresets.json','stm32h7sxx8_flash.ld','README.md')
    Copy-Item -LiteralPath $inputs -Destination $stage -Recurse
    $rows = Get-ChildItem $stage -File -Recurse | Sort-Object FullName | ForEach-Object {
        $file = $_.FullName.Substring($stage.Length+1).Replace('\','/')
        ((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash + '  ' + $file)
    }
    $rows | Set-Content "$stage/SHA256SUMS" -Encoding ascii
    $output = Join-Path $root 'H7Drivers.zip'
    [IO.Compression.ZipFile]::CreateFromDirectory($stage,$output)
    "Package: $output"
    Get-FileHash -LiteralPath $output
} finally {
    $env:Path = $originalPath
    Pop-Location
}
