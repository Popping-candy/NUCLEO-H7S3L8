param(
    [string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles')
)
# Rebuild the nine images in the board report. Does not access the probe.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$originalPath = $env:Path
Push-Location $root
try {
    $env:Path = "$Bundles/cmake/4.4.0+st.1/bin;$Bundles/ninja/1.13.2+st.1/bin;$Bundles/gnu-tools-for-stm32/14.3.1+st.2/bin;$originalPath"
    node tools/board-evidence.cjs --check docs/drivers/baseline.json
    if ($LASTEXITCODE) { throw 'Missing or invalid board evidence' }
    $baseline = Get-Content -LiteralPath docs/drivers/baseline.json -Raw | ConvertFrom-Json -AsHashtable
    $work = Join-Path $root ('build/board-baseline/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    $images = @('Release','Hboot1','AppA','McalBoardTest','EflsBoardTest','WdgBoardTest',
                'DetBoardTest','FaultBoardTest','XipGuard')
    if ($baseline.images.Count -ne $images.Count) { throw 'Baseline image list changed.' }
    foreach ($name in $images) {
        $expected = $baseline.images[$name]
        if (!$expected) { throw "Missing baseline: $name" }
        $preset = $name
        $extra = @()
        switch ($name) {
            'DetBoardTest' { $preset = 'McalBoardTest'; $extra = @('-DDET_STOP_ON_ERROR=ON') }
            'FaultBoardTest' { $preset = 'Release'; $extra = @('-DFAULT_BOARD_TEST=ON') }
            'XipGuard' { $preset = 'AppA'; $extra = @('-DXIP_GUARD_TEST=ON') }
        }
        $dir = Join-Path $work $name
        cmake --preset $preset -B $dir @extra
        if ($LASTEXITCODE) { throw "Configure failed: $name" }
        cmake --build $dir
        if ($LASTEXITCODE) { throw "Build failed: $name" }
        $elf = @(Get-ChildItem "$dir/*.elf")
        if ($elf.Count -ne 1) { throw "Expected one ELF: $name" }
        node tools/audit-memory.cjs $elf[0].FullName
        if ($LASTEXITCODE) { throw "Memory audit failed: $name" }
        $bin = Join-Path $dir 'image.bin'
        if ($name -in 'AppA','XipGuard') {
            node tools/pack-image.cjs $elf[0].FullName $bin --payload-only
        } else {
            arm-none-eabi-objcopy -O binary $elf[0].FullName $bin
        }
        if ($LASTEXITCODE -or (Get-Item $bin).Length -ne $expected.bytes -or
            (Get-FileHash $bin).Hash -ne $expected.sha256) {
            throw "Board evidence does not apply to this image: $name"
        }
        if ($name -in 'AppA','XipGuard' -and
            (Get-FileHash "$dir/AppA.slot.bin").Hash -ne $expected.slotSha256) {
            throw "Slot differs from board evidence: $name"
        }
        "Matched board baseline: $name"
    }
} finally {
    $env:Path = $originalPath
    Pop-Location
}
