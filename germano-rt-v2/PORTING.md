# Plano técnico: Minecraft 26.3

## Toolchain confirmado

A configuração segue a branch oficial [Fabric Example Mod 26.3](https://github.com/FabricMC/fabric-example-mod/tree/26.3):

| Componente | Versão |
| --- | --- |
| Minecraft | 26.3 |
| Java | 25 |
| Gradle Wrapper | 9.8.2 |
| Fabric Loom | 1.19-SNAPSHOT |
| Fabric Loader | 0.20.1 |
| Fabric API | 0.169.0+26.3 |

Minecraft 26.1+ usa nomes Mojang sem Yarn/Intermediary e o plugin não-remapeador `net.fabricmc.fabric-loom`. O projeto principal já está configurado nesse modelo. Ver: [Fabric 26.1 — mudança de mappings e Loom](https://www.fabricmc.net/2026/03/14/261.html).

## Migração de mappings em duas fases

A fonte Radiance fixada é a release 0.1.6 para Minecraft 1.21.4 e usa Yarn `1.21.4+build.8`. Não se deve tentar converter diretamente um projeto que já esteja configurado como 26.3.

Por isso, `mapping-migration/` é um workspace temporário isolado com a toolchain antiga da fonte. Ele executa o task oficial Loom `migrateMappings` usando `net.minecraft:mappings:1.21.4` e grava o resultado em `ported-java/`, sem sobrescrever o submódulo. O comando e o procedimento seguem a [documentação oficial de migração do Fabric](https://docs.fabricmc.net/develop/porting/mappings/).

A migração automática é só a primeira fase. Ela troca nomes Yarn por nomes Mojang na mesma versão 1.21.4; não atualiza APIs para 26.3. A documentação Fabric alerta que mixins precisam de revisão manual. A fonte migrada é selecionada pelo build principal se a pasta `ported-java/` existir.

## Auditoria da fonte

O Radiance fixado ainda foi publicado para 1.21.4. Seu build original usa Yarn, Loader 0.16.9 e Fabric API 0.110.5+1.21.4. A branch 26.3 exige nomes oficiais, Loader 0.20.1 e Fabric API 0.169.0+26.3.

O renderer 26.x também passou por mudanças importantes; as classes mixin de renderização não podem ser presumidas compatíveis apenas porque os nomes foram convertidos.

## Matriz obrigatória

| Área | Estado | Critério de conclusão |
| --- | --- | --- |
| Fontes Radiance/MCVR/Advanced | Fixadas | Submódulos iguais aos SHAs em `port-target.json` |
| Gradle/Fabric 26.3 | Preparado | Plugin não-remapeador, Java 25 e dependências 26.3 |
| Yarn → Mojang 1.21.4 | Concluída | 183 arquivos migrados e commitados em `ported-java/` |
| Class tweaker `named` → `official` | Pendente | Converter o access widener antigo para class tweaker oficial e validar entradas |
| APIs Minecraft/Fabric 26.3 | Pendente | Chamadas e tipos atualizados e compilados |
| Mixins de renderização | Pendente | Targets/injections atualizados e aplicados sem erro em 26.3 |
| Distant Horizons | Desativado | Integração antiga foi excluída até existir API 26.3 |
| JNI | Pendente | Headers da fonte migrada e símbolos verificados |
| Renderer nativo Windows x64 | Pendente | DLL Release compilada e carregada |
| Vulkan + OpenGL UI | Pendente | Mundo e HUD/menu renderizados na mesma GPU |
| Shader Advanced | Pendente | Passes, includes e bindings compatíveis com MCVR |
| Teste RTX 3050 | Pendente | Inicialização, mundo, entidades, água, transparências e estabilidade verificadas |

## Build Gradle

O build adaptado preserva o pipeline do Radiance para gerar classes auxiliares, headers JNI, opções de backend, mixins específicos de UI, verificações de variantes nativas e recursos do renderer.

Yarn, configurações `modImplementation`/`modCompileOnly` e tarefas de remapeamento foram removidos do projeto principal para seguir o fluxo não-remapeador de 26.3. A integração antiga com Distant Horizons também foi desativada na compilação inicial.

## Build nativo

O README do MCVR 0.1.6 documenta Windows x64 com Visual Studio 2022/MSVC, C++23, CMake e Vulkan SDK com `glslangValidator`. Os headers JNI precisam ser gerados pela fonte Java já corrigida antes de configurar o CMake.

O backend OpenGL atende menu/HUD e é composto com o mundo Vulkan; ambas as APIs precisam usar a mesma GPU. Não existe DLL placeholder: o build exige o binário nativo real.

## Regras de qualidade

- `compileJava` pode ser executado para diagnosticar a migração.
- `build` é bloqueado pelo task `verifyPortCompletion` enquanto qualquer teste estiver falso em `port-status.json`.
- `scripts/Test-PortTarget.ps1` confere toolchain e commits upstream.
- Nenhum artefato será chamado de funcional até carregar e renderizar numa instância Minecraft 26.3 real.
