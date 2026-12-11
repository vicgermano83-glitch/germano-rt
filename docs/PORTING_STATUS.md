# Estado do port para Minecraft 26.3

## Diagnóstico confirmado

O Radiance é dividido em três partes, não em um único shader:

1. **Radiance:** mod Java que conecta o jogo ao renderizador.
2. **MCVR:** backend nativo C++/Vulkan que executa a renderização do mundo.
3. **Shaderpack-Advanced:** fontes GLSL do pacote de shaders avançado.

O projeto Germano RTX tem sua própria ponte SDL3/Vulkan, sem dependência de runtime do Radiance. A reutilização futura de código continua sujeita às licenças e avisos de terceiros.

## Toolchain desta branch

- Minecraft **26.3**
- Java **25**
- Gradle **9.8.2**
- Fabric Loom **1.19-SNAPSHOT**, plugin net.fabricmc.fabric-loom
- Fabric Loader **0.20.1**
- Fabric API **0.169.0+26.3**

## Mudanças relevantes em 26.3

- Minecraft 26.1+ usa classes não-obfuscadas; o plugin correto do Loom é net.fabricmc.fabric-loom.
- Minecraft 26.3 usa **SDL3** para janela, entrada e integração com a plataforma, no lugar do GLFW.
- Não é seguro enviar um handle SDL3 para código JNI antigo que espera GLFWwindow*; o Germano RTX usa as APIs SDL3 para obter extensões Vulkan e criar sua superfície.

## Plano de migração

### Fase 1 — base independente (concluída)

- [x] Criar o mod Fabric com ID próprio: germanort.
- [x] Fixar o alvo em Minecraft 26.3.
- [x] Separar source sets comuns e exclusivos do cliente.
- [x] Não declarar nem carregar o mod Radiance como dependência.
- [x] Manter o renderizador vanilla ativo enquanto a integração está incompleta.

### Fase 2 — contrato e diagnóstico da janela (concluída)

- [x] Definir uma API Java própria no namespace dev.vicgermano.germanort.
- [x] Criar uma ponte JNI própria para consultar a janela SDL3 e as extensões Vulkan.
- [x] Acionar o diagnóstico pelo evento Fabric ClientLifecycleEvents.CLIENT_STARTED.
- [x] Registrar tamanho em pixels, flags da janela e extensões SDL3 exigidas pelo Vulkan.

### Fase 3 — instância, superfície, dispositivo e swapchain Vulkan (diagnóstico experimental)

- [x] Confirmar que o handle Java corresponde à janela SDL3 esperada.
- [x] Confirmar SDL_WINDOW_VULKAN e validar as extensões reportadas.
- [x] Criar uma VkInstance própria usando vkGetInstanceProcAddr fornecido pelo SDL3.
- [x] Criar e destruir uma VkSurfaceKHR pela API SDL3.
- [x] Enumerar GPUs e selecionar uma com fila gráfica, apresentação e VK_KHR_swapchain.
- [x] Criar VkDevice e obter as filas gráficas e de apresentação.
- [x] Consultar capacidades, formatos e modos de apresentação da superfície.
- [x] Criar uma janela auxiliar SDL3 Vulkan oculta, separada da janela nativa do Minecraft.
- [x] Implementar e testar a swapchain de diagnóstico em janela auxiliar; o teste fica desativado por padrão.
- [x] Implementar no código nativo a criação/destruição de VkImageView para imagens da swapchain auxiliar (validação em runtime pendente).
- [ ] Criar recursos de sincronização.
- [ ] Adquirir uma imagem e submeter comandos Vulkan.
- [ ] Apresentar um frame de teste sem substituir ainda o renderizador vanilla.
- [ ] Auditar e portar componentes externos necessários, respeitando suas licenças.

### Fase 4 — integração com Minecraft e shaders

- Portar os hooks de inicialização, renderização, framebuffer e fechamento, um por vez.
- Adaptar materiais, iluminação, céu, água, sombras e pós-processamento.
- Auditar a licença dos shaders antes de importar fontes externas.
- Testar primeiro em mundo vazio; depois com entidades, resource packs e mods.

## Beta 1.1 — Stability Fix

O log da Beta 1 registrou a criação da instância/superfície Vulkan de diagnóstico, a seleção da RTX 3050 e a criação de uma swapchain auxiliar oculta com três imagens. Apesar desse marco técnico, o usuário observou a tela praticamente preta e encerrou o processo à força. O trecho disponível não identifica uma exceção fatal do Germano RTX nem comprova qual componente causou a falha visual.

Na Beta 1.1, o caminho padrão só carrega a biblioteca JNI empacotada. Não consulta a janela SDL3, não cria instâncias/superfícies/dispositivos extras, não abre janela auxiliar e não cria swapchain no startup normal.

## Beta 1.3 — Staged Vulkan Diagnostics

O diagnóstico experimental possui dois caminhos:

1. Somente -Dgermanort.enableVulkanDiagnostics=true: consulta a janela SDL3 e, somente se ela tiver SDL_WINDOW_VULKAN, cria uma instância/superfície diagnóstica e verifica o dispositivo/filas compatíveis com a superfície principal. Esse caminho não cria swapchain.
2. Com -Dgermanort.enableVulkanDiagnostics=true e -Dgermanort.enableIsolatedSwapchainProbe=true: executa o teste completo em uma janela SDL3 auxiliar oculta. A janela auxiliar recebe sua própria VkInstance, VkSurfaceKHR, VkDevice, swapchain e image views. Este caminho não consulta o handle da janela do Minecraft nem cria recursos Vulkan para ela.

Antes do teste completo, um smoke test chama os métodos JNI de criação e destruição de image views com argumentos inválidos, que são rejeitados antes de qualquer operação Vulkan. Isso verifica se os símbolos JNI estão resolvidos sem criar objetos Vulkan.

O teste auxiliar não adquire imagens, não submete comandos e não apresenta frames. O modo padrão continua sem criar janelas ou recursos gráficos adicionais.

O teste mais recente do usuário mostrou duas inicializações diferentes: uma em Vulkan com ImmediatelyFast carregado e outra em OpenGL sem ImmediatelyFast. A segunda abriu e fechou um mundo normalmente, mas não percorreu os testes Vulkan. Esse resultado não prova que ImmediatelyFast seja a causa da regressão; indica que o backend escolhido precisa ser mantido constante nos próximos testes.

**Objetivo desta revisão:** separar as etapas para localizar com segurança o estágio da falha, sem alterar o renderizador vanilla e sem habilitar recursos extras no perfil normal.

## Beta 1.4 — JNI Linkage Repair

O teste da Beta 1.3 chegou às etapas 1/5 a 4/5 do teste auxiliar: janela SDL3, superfície, dispositivo/filas e swapchain com três imagens foram criados. A etapa 5/5 falhou antes de executar `vkCreateImageView`, com `UnsatisfiedLinkError` para `nativeCreateVulkanImageViews`.

A causa foi identificada no código-fonte: as funções JNI de criação e destruição de image views estavam depois do fechamento do bloco `extern "C"`. Assim, o compilador C++ podia exportar nomes decorados, diferentes dos nomes JNI esperados pela JVM. A Beta 1.4 move ambas as definições para um bloco de linkage C explícito.

O CMake também passou a gerar o cabeçalho JNI diretamente das declarações Java e incluí-lo na compilação C++. Isso mantém a assinatura Java/C++ sincronizada em builds futuros. A compilação bem-sucedida ainda não substitui o teste em runtime; a etapa 5/5 precisa ser validada novamente com a DLL nova.

## Beta 1.5 — Independent Vulkan Probe

A Beta 1.5 remove uma dependência desnecessária que existia no teste chamado isolado: a versão anterior reutilizava a VkInstance criada para a janela do Minecraft. Agora, quando as duas propriedades de diagnóstico são ativadas, o caminho completo pula o diagnóstico da janela principal e cria uma janela SDL3 auxiliar com sua própria VkInstance e superfície.

O teste continua desativado por padrão. A ordem de limpeza é image views, swapchain, dispositivo, superfície/instância auxiliar e janela SDL3 auxiliar. O smoke test JNI chama os dois métodos nativos de image view sem handles válidos e espera a rejeição de argumentos antes de qualquer chamada Vulkan.

A compilação bem-sucedida não comprova que o teste é visualmente inofensivo no computador do usuário. A Beta 1.5 ainda precisa de validação em runtime com ambas as propriedades ativadas; até lá, mantenha-as desativadas no perfil normal.

## Referências técnicas consultadas

- Minecraft 26.3: https://www.minecraft.net/en-us/article/minecraft-java-edition-26-3
- Fabric para Minecraft 26.3: https://fabricmc.net/2026/09/15/263.html
- Fabric Example Mod, branch 26.3: https://github.com/FabricMC/fabric-example-mod/tree/26.3
- Fabric API 0.169.0+26.3, fonte de ClientLifecycleEvents: https://github.com/FabricMC/fabric-api/blob/0.169.0%2B26.3/fabric-lifecycle-events-v1/src/client/java/net/fabricmc/fabric/api/client/event/lifecycle/v1/ClientLifecycleEvents.java
- Radiance Java: https://github.com/Minecraft-Radiance/Radiance
- MCVR JNI RendererProxy: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/middleware/com_radiance_client_proxy_vulkan_RendererProxy.cpp
- MCVR window surface: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/vulkan/window_surface.hpp


## Beta 1.6 — Scene Capture Foundation

A Beta 1.6 cria a primeira camada de dados de cena independente do jogo:

- [x] Adicionar valores imutáveis para vetores, câmera, materiais, malhas e luzes.
- [x] Publicar snapshots de frame com IDs únicos e referências de material verificadas.
- [x] Copiar defensivamente os buffers de vértices, normais, UVs e índices.
- [x] Adicionar builder de uso único para publicação de snapshots.
- [x] Adicionar testes unitários JUnit 5 para validação e imutabilidade.
- [x] Manter o caminho padrão sem janelas SDL3, recursos Vulkan adicionais ou hooks gráficos.

**Ainda não implementado nesta versão:** captura real de chunks/blocos/entidades, mixins de captura, upload de geometria, render graph, sincronização Vulkan ou apresentação de frames. A vanilla continua controlando a imagem.

Especificação: [SCENE_CAPTURE_FOUNDATION.md](SCENE_CAPTURE_FOUNDATION.md).
Referência de arquitetura: [NVIDIA_RTX_REMIX_STUDY.md](NVIDIA_RTX_REMIX_STUDY.md).

### Próximo marco — Beta 1.7: Minecraft Capture Adapter

Investigar os pontos públicos e estáveis de captura do Minecraft 26.3/Fabric e construir um primeiro adaptador que produza snapshots observáveis sem alterar a renderização. A próxima implementação deve começar por uma fonte de geometria pequena e controlada, com fallback seguro e medição de memória.
