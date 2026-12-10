# Germano RTX

Mod independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Versão atual:** 0.2.0-beta.1. O backend próprio carrega a ponte JNI SDL3/Vulkan, cria sua própria `VkInstance` e `VkSurfaceKHR`, seleciona uma GPU compatível, cria um `VkDevice`, obtém filas gráficas/apresentação, cria uma `VkSwapchainKHR` e enumera as imagens disponibilizadas por ela. O renderizador vanilla continua responsável por desenhar o jogo: a Beta 1 ainda não adquire imagens, não submete comandos, não apresenta frames e não ativa Ray Tracing.

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Gradle: **9.8.2**
- Fabric Loom: **1.19-SNAPSHOT**, plugin `net.fabricmc.fabric-loom`
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## JAR e bibliotecas nativas

O GitHub Actions compila a ponte nativa em duas plataformas:

- Windows x86-64: `germanort.dll`
- Linux x86-64: `libgermanort.so`

As duas bibliotecas são inseridas nos recursos do JAR. Ao iniciar, o mod detecta o sistema operacional, extrai a biblioteca correspondente para a pasta `germanort` da instância e tenta carregá-la. Não é necessário copiar a DLL ou SO manualmente.

Depois que o cliente termina de inicializar, a Beta 1 consulta a janela SDL3 do Minecraft e as extensões Vulkan necessárias. A ponte obtém `vkGetInstanceProcAddr` pelo SDL3, cria uma `VkInstance` própria e uma `VkSurfaceKHR`, seleciona uma GPU compatível e cria o dispositivo lógico com `VK_KHR_swapchain`.

Em seguida, cria uma pequena janela auxiliar SDL3 oculta com Vulkan, separada da janela nativa do Minecraft, e uma superfície e um dispositivo próprios para o teste da swapchain. Consulta capacidades, formatos e modos de apresentação dessa superfície auxiliar; cria uma swapchain FIFO com imagens compatíveis com color attachment e enumera os handles `VkImage`. No encerramento, destrói swapchain, dispositivo, superfície e janela auxiliar em ordem segura. A swapchain original do Minecraft nunca é tocada.

**Limite deliberado da Beta 1:** nenhuma imagem é adquirida, nenhum comando é enviado à GPU e nenhum frame Vulkan é apresentado. O Minecraft continua usando seu renderizador normal, sem troca de framebuffer nem hooks de renderização.

Se a janela não tiver sido criada com `SDL_WINDOW_VULKAN`, o log orienta selecionar **Prefer Vulkan** nas configurações gráficas e reiniciar o jogo. Falhas do diagnóstico são registradas como avisos; o caminho vanilla permanece ativo.

## Compilar

Requisitos:

- JDK 25
- Gradle 9.8.2
- CMake 3.24+
- Compilador C++20 ou mais recente
- Vulkan-Headers
- Visual Studio 2022 x64 no Windows ou GCC/Clang no Linux

No CI, os binários nativos são gerados primeiro e baixados como artefatos antes do build Java. Para um build local que inclua a ponte nativa, coloque os binários em `src/main/resources/natives/windows-x86_64/` e `src/main/resources/natives/linux-x86_64/` antes de executar:

```bash
gradle --no-daemon build
```

O JAR é gerado em `build/libs/`.

## O que já funciona e o que falta

- [x] Mod Fabric independente com ID `germanort`.
- [x] Minecraft 26.3 / Java 25 / Loom 1.19.
- [x] Source sets separados para código comum e cliente.
- [x] Ponte JNI compilada em Windows e Linux.
- [x] Detecção de plataforma e extração da biblioteca nativa pelo JAR.
- [x] Inspeção da janela SDL3, tamanho em pixels e extensões Vulkan.
- [x] Criação e destruição de uma `VkInstance` e `VkSurfaceKHR` próprias.
- [x] Seleção de GPU com suporte a gráficos, apresentação e `VK_KHR_swapchain`.
- [x] Criação e destruição de `VkDevice` e obtenção das filas.
- [x] Consulta de capacidades, formatos e modos de apresentação da superfície.
- [x] Criação de uma janela SDL3 auxiliar oculta, separada da janela do Minecraft.
- [x] Criação e destruição de uma `VkSwapchainKHR` de diagnóstico nessa janela auxiliar.
- [x] Enumeração das imagens `VkImage` da swapchain.
- [ ] Criar image views e recursos de sincronização.
- [ ] Adquirir uma imagem e submeter um primeiro comando Vulkan de teste.
- [ ] Apresentar um frame de teste sem substituir ainda o renderizador vanilla.
- [ ] Conectar o loop de renderização do Minecraft ao backend.
- [ ] Implementar Ray Tracing e adaptar os shaders.

## Independência do Radiance

O projeto não declara dependência do mod Radiance e não carrega DLL/SO dele. A arquitetura JNI e a biblioteca nativa têm nome e namespace próprios do Germano RTX.

A migração de componentes derivados de Radiance/MCVR continua sujeita às licenças GPL-3.0 e às exceções Apache-2.0/MIT registradas em [docs/THIRD_PARTY_NOTICES.md](docs/THIRD_PARTY_NOTICES.md).

Consulte [docs/PORTING_STATUS.md](docs/PORTING_STATUS.md), [docs/RENDERER_BRIDGE_DESIGN.md](docs/RENDERER_BRIDGE_DESIGN.md) e [native/README.md](native/README.md).
