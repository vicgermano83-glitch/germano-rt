# Backend nativo SDL3/Vulkan

Esta pasta contém a primeira ponte JNI independente do Germano RTX.

## Implementado nesta etapa

- Resolução dinâmica dos símbolos da instância SDL3 já carregada pelo LWJGL.
- Nenhuma segunda cópia de SDL3 é carregada.
- Leitura do tamanho em pixels da janela do Minecraft.
- Verificação da flag `SDL_WINDOW_VULKAN`.
- Consulta dos nomes de extensões Vulkan necessárias.
- Criação e destruição de uma `VkSurfaceKHR` a partir de uma `VkInstance` fornecida pelo futuro backend.

A ponte não cria uma instância nem um dispositivo Vulkan. Isso continuará sendo responsabilidade do backend.

## Requisito de janela

`SDL_Vulkan_CreateSurface` exige que a janela tenha sido criada com `SDL_WINDOW_VULKAN`. Para testar esta primeira rota, inicie o Minecraft 26.3 com **Prefer Vulkan** na opção Graphics API e reinicie.

Se a janela estiver usando OpenGL, a ponte recusa a criação da superfície com uma mensagem clara. Não converte o handle SDL em GLFW e não altera o renderizador vanilla.

## Build nativo

Requisitos:

- CMake 3.24+
- Compilador C++20 ou mais recente
- JDK 25 (JNI)
- Vulkan SDK / Vulkan-Headers
- Windows: Visual Studio 2022 x64; Linux: GCC ou Clang

Linux:

```bash
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --parallel
```

Windows, em um Developer PowerShell do Visual Studio:

```powershell
cmake -S native -B native/build -A x64
cmake --build native/build --config Release --parallel
```

A biblioteca resultante chama-se `germanort` (`germanort.dll` no Windows). Para teste local, coloque-a em `<game directory>/germanort/`.

## Limites atuais

- Ainda não cria `VkInstance` nem `VkDevice`.
- Ainda não envia frames nem substitui o framebuffer do jogo.
- A rota inicial requer uma janela SDL3 criada com Vulkan.
- O fallback para OpenGL precisará de um alvo de apresentação separado, específico por plataforma.
- A janela SDL pertence ao Minecraft; a ponte não a destrói nem altera seu ciclo de vida.
- O backend não deve chamar `SDL_Quit` nem descarregar a biblioteca SDL3 do processo.

Ray Tracing, shaders, sincronização e apresentação de frames são etapas seguintes.
