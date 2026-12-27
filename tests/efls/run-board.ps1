param(
    [switch]$RestoreFlash,
    [Parameter(Mandatory)]
    [ValidatePattern('^[0-9A-Fa-f]+$')]
    [string]$ProbeSerial,

    [string]$Bundles = (Join-Path $env:LOCALAPPDATA 'stm32cube/bundles'),

    [ValidateRange(1024, 65535)]
    [int]$GdbPort = 61237
)

& (Join-Path $PSScriptRoot '../run-board.ps1') -Suite efls @PSBoundParameters
