# Diagnóstico da janela SDL3

O Germano RTX consulta a janela depois do evento Fabric `ClientLifecycleEvents.CLIENT_STARTED`. Esse evento ocorre quando o cliente já iniciou e está prestes a executar seu primeiro tick.

## O que a inspeção faz

1. Obtém o handle retornado por `Minecraft.getWindow().handle()`.
2. Passa esse handle para a ponte JNI própria.
3. Consulta `SDL_GetWindowFlags` e `SDL_GetWindowSizeInPixels`.
4. Registra se a flag `SDL_WINDOW_VULKAN` está ativa.
5. Quando a janela é Vulkan-capable, solicita as extensões Vulkan necessárias pelo SDL3.
6. Obtém `vkGetInstanceProcAddr` pelo SDL3, cria uma `VkInstance` própria com as extensões exigidas pela janela e API Vulkan 1.0.
7. Cria uma `VkSurfaceKHR` para a janela com `SDL_Vulkan_CreateSurface`.
8. No evento `ClientLifecycleEvents.CLIENT_STOPPING`, destrói primeiro a superfície e depois a instância.

A instância e a superfície são uma prova isolada de inicialização. O mod ainda não cria `VkPhysicalDevice`, `VkDevice`, filas, swapchain ou frame, e não substitui nem controla o renderizador vanilla.

## Mensagens esperadas

O prefixo de log é `Germano RTX`. O resultado inclui:

- Handle SDL3 da janela.
- Flags SDL3 em hexadecimal.
- Tamanho em pixels.
- `Vulkan-capable=yes` ou `Vulkan-capable=no`.
- Lista de extensões Vulkan, quando o SDL3 as disponibiliza.
- Confirmação de criação da `VkInstance` e da `VkSurfaceKHR`, com os handles em hexadecimal.
- Confirmação de destruição desses handles no encerramento.

Se aparecer `Vulkan-capable=no`, confira a opção **Prefer Vulkan** nas configurações gráficas do Minecraft e reinicie o jogo. A disponibilidade dessa opção depende do backend gráfico da instância.

Se a criação da instância ou da superfície falhar, o mod registra o erro, limpa os recursos parciais quando possível e deixa a renderização vanilla continuar. O diagnóstico não tenta corrigir nem recriar a janela automaticamente.

## Limites

O build confirma apenas a compilação. A criação real da instância e da superfície precisa ser testada no Minecraft 26.3 com o JAR, observando tanto a mensagem de criação quanto a de encerramento no log completo do cliente. A prova ainda não valida dispositivo, filas, swapchain ou apresentação.
