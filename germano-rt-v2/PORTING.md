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

Minecraft 26.1+ usa nomes Mojang sem Yarn/Intermediary e o plugin não-remapeador `net.fabricmc.fabric-loom`. O projeto já está configurado nesse modelo.

## Auditoria da fonte

O Radiance fixado é a release 0.1.6 para Minecraft 1.21.4. Sua configuração original usa Yarn `1.21.4+build.8`, Loader 0.16.9 e Fabric API `0.110.5+1.21.4`. Portanto, mudar apenas o manifesto não seria um port válido.

A documentação Fabric para 26.1+ recomenda migrar Yarn para Mojang mappings antes de atualizar; o Loom tem ferramenta de migração parcialmente automatizada, mas mixins exigem revisão manual. A fonte herdada precisa passar por esse processo.

## Matriz obrigatória

| Área | Estado | Critério de conclusão |
| --- | --- | --- |
| Fontes Radiance/MCVR/Advanced | Fixadas | Submódulos iguais aos SHAs em `port-target.json` |
| Gradle/Fabric 26.3 | Preparado | Plugin não-remapeador, Java 25 e dependências 26.3 |
| Yarn → Mojang | Pendente | Código Java convertido e compilado |
| Mixins | Pendente | Mixins atualizados e aplicados sem erro em 26.3 |
| JNI | Pendente | Headers gerados pela fonte migrada e símbolos verificados |
| Renderer nativo Windows x64 | Pendente | DLL Release compilada e carregada |
| Vulkan + OpenGL UI | Pendente | Mundo e HUD/menu renderizados na mesma GPU |
| Shader Advanced | Pendente | Passes, includes e bindings compatíveis com MCVR |
| Teste RTX 3050 | Pendente | Inicialização, mundo, entidades, água, transparências e estabilidade verificadas |

## Build Gradle

O build adaptado preserva o pipeline do Radiance para:
- gerar as classes auxiliares de configuração;
- gerar headers JNI durante `compileJava`;
- escolher backend OpenGL/Vulkan;
- filtrar mixins/classes conforme o backend escolhido;
- conferir se a DLL e o backend Java correspondem;
- empacotar os recursos e shaders nativos junto ao mod.

Yarn e tarefas de remapeamento foram removidos para seguir a linha não-obfuscada do Minecraft 26.3. O manifesto Fabric usa ID `germano_rtx`; por enquanto, os entrypoints Java mantêm os pacotes upstream `com.radiance`, reduzindo mudanças sem necessidade no contrato JNI.

## Build nativo

O README do MCVR 0.1.6 documenta Windows x64 com Visual Studio 2022/MSVC, C++23, CMake e Vulkan SDK com `glslangValidator`. Os headers JNI precisam ser gerados pela fonte Java migrada antes de configurar o CMake.

O backend OpenGL atende menu/HUD e é composto com o mundo Vulkan; ambas as APIs precisam usar a mesma GPU. Não há DLL placeholder: o build exige o binário nativo real.

## Regras de qualidade

- `compileJava` pode ser executado para diagnosticar a migração.
- `build` é bloqueado pelo task `verifyPortCompletion` enquanto qualquer teste estiver falso em `port-status.json`.
- O script `scripts/Test-PortTarget.ps1` confere a configuração 26.3 e os commits upstream.
- Nenhum artefato será chamado de funcional até carregar e renderizar numa instância Minecraft 26.3 real.
