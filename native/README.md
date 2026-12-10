# Backend nativo SDL3/Vulkan

Esta pasta contém a ponte JNI independente do Germano RTX, que usa a instância SDL3 já carregada pelo Minecraft/LWJGL.

## Implementado na Beta 1

- Resolução dinâmica dos símbolos do SDL3 sem carregar uma segunda cópia.
- Consulta do handle, tamanho em pixels e flag `SDL_WINDOW_VULKAN` da janela do Minecraft.
- Consulta das extensões Vulkan necessárias pelo SDL3.
- Criação e destruição da `VkInstance` e da `VkSurfaceKHR` de diagnóstico.
- Seleção de uma GPU com suporte a filas gráficas e apresentação na superfície.
- Criação do `VkDevice`, obtenção das filas e habilitação de `VK_KHR_swapchain`.
- Consulta das capacidades, formatos e modos de apresentação da superfície.
- Criação da `VkSwapchainKHR` e enumeração dos handles `VkImage` retornados.
- Destruição dos recursos em ordem inversa de dependência.
- Compilação automatizada para Windows x86-64 e Linux x86-64 e empacotamento no JAR.

## Caminho de diagnóstico

1. O Java obtém o handle SDL3 fornecido pelo Minecraft.
2. A ponte usa `SDL_Vulkan_GetVkGetInstanceProcAddr` e as extensões SDL3 exigidas.
3. Cria uma instância Vulkan independente e uma superfície para a janela.
4. Enumera GPUs e escolhe uma que suporte a superfície, gráficos e `VK_KHR_swapchain`.
5. Cria o dispositivo lógico e obtém as filas de gráficos e apresentação.
6. Consulta capacidades, formatos, dimensões e modos da superfície; cria uma swapchain com FIFO e uso `COLOR_ATTACHMENT`.
7. Enumera os handles das imagens da swapchain e devolve os metadados ao Java.
8. No encerramento, destrói swapchain, dispositivo, superfície e instância nessa ordem.

## Limite deliberado da Beta 1

A swapchain é criada e suas imagens são enumeradas, mas nenhuma imagem é adquirida, nenhum buffer de comandos é submetido e nenhum frame é apresentado. Não há image views, semáforos ou fences nesta etapa. O renderizador vanilla continua ativo e a janela SDL3 continua pertencendo ao Minecraft.

A ponte não chama `SDL_Quit`, não descarrega a biblioteca SDL3 e não altera o ciclo de vida da janela do jogo. Se o diagnóstico falhar, o mod registra o erro e deixa o renderizador vanilla em funcionamento.

## Build nativo

Requisitos:

- CMake 3.24+
- Compilador C++20 ou mais recente
- JDK 25 (JNI)
- Vulkan-Headers
- Windows: Visual Studio 2022 x64; Linux: GCC ou Clang

Linux:

```bash
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --parallel
```

Windows:

```powershell
cmake -S native -B native/build -A x64
cmake --build native/build --config Release --parallel
```
