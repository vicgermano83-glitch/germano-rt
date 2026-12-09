# Germano RTX — nova geração

> Estado: fontes upstream fixadas, Gradle 26.3 preparado e migração Yarn → Mojang automatizada como etapa separada. A revisão dos mixins, APIs e renderer nativo continua pendente.

## Alvo

- Minecraft Java **26.3**
- Fabric Loader **0.20.1**
- Windows x64 primeiro
- Java **25**, Gradle **9.8.2**, Fabric Loom **1.19-SNAPSHOT**
- Fabric API **0.169.0+26.3**
- Mundo Vulkan + interface OpenGL
- ID próprio: `germano_rtx`
- Sem Radiante

## Componentes

| Componente | Função |
| --- | --- |
| [Radiance](upstream/Radiance) | Integração Java com Minecraft/Fabric, mixins, opções e pipeline |
| [MCVR](upstream/MCVR) | Renderer nativo C++23, Vulkan, hardware ray tracing e JNI |
| [Shaderpack-Advanced](upstream/Shaderpack-Advanced) | Fontes dos shaders avançados e configuração dos passes |

Os três repositórios estão fixados em commits específicos como submódulos Git. O código Java herdado continua preservado no submódulo.

## O que já está preparado

- Wrapper Gradle 9.8.2 e toolchain Fabric 26.3.
- Build adaptado do Radiance, preservando geração de headers JNI, seleção OpenGL/Vulkan e validação do binário nativo.
- Manifesto Fabric próprio do Germano RTX.
- Migração Loom Yarn → Mojang em um projeto isolado, com saída separada em `ported-java/`.
- Barreiras de build para não distribuir um JAR incompleto.

## Próxima etapa: migrar os nomes

Com JDK 25 instalado, no PowerShell, a partir de `germano-rt-v2`:

```powershell
git submodule update --init -- upstream/Radiance
.\scripts\Run-MappingMigration.ps1
```

A tarefa usa a versão antiga 1.21.4 e seus mappings Yarn somente para converter os nomes do código-fonte para Mojang Mappings de 1.21.4. Ela não altera o submódulo original. O resultado aparece em `ported-java/` e passa a ser selecionado automaticamente pelo build principal.

A migração automática não faz o port inteiro: mixins e chamadas a APIs removidas/renomeadas precisam de correção manual para 26.3. Veja [PORTING.md](PORTING.md).

## O que ainda impede o JAR

1. Executar e revisar a migração Yarn → Mojang.
2. Corrigir os mixins para as mudanças de renderização do Minecraft 26.3.
3. Adaptar as APIs Fabric e do Minecraft e compilar as fontes.
4. Gerar os headers JNI da fonte já corrigida e verificar os símbolos no MCVR.
5. Compilar `core.dll` para Windows x64.
6. Testar carregamento e renderização numa instância Fabric 26.3 real.

A integração com Distant Horizons foi removida temporariamente do primeiro alvo porque a versão integrada no Radiance fixado é específica de 1.21.4. Ela não deve ser ativada até existir uma integração 26.3 verificada.

O task `verifyPortCompletion` bloqueia `build` enquanto algum item em `port-status.json` estiver falso. `compileJava` continua disponível para diagnóstico.

## Compilação nativa

O MCVR exige Visual Studio 2022/MSVC x64, C++23, CMake e Vulkan SDK com `glslangValidator`. Os headers JNI são gerados pelo projeto Java antes da configuração do CMake. O JAR final precisa carregar a DLL real e os recursos do renderer.

## Licença

O código desta nova geração é distribuído sob GPL-3.0, respeitando avisos e licenças de terceiros. A licença MIT existente na raiz continua preservada para os arquivos legados.
