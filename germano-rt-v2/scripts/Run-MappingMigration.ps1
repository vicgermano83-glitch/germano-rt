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
$OriginalTweaker = Join-Path $ProjectRoot "upstream/Radiance/src/main/resources/radiance.accesswidener"
$MigrationTweaker = Join-Path $MigrationProject "radiance.accesswidener"

foreach ($Path in @($MigrationProject, $Wrapper, $InputDir, $OriginalTweaker)) {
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

Copy-Item -LiteralPath $OriginalTweaker -Destination $MigrationTweaker -Force

& $Wrapper -p $MigrationProject migrateMappings --mappings "net.minecraft:mappings:1.21.4" --input $InputDir --output $OutputDir
if ($LASTEXITCODE -ne 0) {
    throw "A tarefa migrateMappings falhou com código $LASTEXITCODE."
}

$JavaFiles = @(Get-ChildItem -Path $OutputDir -Filter "*.java" -Recurse -File)
if ($JavaFiles.Count -eq 0) {
    throw "A migração terminou sem arquivos Java na saída; não use essa pasta no build."
}

$ConvertedTweaker = Join-Path $MigrationProject "germano_rtx.classtweaker"
Copy-Item -LiteralPath $OriginalTweaker -Destination $MigrationTweaker -Force
& $Wrapper -p $MigrationProject migrateClassTweakerMappings --mappings "net.minecraft:mappings:1.21.4" --input $MigrationTweaker --output $ConvertedTweaker
if ($LASTEXITCODE -ne 0) {
    throw "A migração do class tweaker falhou com código $LASTEXITCODE."
}
$Header = (Get-Content -Path $ConvertedTweaker -TotalCount 1).Trim()
if ($Header -eq "classTweaker v1 named") {
    # Loom maps the entries to the requested Mojang names, but currently
    # leaves the generated header as "named". Minecraft 26.1+ uses "official".
    $TweakerText = [System.IO.File]::ReadAllText($ConvertedTweaker)
    $TweakerText = [System.Text.RegularExpressions.Regex]::Replace(
        $TweakerText,
        '^classTweaker v1 named(?=\r?$)',
        'classTweaker v1 official',
        [System.Text.RegularExpressions.RegexOptions]::Multiline
    )
    [System.IO.File]::WriteAllText(
        $ConvertedTweaker,
        $TweakerText,
        [System.Text.UTF8Encoding]::new($false)
    )
    $Header = (Get-Content -Path $ConvertedTweaker -TotalCount 1).Trim()
}
if ($Header -ne "classTweaker v1 official") {
    throw "Cabeçalho de class tweaker inesperado: '$Header'. Esperado: 'classTweaker v1 official'."
}
$ResourceTweaker = Join-Path $ProjectRoot "src/main/resources/germano_rtx.classtweaker"
Copy-Item -LiteralPath $ConvertedTweaker -Destination $ResourceTweaker -Force

$Override = Join-Path $ProjectRoot "src/porting-overrides/ModSupport.java"
$OverrideTarget = Join-Path $OutputDir "com/radiance/client/mod_support/ModSupport.java"
if (-not (Test-Path $Override)) {
    throw "Override de compatibilidade ausente: $Override"
}
Copy-Item -LiteralPath $Override -Destination $OverrideTarget -Force

Write-Host "Migração de mappings gerou $($JavaFiles.Count) arquivos Java."
Write-Host "Class tweaker convertido: $ResourceTweaker"
Write-Host "Override 26.3 aplicado: $OverrideTarget"
Write-Host "Agora é necessário revisar e corrigir mixins/APIs para Minecraft 26.3."
