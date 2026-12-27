param(
    [Parameter(Mandatory)][string]$InputFile,
    [Parameter(Mandatory)][string]$OutputFile,
    [string]$BaseConfig = (Join-Path $PSScriptRoot '../Board/DriverConfig.json')
)
$ErrorActionPreference = 'Stop'
# The project supports exactly the exported subset and its editable PWM and SPI values.
function Read-BoardXml([string]$File) {
    $settings = [System.Xml.XmlReaderSettings]::new()
    $settings.DtdProcessing = [System.Xml.DtdProcessing]::Prohibit
    $settings.XmlResolver = $null
    $settings.MaxCharactersInDocument = 131072
    $settings.IgnoreWhitespace = $true
    $filePath = (Resolve-Path -LiteralPath $File).Path
    $stream = [IO.File]::OpenRead($filePath)
    try {
        $reader = [Xml.XmlReader]::Create($stream,$settings)
        try {
            $doc = [Xml.XmlDocument]::new()
            $doc.XmlResolver = $null
            $doc.Load($reader)
            return $doc
        } finally { $reader.Dispose() }
    } finally { $stream.Dispose() }
}

function Get-BoardNumber([Xml.XmlDocument]$Document, [string]$Field, [string]$Pattern) {
    $ns = [Xml.XmlNamespaceManager]::new($Document.NameTable)
    $ns.AddNamespace('a','http://autosar.org/schema/r4.0')
    $def = "/AUTOSAR/EcucDefs/Pwm/PwmChannelConfigSet/PwmChannel/$Field"
    $nodes = $Document.SelectNodes("//a:ECUC-NUMERICAL-PARAM-VALUE[a:DEFINITION-REF='$def']/a:VALUE",$ns)
    if ($nodes.Count -ne 1 -or $nodes.Item(0).InnerText -cnotmatch $Pattern) {
        throw "Missing, duplicate or invalid $Field"
    }
    return [decimal]::Parse($nodes.Item(0).InnerText,[Globalization.CultureInfo]::InvariantCulture)
}

$doc = Read-BoardXml $InputFile
$config = Get-Content -Raw -Encoding utf8 -LiteralPath $BaseConfig | ConvertFrom-Json
$config.pwm.periodUs = [int]((Get-BoardNumber $doc 'PwmPeriodDefault' '^0\.[0-9]{6}$') * 1000000)
$config.pwm.duty = [int](Get-BoardNumber $doc 'PwmDutycycleDefault' '^[0-9]{1,5}$')
function Get-SpiValue([string]$Container, [string]$Field, [string]$Pattern, [int]$Count=1) {
    $ns = [Xml.XmlNamespaceManager]::new($doc.NameTable)
    $ns.AddNamespace('a','http://autosar.org/schema/r4.0')
    $def = "/AUTOSAR/EcucDefs/Spi/SpiDriver/$Container/$Field"
    $nodes = $doc.SelectNodes("//a:DEFINITION-REF[text()='$def']/../a:VALUE",$ns)
    if ($nodes.Count -ne $Count) { throw "Expected $Count values for $Field" }
    $value = $nodes.Item(0).InnerText
    foreach ($item in $nodes) {
        if ($item.InnerText -cne $value -or $item.InnerText -cnotmatch $Pattern) { throw "Invalid or inconsistent $Field" }
    }
    return $value
}

$baud = [int](Get-SpiValue SpiExternalDevice SpiBaudrate '^[1-9][0-9]{5,7}$')
$divider = [array]::IndexOf([int[]]@(32000000,16000000,8000000,4000000,2000000,1000000,500000,250000),$baud)
if ($divider -lt 0) { throw 'Unsupported SPI divider' }
$idle = Get-SpiValue SpiExternalDevice SpiShiftClockIdleLevel '^(HIGH|LOW)$'
$shift = Get-SpiValue SpiExternalDevice SpiDataShiftEdge '^(LEADING|TRAILING)$'
$config.spi.dividerCode = $divider
$config.spi.mode = 2 * [int]($idle -ceq 'HIGH') + [int]($shift -ceq 'LEADING')
$config.spi.fillByte = [int](Get-SpiValue SpiChannel SpiDefaultData '^[0-9]{1,3}$' 2)
$json = ($config | ConvertTo-Json -Depth 10) + [char]10
$temp = [IO.Directory]::CreateTempSubdirectory('H7Drivers-')
try {
    $candidate = Join-Path $temp.FullName 'candidate.json'
    [IO.File]::WriteAllText($candidate,$json)
    node (Join-Path $PSScriptRoot 'ecuc.cjs') $candidate $temp.FullName
    if ($LASTEXITCODE) { throw 'Board validation failed' }
    $expected = Read-BoardXml (Join-Path $temp.FullName 'BoardValues.arxml')
    if ($expected.OuterXml -cne $doc.OuterXml) { throw 'Unsupported change outside the project ECUC subset' }
    $out = [IO.File]::Open($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile),
        [IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes($json)
        $out.Write($bytes,0,$bytes.Length)
    } finally { $out.Dispose() }
} finally {
    foreach ($name in 'candidate.json','BoardValues.arxml','BoardValues.trace.json') {
        $item = Join-Path $temp.FullName $name
        if (Test-Path -LiteralPath $item) { Remove-Item -LiteralPath $item }
    }
    $temp.Delete()
}
