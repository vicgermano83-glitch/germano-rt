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
$NormalizedHeader = [System.Text.RegularExpressions.Regex]::Replace($Header, '\s+', ' ').Trim()
if ($NormalizedHeader -eq "accessWidener v2 named") {
    # Loom remaps the entries to Mojang names but preserves the legacy AW v2 format.
    # These rules are accessible class/method/field entries, whose syntax is
    # identical in Class Tweaker v1; convert the complete header after remapping.
    $TweakerText = [System.IO.File]::ReadAllText($ConvertedTweaker)
    $NewHeader = 'classTweaker' + [char]9 + 'v1' + [char]9 + 'official'
    $TweakerText = [System.Text.RegularExpressions.Regex]::Replace(
        $TweakerText,
        '\AaccessWidener[\t ]+v2[\t ]+named(?=\r?$)',
        $NewHeader
    )
    [System.IO.File]::WriteAllText(
        $ConvertedTweaker,
        $TweakerText,
        [System.Text.UTF8Encoding]::new($false)
    )
    $Header = (Get-Content -Path $ConvertedTweaker -TotalCount 1).Trim()
    $NormalizedHeader = [System.Text.RegularExpressions.Regex]::Replace($Header, '\s+', ' ').Trim()
}
if ($NormalizedHeader -ne "classTweaker v1 official") {
    throw "Cabeçalho de class tweaker inesperado: '$Header'. Esperado: 'classTweaker v1 official'."
}
$TweakerLines = @(Get-Content -Path $ConvertedTweaker | Select-Object -Skip 1)
foreach ($Line in $TweakerLines) {
    if (-not [string]::IsNullOrWhiteSpace($Line) -and $Line -notmatch '^\s*accessible\s+(class|method|field)\s+') {
        throw "Diretiva não validada na conversão do class tweaker: '$Line'."
    }
}
$ResourceTweaker = Join-Path $ProjectRoot "src/main/resources/germano_rtx.classtweaker"
Copy-Item -LiteralPath $ConvertedTweaker -Destination $ResourceTweaker -Force

$Override = Join-Path $ProjectRoot "src/porting-overrides/ModSupport.java"
$OverrideTarget = Join-Path $OutputDir "com/radiance/client/mod_support/ModSupport.java"
if (-not (Test-Path $Override)) {
    throw "Override de compatibilidade ausente: $Override"
}
Copy-Item -LiteralPath $Override -Destination $OverrideTarget -Force

$BlockTintOverrides = @(
    @{
        Source = "src/porting-overrides/BlockColorEmissionProvider.java"
        Target = "com/radiance/client/util/BlockColorEmissionProvider.java"
    },
    @{
        Source = "src/porting-overrides/MipmapUtil.java"
        Target = "com/radiance/client/texture/MipmapUtil.java"
    },
    @{
        Source = "src/porting-overrides/IBlockColorsExt.java"
        Target = "com/radiance/mixin_related/extensions/vulkan_render_integration/IBlockColorsExt.java"
    },
    @{
        Source = "src/porting-overrides/BlockColorsMixins.java"
        Target = "com/radiance/mixins/vulkan_render_integration/BlockColorsMixins.java"
    },
    @{
        Source = "src/porting-overrides/TextureProxy.java"
        Target = "com/radiance/client/proxy/vulkan/TextureProxy.java"
    },
    @{
        Source = "src/porting-overrides/TextureTracker.java"
        Target = "com/radiance/client/texture/TextureTracker.java"
    },
    @{
        Source = "src/porting-overrides/VulkanConstants.java"
        Target = "com/radiance/client/constant/VulkanConstants.java"
    },
    @{
        Source = "src/porting-overrides/OpenGLUiTextureUtilMixins.java"
        Target = "com/radiance/mixins/opengl_ui/OpenGLUiTextureUtilMixins.java"
    }
)
foreach ($Entry in $BlockTintOverrides) {
    $SourcePath = Join-Path $ProjectRoot $Entry.Source
    $TargetPath = Join-Path $OutputDir $Entry.Target
    if (-not (Test-Path $SourcePath)) {
        throw "Override 26.3 ausente: $SourcePath"
    }
    Copy-Item -LiteralPath $SourcePath -Destination $TargetPath -Force
    Write-Host "Override 26.3 aplicado: $TargetPath"
}

$Python = Get-Command "python" -ErrorAction SilentlyContinue
if (-not $Python) {
    throw "Python 3 não encontrado. Instale Python 3 e confirme que 'python' está no PATH para aplicar os ajustes 26.3."
}

$PostMigrationScripts = @(
    "scripts/apply_26_3_safe_mappings.py",
    "scripts/apply_26_3_gui_mappings.py",
    "scripts/apply_26_3_vertex_format_mappings.py"
)
foreach ($RelativeScript in $PostMigrationScripts) {
    $ScriptPath = Join-Path $ProjectRoot $RelativeScript
    if (-not (Test-Path $ScriptPath)) {
        throw "Script de port 26.3 ausente: $ScriptPath"
    }
    Write-Host "Aplicando ajustes 26.3: $RelativeScript"
    & $Python.Source $ScriptPath $OutputDir
    if ($LASTEXITCODE -ne 0) {
        throw "A etapa $RelativeScript falhou com código $LASTEXITCODE."
    }
}

Write-Host "Migração de mappings gerou $($JavaFiles.Count) arquivos Java."
Write-Host "Class tweaker convertido: $ResourceTweaker"
Write-Host "Override 26.3 aplicado: $OverrideTarget"
Write-Host "Agora é necessário revisar e corrigir mixins/APIs para Minecraft 26.3."
