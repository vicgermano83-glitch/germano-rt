# Confere a toolchain 26.3, os commits upstream e os testes obrigatórios do port.
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Target = Get-Content (Join-Path $ProjectRoot "port-target.json") -Raw | ConvertFrom-Json
$Status = Get-Content (Join-Path $ProjectRoot "port-status.json") -Raw | ConvertFrom-Json
$BuildFile = Get-Content (Join-Path $ProjectRoot "build.gradle") -Raw

$Properties = @{}
Get-Content (Join-Path $ProjectRoot "gradle.properties") | ForEach-Object {
    if ($_ -match '^\s*([^#][^=]+?)\s*=\s*(.*?)\s*$') {
        $Properties[$matches[1].Trim()] = $matches[2].Trim()
    }
}

$Expected = @{
    minecraft_version = [string]$Target.target.minecraft
    loader_version = [string]$Target.toolchain.loader_version
    loom_version = [string]$Target.toolchain.loom_version
    fabric_version = [string]$Target.toolchain.fabric_api_version
}
foreach ($Name in $Expected.Keys) {
    if ($Properties[$Name] -ne $Expected[$Name]) {
        throw "gradle.properties: $Name deveria ser '$($Expected[$Name])', mas está '$($Properties[$Name])'."
    }
}

if ($BuildFile -notmatch "net\.fabricmc\.fabric-loom" -or $BuildFile -match "net\.fabricmc:yarn:|remapJar|remapSourcesJar") {
    throw "build.gradle não corresponde ao fluxo não-remapeador de Fabric 26.3."
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw "Git não encontrado no PATH."
}

$Pins = @(
    [pscustomobject]@{ Name = "Radiance"; Path = Join-Path $ProjectRoot "upstream/Radiance"; Commit = [string]$Target.upstream_pins.radiance.commit },
    [pscustomobject]@{ Name = "MCVR"; Path = Join-Path $ProjectRoot "upstream/MCVR"; Commit = [string]$Target.upstream_pins.mcvr.commit },
    [pscustomobject]@{ Name = "Shaderpack-Advanced"; Path = Join-Path $ProjectRoot "upstream/Shaderpack-Advanced"; Commit = [string]$Target.upstream_pins.shaderpack_advanced.commit }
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
        throw "$($Pin.Name) está em $Head, mas o manifesto fixa $($Pin.Commit)."
    }
}

$Pending = @($Status.checks.PSObject.Properties | Where-Object { $_.Value -ne $true } | ForEach-Object { $_.Name })
Write-Host "Germano RTX: Minecraft $($Target.target.minecraft) / Fabric"
Write-Host "Java $($Target.toolchain.java), Gradle $($Target.toolchain.gradle), Loader $($Target.toolchain.loader_version)"
Write-Host "Commits upstream validados."

if ($Pending.Count -gt 0) {
    Write-Host "[PORT AINDA INCOMPLETO] $($Pending -join ', ')" -ForegroundColor Yellow
    exit 2
}
Write-Host "Matriz de port concluída. Execute o teste de jogo antes de distribuir o JAR."
