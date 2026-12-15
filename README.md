# Germano RTX

Mod independente de captura e renderização Vulkan para **Minecraft Java 26.3 + Fabric**.

> **Versão em desenvolvimento:** 0.2.0-beta.1.15 — Compact Logging.

## Beta 1.15 — logs compactos

As mensagens detalhadas de cada seção de chunk deixaram de ser gravadas no nível INFO. O capturador mantém os dados normalmente e apresenta apenas um resumo agregado quando a primeira geometria fica disponível e, depois, aproximadamente uma vez por minuto. Estatísticas de upload, renderização offscreen e gravação da prévia foram rebaixadas para DEBUG. Avisos, falhas e eventos importantes de inicialização/limpeza continuam registrados.

## Beta 1.14 — atualização correta da geometria

O uploader agora compara o conteúdo real dos meshes, não apenas o identificador e as quantidades de vértices/triângulos. O capturador também não descarta mais automaticamente seções que terminam em paralelo e invalida tarefas que ainda estavam decodificando quando o mundo foi descarregado: a cópia pode ocorrer em várias workers e a publicação continua sincronizada. Quando o Sodium reconstrói uma seção com a mesma topologia mas altera posições, cores, UVs, luz ou atributos de material, o Germano RTX detecta a mudança e envia os buffers novamente. O fingerprint é calculado uma vez por snapshot imutável e testado com remeshes de mesma dimensão.

## Beta 1.13 — câmera ativa e enquadramento

A Beta 1.13 captura a câmera que o próprio Minecraft está usando no renderizador, em vez de aproximar sua posição e orientação pelos dados do jogador. O snapshot passa a usar posição, vetor de visão e vetor para cima da câmera ativa, incluindo o posicionamento real em terceira pessoa.

A matriz de câmera continua sendo construída para o espaço de recorte Vulkan (profundidade 0–1 e eixo Y ajustado ao framebuffer). Os testes agora cobrem câmera deslocada no mundo, câmera olhando em outro eixo e orientação vertical do framebuffer. Os logs também registram o vetor para cima e se a câmera está destacada/terceira pessoa.

## Base gráfica mantida da Beta 1.12

- Captura de geometria do Sodium para memória própria e conversão de quads em triângulos.
- Buffers Vulkan próprios para vértices e índices.
- Pipeline gráfico offscreen independente, com alvo RGBA8 de 256×144.
- Imagem de profundidade dedicada, depth test `LESS` e depth write.
- Iluminação direcional Lambert simples e leitura dos pixels RGBA8.
- PNG de diagnóstico em `germanort/debug/offscreen-beta-1.14.png`, atualizado periodicamente.

Quando o jogador sai do mundo ou muda para outro objeto `Level`, o capturador limpa seu cache; um epoch impede workers antigas de publicar capturas do mundo anterior. A ponte nativa libera os buffers da cena anterior após sincronizar o dispositivo Vulkan. A janela, o framebuffer, a swapchain e o renderizador normal do Minecraft continuam intocados. A renderização do Germano RTX permanece isolada num alvo Vulkan próprio.

## Limitações honestas

**A Beta 1.14 ainda não é ray tracing.** Ela usa rasterização Vulkan tradicional, depth testing e iluminação difusa simples. O PNG é uma prévia técnica da cena capturada, não uma substituição do que aparece na janela do Minecraft.

Ainda faltam captura/aplicação das texturas do atlas do Minecraft, materiais PBR completos, sombras, reflexos, iluminação global, denoising e composição da imagem final com o jogo. BLAS/TLAS e os shaders de ray tracing ainda não foram ativados.

## Plataforma

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**
- Mod: **0.2.0-beta.1.15**
