# Estado do port para Minecraft 26.3

## Diagnóstico confirmado

O Radiance é dividido em três partes, não em um único shader:

1. **Radiance:** mod Java que conecta o jogo ao renderizador.
2. **MCVR:** backend nativo C++/Vulkan que executa a renderização do mundo.
3. **Shaderpack-Advanced:** fontes GLSL do pacote de shaders avançado.

O README do Radiance descreve fontes para Minecraft 1.20.1, 1.21.1 e 1.21.4, e marca a série 26.x como port em andamento. O branch principal consultado ainda configura o build Java para 1.21.4. O MCVR também precisa ser adaptado: o código nativo consultado usa GLFW para obter extensões Vulkan, tamanho da janela e criar a superfície de apresentação.

## Toolchain desta branch

A configuração acompanha o template oficial do Fabric na branch 26.3:

- Minecraft **26.3**
- Java **25**
- Gradle **9.8.2**
- Fabric Loom **1.19-SNAPSHOT**, plugin `net.fabricmc.fabric-loom`
- Fabric Loader **0.20.1**
- Fabric API **0.169.0+26.3**

As versões devem ser verificadas novamente antes de uma atualização futura.

## Mudanças relevantes em 26.3

- Minecraft 26.1+ usa classes não-obfuscadas; o plugin correto do Loom é `net.fabricmc.fabric-loom`.
- Minecraft 26.3 usa **SDL3** para janela, entrada e integração com a plataforma, no lugar do GLFW.
- O MCVR consultado procura a biblioteca GLFW já carregada, resolve símbolos `glfw*` e interpreta o handle recebido do Java como `GLFWwindow*`.
- A classe nativa `vk::Window` do MCVR mantém um `GLFWwindow*` e a superfície Vulkan é criada pelo caminho GLFW.
- Portanto, não é seguro enviar uma janela SDL3 para essa interface antiga nem apenas renomear os métodos JNI.

## Plano de migração

### Fase 1 — base independente (concluída)

- Criar o mod Fabric com ID próprio: `germanort`.
- Fixar o alvo em Minecraft 26.3.
- Separar source sets comuns e exclusivos do cliente.
- Não declarar nem carregar o mod Radiance como dependência.
- Manter o renderizador vanilla ativo enquanto a integração está incompleta.

### Fase 2 — contrato e diagnóstico da janela (concluída)

- Mapear os pontos de integração do Radiance e suas dependências JNI.
- Definir uma API Java própria no namespace `dev.vicgermano.germanort`.
- Criar uma ponte JNI própria para consultar a janela SDL3 e as extensões Vulkan.
- Acionar o diagnóstico pelo evento Fabric `ClientLifecycleEvents.CLIENT_STARTED`, depois da inicialização do cliente.
- Registrar o tamanho em pixels, flags da janela e extensões SDL3 exigidas pelo Vulkan, quando disponíveis.
- Manter a inspeção somente de leitura; nenhuma troca de renderer ou criação de superfície nesta fase.

### Fase 3 — instância, superfície e dispositivo Vulkan (em andamento)

- [x] Confirmar no Minecraft real que o handle Java corresponde à janela SDL3 esperada.
- [x] Confirmar que a janela foi criada com `SDL_WINDOW_VULKAN` e validar as extensões reportadas.
- [x] Criar uma `VkInstance` própria usando `vkGetInstanceProcAddr` fornecido pelo SDL3.
- [x] Criar e destruir a `VkSurfaceKHR` pela API SDL3.
- [x] Registrar a limpeza da superfície e da instância no ciclo de vida de encerramento do cliente.
- [ ] Validar criação/destruição da instância, superfície e dispositivo em uma nova sessão real do Minecraft 26.3.
- [x] Enumerar GPUs e selecionar uma que suporte gráficos, apresentação na superfície SDL3 e `VK_KHR_swapchain`.
- [x] Criar `VkDevice` e obter as filas gráficas e de apresentação.
- [ ] Consultar capacidades, formatos e modos de apresentação da superfície.
- [ ] Implementar resize, sincronização e gestão de recursos.
- [ ] Criar swapchain e apresentar um frame de teste sem substituir ainda o renderizador vanilla.
- [ ] Auditar as licenças e portar somente os componentes necessários do MCVR.

### Fase 4 — integração com Minecraft e shaders

- Portar os hooks de inicialização, renderização, framebuffer e fechamento, um por vez.
- Adaptar materiais, iluminação, céu, água, sombras e pós-processamento.
- Auditar a licença dos shaders antes de importar fontes externas.
- Testar primeiro em mundo vazio; depois com entidades, resource packs e mods.

## Referências técnicas consultadas

- Minecraft 26.3: https://www.minecraft.net/en-us/article/minecraft-java-edition-26-3
- Fabric para Minecraft 26.3: https://fabricmc.net/2026/09/15/263.html
- Fabric Example Mod, branch 26.3: https://github.com/FabricMC/fabric-example-mod/tree/26.3
- Fabric API 0.169.0+26.3, fonte de `ClientLifecycleEvents`: https://github.com/FabricMC/fabric-api/blob/0.169.0%2B26.3/fabric-lifecycle-events-v1/src/client/java/net/fabricmc/fabric/api/client/event/lifecycle/v1/ClientLifecycleEvents.java
- Radiance Java: https://github.com/Minecraft-Radiance/Radiance
- MCVR JNI RendererProxy: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/middleware/com_radiance_client_proxy_vulkan_RendererProxy.cpp
- MCVR window surface: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/vulkan/window_surface.hpp

## Limite desta entrega

Esta branch continua sendo um bootstrap com uma prova inicial do backend. A alpha.5 enumera GPUs compatíveis com a superfície SDL3, escolhe uma com fila gráfica e de apresentação, cria um `VkDevice`, obtém as filas e habilita `VK_KHR_swapchain`. **Ainda não cria swapchain, não apresenta frames e não ativa Ray Tracing nem DLSS.** A próxima prova depende de executar o novo JAR dentro do Minecraft 26.3 e conferir a GPU selecionada e a limpeza dos recursos no log.
