# Executa a migração automática das fontes Yarn 1.21.4 para Mojang Mappings 1.21.4.
# O submódulo upstream permanece intocado; a saída vai para ../ported-java.
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$MigrationProject = Join-Path $ProjectRoot "mapping-migration"
$Wrapper = Join-Path $ProjectRoot "gradlew.bat"
$InputDir = Join-Path $ProjectRoot "upstream/Radiance/src/main/java"
$OutputDir = Join-Path $ProjectRoot "ported-java"

foreach ($Path in @($MigrationProject, $Wrapper, $InputDir)) {
    if (-not (Test-Path $Path)) {
        throw "Caminho necessário não encontrado: $Path. Inicialize o submódulo Radiance com git submodule update --init."
    }
}

if (Test-Path $OutputDir) {
    throw "A pasta de saída já existe: $OutputDir. Faça backup ou renomeie-a antes de repetir a migração."
}

Write-Host "Migrando Yarn 1.21.4 para Mojang Mappings 1.21.4..."
Write-Host "Origem preservada: $InputDir"
Write-Host "Saída: $OutputDir"

& $Wrapper -p $MigrationProject migrateMappings --mappings "net.minecraft:mappings:1.21.4" --input $InputDir --output $OutputDir
if ($LASTEXITCODE -ne 0) {
    throw "A tarefa migrateMappings falhou com código $LASTEXITCODE."
}

$JavaFiles = @(Get-ChildItem -Path $OutputDir -Filter "*.java" -Recurse -File)
if ($JavaFiles.Count -eq 0) {
    throw "A migração terminou sem arquivos Java na saída; não use essa pasta no build."
}

Write-Host "Migração de mappings gerou $($JavaFiles.Count) arquivos Java."
Write-Host "Agora é necessário revisar e corrigir mixins/APIs para Minecraft 26.3."
