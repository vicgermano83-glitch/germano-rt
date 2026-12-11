# Germano RTX

Mod independente de captura e renderização Vulkan para **Minecraft Java 26.3 + Fabric**.

> **Versão em desenvolvimento:** 0.2.0-beta.1.12 — Depth Buffer + Visual Preview.

## Beta 1.12 — profundidade e prévia visual da GPU

A Beta 1.12 transforma o teste de rasterização da Beta 1.11 em uma cena offscreen com profundidade real:

- Mantém a captura de geometria do Sodium e os buffers de vértices/índices próprios do Germano RTX.
- Cria uma imagem de profundidade Vulkan separada da imagem RGBA8.
- Seleciona automaticamente um formato de profundidade suportado pelo dispositivo (D32, D24/S8 ou D16).
- Ativa depth test (`LESS`) e depth write, de modo que superfícies próximas escondam as superfícies atrás delas.
- Passa as normais da geometria ao fragment shader e aplica iluminação direcional difusa com uma contribuição ambiente básica.
- Lê os pixels RGBA8 do alvo Vulkan e salva uma prévia PNG em `germanort/debug/offscreen-beta-1.12.png` dentro da pasta do jogo. A prévia é atualizada periodicamente, não a cada frame.

A janela, o framebuffer, a swapchain e o renderizador normal do Minecraft continuam intocados. A cena continua sendo desenhada em um alvo independente de 256×144, com renderização limitada por intervalo para reduzir o custo no modpack.

## O que já existe

- **Captura:** cópia das geometrias finalizadas do Sodium para memória própria, decodificação dos vértices e conversão dos quads em triângulos.
- **Cena neutra:** snapshots de malhas, câmera e metadados sem depender dos buffers temporários do Sodium.
- **Upload GPU:** buffers Vulkan próprios para vértices e índices, com staging e sincronização de cópia.
- **Rasterização offscreen:** pipeline Vulkan, shaders SPIR-V, matriz de câmera, color target, readback e agora depth testing.
- **Diagnóstico visual:** PNG gerado a partir dos bytes reais lidos do alvo Vulkan.

## Limitações honestas desta versão

**A Beta 1.12 ainda não é ray tracing.** Ela usa rasterização Vulkan tradicional, depth testing e iluminação difusa simples. O PNG é uma prévia técnica da cena capturada, não uma substituição do que aparece na janela do Minecraft.

Ainda faltam captura/aplicação das texturas do atlas do Minecraft, materiais PBR completos, sombras, reflexos, iluminação global, denoising e a integração da imagem final com a apresentação do jogo. A estrutura BLAS/TLAS e os shaders de ray tracing ainda não foram ativados.

## Próxima trilha técnica

1. Validar a profundidade e a imagem PNG no mundo real, incluindo chunks que carregam e descarregam.
2. Capturar o atlas de texturas e associar UV/material à cena com transparência e cutout corretos.
3. Detectar as extensões e features de ray tracing realmente disponíveis no dispositivo selecionado.
4. Construir BLAS/TLAS e o primeiro pipeline `VK_KHR_ray_tracing_pipeline`, mantendo o fallback rasterizado.
5. Só então planejar como compor a imagem final com o renderizador do Minecraft sem voltar a criar uma swapchain paralela ou causar tela preta.

## Plataforma

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**
- Mod: **0.2.0-beta.1.12**

## Segurança e recursos

A integração com Sodium é opcional. A captura CPU e os buffers Vulkan pertencem ao Germano RTX; recursos temporários do Sodium não são retidos. O modo de renderização padrão não cria janelas SDL3 adicionais nem recursos Vulkan para a janela do Minecraft. Erros no salvamento opcional da prévia PNG não desligam o pipeline Vulkan.
