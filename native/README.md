# Backend nativo SDL3/Vulkan

Esta pasta contém a primeira ponte JNI independente do Germano RTX.

## Implementado

- Resolução dinâmica dos símbolos da instância SDL3 já carregada pelo LWJGL.
- Nenhuma segunda cópia de SDL3 é carregada.
- Leitura do tamanho em pixels da janela do Minecraft.
- Verificação da flag `SDL_WINDOW_VULKAN`.
- Consulta dos nomes das extensões Vulkan necessárias.
- Criação e destruição de uma `VkSurfaceKHR` a partir de uma `VkInstance` fornecida pelo futuro backend.
- Compilação automatizada para Windows x86-64 e Linux x86-64.
- Empacotamento das bibliotecas nativas no JAR final.

A ponte não cria uma instância nem um dispositivo Vulkan. Isso continua sendo responsabilidade da etapa seguinte.

## Carregamento no mod

O JAR contém a biblioteca da plataforma. Durante a inicialização do cliente, `NativeRendererBridge`:

1. Detecta Windows/Linux e arquitetura x86-64.
2. Extrai a biblioteca para `<game directory>/germanort/`.
3. Executa `System.load` com o caminho absoluto.
4. Registra sucesso ou uma mensagem de erro, mantendo o renderizador vanilla.

O carregamento não chama SDL nem altera a janela. O acesso ao handle e à superfície Vulkan será executado em uma etapa separada, depois de confirmar o estado da janela do Minecraft.

## Requisito de janela para criar superfície

`SDL_Vulkan_CreateSurface` exige que a janela tenha sido criada com `SDL_WINDOW_VULKAN`. Se a janela estiver usando OpenGL, a ponte recusa a criação da superfície com uma mensagem clara. Não converte o handle SDL em GLFW.

A rota inicial de apresentação exigirá que Minecraft crie sua janela com Vulkan. Isso ainda precisa ser confirmado em uma instância real do jogo.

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

## Limites atuais

- Ainda não cria `VkInstance` nem `VkDevice`.
- Ainda não cria swapchain nem envia frames.
- Ainda não substitui o framebuffer do jogo.
- A rota inicial requer uma janela SDL3 criada com Vulkan.
- O fallback para OpenGL precisa de um alvo de apresentação separado, específico por plataforma.
- A janela SDL pertence ao Minecraft; a ponte não a destrói nem altera seu ciclo de vida.
- O backend não deve chamar `SDL_Quit` nem descarregar a biblioteca SDL3 do processo.

Ray Tracing, shaders, sincronização e apresentação de frames são etapas seguintes.
