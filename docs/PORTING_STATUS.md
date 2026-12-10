# Estado do port para Minecraft 26.3

## Diagnóstico confirmado

O Radiance é dividido em três partes, não em um único shader:

1. **Radiance:** mod Java que conecta o jogo ao renderizador.
2. **MCVR:** backend nativo C++/Vulkan que executa a renderização do mundo.
3. **Shaderpack-Advanced:** fontes GLSL do pacote de shaders avançado.

O README do Radiance descreve fontes para Minecraft 1.20.1, 1.21.1 e 1.21.4, e marca a série 26.x como port em andamento. O branch principal consultado ainda configura o build Java para 1.21.4. O MCVR também precisa ser adaptado: o código nativo consultado usa GLFW para obter extensões Vulkan, tamanho da janela e criar a superfície de apresentação.

## Toolchain desta branch

A configuração foi atualizada para acompanhar o template oficial do Fabric na branch 26.3:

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

### Fase 1 — base independente (concluída nesta branch)

- Criar o mod Fabric com ID próprio: `germanort`.
- Fixar o alvo em Minecraft 26.3.
- Separar source sets comuns e exclusivos do cliente.
- Não declarar nem carregar o mod Radiance como dependência.
- Manter o renderizador vanilla ativo enquanto a integração está incompleta.

### Fase 2 — contrato e camada Java (em andamento)

- Mapear os pontos de integração do Radiance e suas dependências JNI.
- Definir uma API Java própria no namespace `dev.vicgermano.germanort`.
- Não importar mixins de renderização de 1.21.4 sem validar seus alvos e descritores para 26.3.
- Manter a inicialização do backend atrás de uma verificação explícita de disponibilidade.

### Fase 3 — superfície SDL3 e backend nativo

- Criar uma abstração de apresentação independente de GLFW.
- Implementar um caminho SDL3 para obter extensões Vulkan, consultar dimensões e criar a superfície Vulkan.
- Atualizar o ciclo de vida da janela, resize, sincronização e shutdown.
- Portar as partes necessárias do MCVR para uma biblioteca própria e regenerar os cabeçalhos JNI.
- Compilar para Windows x86-64 com C++23, CMake, MSVC 2022 e Vulkan SDK.

### Fase 4 — integração com Minecraft e shaders

- Portar os hooks de inicialização, renderização, framebuffer e fechamento, um por vez.
- Adaptar materiais, iluminação, céu, água, sombras e pós-processamento.
- Auditar a licença dos shaders antes de importar fontes externas.
- Testar primeiro em mundo vazio; depois com entidades, resource packs e mods.

## Referências técnicas consultadas

- Minecraft 26.3: https://www.minecraft.net/en-us/article/minecraft-java-edition-26-3
- Fabric para Minecraft 26.3: https://fabricmc.net/2026/09/15/263.html
- Fabric Example Mod, branch 26.3: https://github.com/FabricMC/fabric-example-mod/tree/26.3
- Radiance Java: https://github.com/Minecraft-Radiance/Radiance
- MCVR JNI RendererProxy: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/middleware/com_radiance_client_proxy_vulkan_RendererProxy.cpp
- MCVR window surface: https://github.com/Minecraft-Radiance/MCVR/blob/main/src/core/vulkan/window_surface.hpp

## Limite desta entrega

Esta branch ainda é um bootstrap. Ela **não ativa Ray Tracing, não cria uma superfície Vulkan SDL3 e não carrega DLSS**. A primeira validação é compilar e iniciar sem crash; a prova de renderização só virá após a camada Java, a superfície SDL3 e o backend nativo funcionarem juntos.
