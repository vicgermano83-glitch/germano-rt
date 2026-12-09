# Verifica se a fonte upstream já foi portada para o alvo do Germano RTX.
# A verificação bloqueia builds quando versão ou commits não correspondem ao manifesto.
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Target = Get-Content (Join-Path $ProjectRoot "port-target.json") -Raw | ConvertFrom-Json

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw "Git não encontrado no PATH."
}

$Pins = @(
    [pscustomobject]@{
        Name = "Radiance"
        Path = Join-Path $ProjectRoot "upstream/Radiance"
        Commit = [string]$Target.upstream_pins.radiance.commit
    },
    [pscustomobject]@{
        Name = "MCVR"
        Path = Join-Path $ProjectRoot "upstream/MCVR"
        Commit = [string]$Target.upstream_pins.mcvr.commit
    },
    [pscustomobject]@{
        Name = "Shaderpack-Advanced"
        Path = Join-Path $ProjectRoot "upstream/Shaderpack-Advanced"
        Commit = [string]$Target.upstream_pins.shaderpack_advanced.commit
    }
)

foreach ($Pin in $Pins) {
    if (-not (Test-Path $Pin.Path)) {
        throw "Submódulo ausente: $($Pin.Path). Execute: git submodule update --init --recursive"
    }

    $Head = (& git -C $Pin.Path rev-parse HEAD 2>$null).Trim()
    if ($LASTEXITCODE -ne 0) {
        throw "Não foi possível ler o commit de $($Pin.Name). Inicialize os submódulos Git."
    }

    if ($Head -ne $Pin.Commit) {
        throw "$($Pin.Name) está em $Head, mas o manifesto fixa $($Pin.Commit). Não atualize upstream sem revisar o port."
    }
}

$PropertiesFile = Join-Path $Pins[0].Path "gradle.properties"
if (-not (Test-Path $PropertiesFile)) {
    throw "Não encontrei gradle.properties em $PropertiesFile"
}

$VersionLine = Get-Content $PropertiesFile |
    Where-Object { $_ -match '^\s*minecraft_version\s*=' } |
    Select-Object -First 1

if (-not $VersionLine) {
    throw "Não foi possível ler minecraft_version em $PropertiesFile"
}

$SourceVersion = ($VersionLine -split '=', 2)[1].Trim()
$TargetVersion = [string]$Target.target.minecraft

Write-Host "Germano RTX target : Minecraft $TargetVersion / $($Target.target.loader)"
Write-Host "Radiance source    : Minecraft $SourceVersion"
Write-Host "Upstream pins      : validados"

if ($SourceVersion -ne $TargetVersion) {
    Write-Host "[BLOQUEADO] A fonte Java upstream ainda aponta para Minecraft $SourceVersion." -ForegroundColor Yellow
    Write-Host "A porta para $TargetVersion precisa ser concluída antes de gerar um JAR." -ForegroundColor Yellow
    exit 2
}

Write-Host "Versão Minecraft confirmada. Ainda faltam validar mixins, JNI, DLL e renderização em jogo."
