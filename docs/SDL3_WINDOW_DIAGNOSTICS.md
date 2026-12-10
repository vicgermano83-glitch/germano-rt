# Diagnóstico da janela SDL3

O Germano RTX consulta a janela depois do evento Fabric `ClientLifecycleEvents.CLIENT_STARTED`. Esse evento ocorre quando o cliente já iniciou e está prestes a executar seu primeiro tick.

## O que a inspeção faz

1. Obtém o handle retornado por `Minecraft.getWindow().handle()`.
2. Passa esse handle para a ponte JNI própria.
3. Consulta `SDL_GetWindowFlags` e `SDL_GetWindowSizeInPixels`.
4. Registra se a flag `SDL_WINDOW_VULKAN` está ativa.
5. Quando a janela é Vulkan-capable, solicita as extensões Vulkan necessárias pelo SDL3.

A inspeção é somente de leitura. Ela não cria `VkInstance`, `VkDevice`, `VkSurfaceKHR`, swapchain ou frame.

## Mensagens esperadas

O prefixo de log é `Germano RTX`. O resultado inclui:

- Handle SDL3 da janela.
- Flags SDL3 em hexadecimal.
- Tamanho em pixels.
- `Vulkan-capable=yes` ou `Vulkan-capable=no`.
- Lista de extensões Vulkan, quando o SDL3 as disponibiliza.

Se aparecer `Vulkan-capable=no`, confira a opção **Prefer Vulkan** nas configurações gráficas do Minecraft e reinicie o jogo. A disponibilidade dessa opção depende do backend gráfico da instância.

Se a inspeção falhar, o mod registra o erro e deixa a renderização vanilla continuar. O diagnóstico não tenta corrigir nem recriar a janela automaticamente.

## Limites

A compilação do código e a criação do JAR não comprovam que a ponte encontrou a biblioteca SDL3 na execução real. A confirmação requer iniciar o Minecraft 26.3 com o JAR e ler o log completo do cliente.
