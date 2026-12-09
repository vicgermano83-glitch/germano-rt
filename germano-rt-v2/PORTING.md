# Plano técnico: Minecraft 26.3

## Auditoria da base

A release upstream fixada é Radiance 0.1.6 (commit de 29 de setembro de 2026). O arquivo `gradle.properties` desse commit confirma Minecraft 1.21.4, Yarn 1.21.4+build.8, Loader 0.16.9 e Fabric API 0.110.5+1.21.4.

O README atual do Radiance classifica 26.x como "port in progress", mas a árvore de branches publicada não fornece uma branch 26.3 pronta. Um repositório espelho encontrado durante a pesquisa também apontava para o mesmo commit 1.21.4; portanto não foi adotado como se fosse um port.

## Matriz de trabalho

| Área | Estado | Critério para considerar concluído |
| --- | --- | --- |
| Fontes Radiance/MCVR/Advanced | <span>Fixadas</span> | Submódulos presos aos commits listados em UPSTREAMS.md |
| Java + Fabric 26.3 | Pendente | Gradle compila com Minecraft 26.3 e inicia em uma instância Fabric 26.3 limpa |
| Mixins e mappings | Pendente | Todos os mixins aplicam sem erro e passam por teste dentro do mundo |
| JNI | Pendente | Headers gerados a partir da fonte Java 26.3 e símbolos JNI verificados |
| Renderer nativo Windows x64 | Pendente | DLL compilada em Release, carregada sem erro e vinculada ao mesmo contrato JNI |
| Vulkan + OpenGL UI | Pendente | Mundo renderizado pelo MCVR e HUD/menu exibidos corretamente na mesma GPU |
| Shader Advanced | Pendente | Shaderpack compatível com a interface MCVR selecionada e sem includes ausentes |
| Identidade Germano RTX | Pendente | Nome, ícone, opções e configurações próprias sem dependência de Radiante |
| Teste RTX 3050 | Pendente | Inicialização, cena, entidades, água, transparências e estabilidade verificadas |

## Build nativo esperado

O README do MCVR 0.1.6 documenta:

- Windows x64 com Visual Studio 2022 / MSVC.
- C++23 e CMake.
- Vulkan SDK e `glslangValidator` no PATH.
- JDK correspondente ao projeto Java.
- Headers JNI gerados antes da configuração do CMake.
- Submódulos C++ inicializados recursivamente.

A UI OpenGL é composta com o mundo Vulkan; as duas APIs precisam usar a mesma GPU. O backend da UI é uma opção de compilação e deve ser mantido consistente entre Java e C++.

## Regra de qualidade

Nenhum artefato será anunciado como "Germano RTX para 26.3" até passar pela matriz acima. Não serão criados JARs vazios, DLLs placeholder ou pacotes que apenas alterem o número da versão.
