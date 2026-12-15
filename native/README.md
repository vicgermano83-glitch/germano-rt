# Backend nativo SDL3/Vulkan

Esta pasta contém a ponte JNI independente do Germano RTX. O runtime SDL3 é fornecido pelo Minecraft/LWJGL.

## Modo padrão da Beta 1.1

O mod carrega a biblioteca JNI empacotada, mas não resolve símbolos SDL3 nem faz chamadas Vulkan durante a inicialização normal. Não cria janela auxiliar, superfície extra, dispositivo lógico adicional ou swapchain no modo padrão. A janela e a swapchain de Minecraft permanecem sob controle do jogo.

## Diagnóstico experimental

O código de prova Vulkan da Beta 1 permanece disponível, mas é opt-in pela propriedade JVM:

```text
-Dgermanort.enableVulkanDiagnostics=true
```

Esse caminho experimental pode criar uma instância e superfície para inspecionar a janela Minecraft e uma janela SDL3 auxiliar oculta para o teste independente da swapchain. Não adquire imagens, não submete comandos e não apresenta frames. Não habilite em perfis de uso normal; use apenas em investigação controlada.

## Componentes existentes

- Resolução dinâmica de símbolos do SDL3.
- Inspeção do handle e do tamanho da janela SDL3.
- Consulta de extensões Vulkan necessárias.
- Criação e destruição de instância e superfícies Vulkan.
- Seleção de GPU e filas gráficas/de apresentação.
- Criação de dispositivo lógico e habilitação de `VK_KHR_swapchain`.
- Consulta de capacidades, formatos e modos de apresentação.
- Janela SDL3 auxiliar oculta e swapchain de diagnóstico independente.
- Enumeração de imagens `VkImage` e limpeza de recursos em ordem inversa.

## Histórico da regressão

O log enviado para a Beta 1 confirmou a criação da swapchain auxiliar e a enumeração de três imagens, mas o usuário observou tela preta e precisou encerrar o jogo à força. A causa ainda não foi estabelecida. Por isso, a Beta 1.1 desativa o caminho diagnóstico por padrão até haver uma reprodução controlada e uma correção verificada.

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
