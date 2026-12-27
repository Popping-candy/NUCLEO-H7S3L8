param([Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference = 'Stop'
$tool = Join-Path $PSScriptRoot '../../tools/import-ecuc.ps1'
$original = Get-Content -LiteralPath "$Folder/BoardValues.arxml" -Raw
$trace = Get-Content -LiteralPath "$Folder/BoardValues.trace.json" -Raw | ConvertFrom-Json
if ((Get-FileHash "$Folder/BoardValues.arxml").Hash -ne $trace.arxmlSha256 -or
    (Get-FileHash "$Folder/Driver_Cfg.h").Hash -ne $trace.headerSha256) { throw 'ECUC trace mismatch' }
$test = Join-Path $Folder ('test-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $test | Out-Null
$source = Join-Path $test 'modified.arxml'
$dest = Join-Path $test 'result.json'
$period = ($trace.entries | Where-Object id -eq 'ECUC_Pwm_00124').value
$modified = $original.Replace("<VALUE>$period</VALUE>",'<VALUE>0.000251</VALUE>')
$modified = $modified -replace '(PwmDutycycleDefault</DEFINITION-REF>\s*<VALUE>)\d+', '${1}8192'
$modified = $modified -creplace '(SpiBaudrate</DEFINITION-REF>\s*<VALUE>)[^<]+', '${1}500000'
$modified = $modified -creplace '(SpiShiftClockIdleLevel</DEFINITION-REF>\s*<VALUE>)[^<]+', '${1}HIGH'
$modified = $modified -creplace '(SpiDataShiftEdge</DEFINITION-REF>\s*<VALUE>)[^<]+', '${1}LEADING'
$modified = $modified -creplace '(SpiDefaultData</DEFINITION-REF>\s*<VALUE>)[^<]+', '${1}90'
$modified | Set-Content -Encoding utf8 -LiteralPath $source
& $tool -InputFile $source -OutputFile $dest
$result = Get-Content -Raw -LiteralPath $dest | ConvertFrom-Json
if ($result.pwm.periodUs -ne 251 -or $result.pwm.duty -ne 8192) { throw 'Import failed' }
if ($result.spi.mode -ne 3 -or $result.spi.dividerCode -ne 6 -or $result.spi.fillByte -ne 90) { throw 'SPI import failed' }
node (Join-Path $PSScriptRoot '../../tools/configure-drivers.cjs') $dest "$test/Driver_Cfg.h"
if ($LASTEXITCODE) { throw 'Cannot generate header' }
$header = Get-Content -LiteralPath "$test/Driver_Cfg.h" -Raw
if ($header -notmatch 'BOARD_PWM_PERIOD 251U' -or $header -notmatch 'BOARD_PWM_DUTY 8192U') { throw 'Bad import units' }
$modified = $modified.Replace('0.000251','0.000252')
$modified | Set-Content -LiteralPath $source
$rejected = $false
try { & $tool $source $dest } catch { $rejected = $true }
if (!$rejected -or (Get-Content -Raw -LiteralPath $dest | ConvertFrom-Json).pwm.periodUs -ne 251) {
    throw 'Importer replaced an existing file'
}
foreach ($invalid in @(
    $modified.Replace('MEMIF_MODE_SLOW','MEMIF_MODE_FAST'),
    $modified.Replace('500000</VALUE>', '500001</VALUE>'),
    $modified.Replace('LEADING</VALUE>', 'BOTH</VALUE>'),
    $modified.Replace('/Bus/Job0</VALUE-REF>', '/Bus/Job1</VALUE-REF>'),
    (([regex]'90</VALUE>').Replace($modified,'91</VALUE>',1)),
    $modified.Replace('GPT_CH_MODE_CONTINUOUS','GPT_CH_MODE_ONESHOT'),
    $modified.Replace('PwmChannelId','PwmDutycycleDefault'),
    $modified.Replace('0.000252','0.0002521'),
    $modified.Replace('<AUTOSAR ','<!DOCTYPE AUTOSAR><AUTOSAR '),
    $modified.Replace('http://autosar.org/schema/r4.0','urn:unrecognized')
)) {
    $invalid | Set-Content -LiteralPath $source
    $rejected = $false
    try { & $tool $source "$test/invalid.json" } catch { $rejected = $true }
    if (!$rejected -or (Test-Path "$test/invalid.json")) { throw 'Malformed input accepted' }
}
'Verified ECUC trace, PWM and SPI round trip and eleven rejected imports'
