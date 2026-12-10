# Projeto da ponte Java ↔ Vulkan

## Objetivo

Definir uma fronteira própria entre o mod Fabric e o futuro renderizador nativo do Germano RTX. A integração deve funcionar com a janela SDL3 do Minecraft 26.3 e não exigir que Radiance esteja instalado.

## Por que a ponte antiga não pode ser reutilizada diretamente

A camada Java do Radiance declara métodos nativos em `RendererProxy`, incluindo inicialização, apresentação de frames, consulta de tamanho máximo de textura e encerramento.

No MCVR consultado, o arquivo JNI `com_radiance_client_proxy_vulkan_RendererProxy.cpp`:

- procura a biblioteca GLFW já carregada pelo processo;
- resolve símbolos como `glfwGetWindowSize`, `glfwCreateWindowSurface` e `glfwGetRequiredInstanceExtensions`;
- recebe um `long windowHandle` do Java e o converte em `GLFWwindow*`.

O tipo de janela e as funções são parte do contrato nativo. Não se deve encaminhar um handle SDL3 para esse código antigo.

Minecraft 26.3 substituiu GLFW por SDL3 para janela, entrada e integração com a plataforma. O backend precisa falar SDL3 de verdade.

## Contrato proposto

A implementação será dividida em três níveis:

1. **GermanoRtClient** — inicialização Fabric e registro do ciclo de vida.
2. **RendererController** — estados, configuração, detecção de plataforma e fallback.
3. **NativeRendererBridge** — fronteira JNI pequena, com métodos próprios e sem tipos Minecraft vazando para o C++.

O contrato nativo só será finalizado depois que a implementação SDL3 estiver definida. Não fixar ainda uma assinatura JNI que dependa de pressupostos sobre o handle interno de `Window`.

## Ciclo de vida esperado

- `UNAVAILABLE`: biblioteca nativa não existe para a plataforma ou ainda não foi empacotada.
- `INITIALIZING`: biblioteca carregada e inicialização em andamento.
- `READY`: backend inicializado e superfície de apresentação válida.
- `FAILED`: houve falha; registrar a causa e manter o jogo no caminho vanilla quando possível.
- `STOPPED`: recursos nativos encerrados.

A primeira versão deve iniciar em modo vanilla por padrão. Ativar Vulkan será uma etapa explícita somente depois que carregamento, superfície, resize e encerramento estiverem testados.

## Trabalho exigido no lado C++

- Remover a dependência obrigatória de `GLFWwindow*` do contrato do Germano RTX.
- Criar um provedor de superfície que encapsule a janela SDL3.
- Consultar as extensões Vulkan necessárias por meio das APIs SDL3 correspondentes.
- Criar e recriar a superfície Vulkan com a API SDL3, incluindo mudanças de tamanho.
- Garantir que o ponteiro SDL3 permaneça válido durante o ciclo de vida do backend.
- Preservar sincronização, seleção de GPU e encerramento ordenado.

## Critérios para ativar os mixins

Não ligar hooks que alteram a criação do framebuffer ou o loop de renderização até que todos os itens abaixo estejam comprovados:

- biblioteca nativa Germano RTX carregada;
- janela SDL3 identificada corretamente;
- superfície Vulkan criada na mesma GPU que o contexto de interface;
- apresentação de um frame de teste;
- resize e shutdown sem crash;
- fallback vanilla quando o backend não estiver disponível.

## Fontes

- Minecraft 26.3: https://www.minecraft.net/en-us/article/minecraft-java-edition-26-3
- Radiance Java RendererProxy: https://github.com/Minecraft-Radiance/Radiance/blob/main/src/main/java/com/radiance/client/proxy/vulkan/RendererProxy.java
- MCVR JNI RendererProxy: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/middleware/com_radiance_client_proxy_vulkan_RendererProxy.cpp
- MCVR window surface: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/vulkan/window_surface.hpp


## Estado da Beta 1.1 — Stability Fix

A Beta 1 comprovou que a ponte consegue criar uma instância/superfície de diagnóstico e uma swapchain independente em uma janela SDL3 auxiliar oculta, mas a execução testada apresentou tela preta. A log enviada mostra que o teste Vulkan terminou com sucesso; não determina a causa da regressão visual.

Por isso, o caminho normal da Beta 1.1 carrega a biblioteca JNI, mas não interage com SDL3/Vulkan e não cria recursos gráficos adicionais. O diagnóstico experimental anterior só roda quando a propriedade JVM `-Dgermanort.enableVulkanDiagnostics=true` é definida explicitamente.

O renderer e a swapchain do Minecraft permanecem sob controle exclusivo do jogo até que a regressão seja isolada e exista um primeiro frame de teste validado. A construção do JAR não substitui o teste visual no computador do usuário.
