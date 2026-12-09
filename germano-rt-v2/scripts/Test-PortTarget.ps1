# Verifica se a fonte upstream já foi portada para o alvo do Germano RTX.
# Este script falha intencionalmente enquanto o Java upstream ainda for 1.21.4.
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Target = Get-Content (Join-Path $ProjectRoot "port-target.json") -Raw | ConvertFrom-Json
$RadianceRoot = Join-Path $ProjectRoot "upstream/Radiance"
$McvrRoot = Join-Path $ProjectRoot "upstream/MCVR"
$ShaderRoot = Join-Path $ProjectRoot "upstream/Shaderpack-Advanced"

foreach ($Path in @($RadianceRoot, $McvrRoot, $ShaderRoot)) {
    if (-not (Test-Path $Path)) {
        throw "Submódulo ausente: $Path. Execute: git submodule update --init --recursive"
    }
}

$PropertiesFile = Join-Path $RadianceRoot "gradle.properties"
if (-not (Test-Path $PropertiesFile)) {
    throw "Não encontrei gradle.properties em $RadianceRoot"
}

$VersionLine = Get-Content $PropertiesFile | Where-Object { $_ -match '^\s*minecraft_version\s*=' } | Select-Object -First 1
if (-not $VersionLine) {
    throw "Não foi possível ler minecraft_version em $PropertiesFile"
}

$SourceVersion = ($VersionLine -split '=', 2)[1].Trim()
$TargetVersion = [string]$Target.target.minecraft

Write-Host "Germano RTX target : Minecraft $TargetVersion / $($Target.target.loader)"
Write-Host "Radiance source    : Minecraft $SourceVersion"

if ($SourceVersion -ne $TargetVersion) {
    Write-Error "BUILD BLOQUEADO: a fonte Java upstream ainda aponta para Minecraft $SourceVersion. A porta para $TargetVersion precisa ser concluída antes de gerar um JAR."
    exit 2
}

Write-Host "Compatibilidade de versão confirmada. Isso ainda não substitui os testes de mixins, JNI, DLL e renderização."
