# Germano RTX

Mod independente de captura e renderização para **Minecraft Java 26.3 + Fabric**.

> **Versão em desenvolvimento:** 0.2.0-beta.1.9 — Renderer-Neutral Geometry.

## Beta 1.9 — Renderer-Neutral Geometry

A Beta 1.9 avança a captura de uma única malha de diagnóstico para uma coleção limitada de geometrias de seções:

- Copia múltiplas seções concluídas pelo Sodium antes que seus buffers temporários possam ser liberados ou reutilizados.
- Decodifica o formato compacto de 20 bytes por vértice do Sodium 0.9.2 para posição, cor RGBA, UV, iluminação, flags de material e índice da seção.
- Converte cada quadrilátero em dois triângulos e calcula uma normal por face.
- Publica as malhas em snapshots imutáveis e independentes de Sodium/Minecraft.
- Remove as malhas em cache quando o chunk correspondente descarrega.
- Limita a captura a 64 seções, 1 MiB por seção, 12 MiB de dados de origem e 48 MiB aproximados de geometria CPU.

A cópia e a decodificação acontecem na CPU. Os buffers temporários do Sodium não são retidos. Esta versão ainda não envia geometria para a GPU, não cria BLAS/TLAS, não executa ray tracing e não altera o renderer, framebuffer, janela, swapchain ou apresentação do Minecraft.

## Formato de vértice suportado

O decodificador corresponde ao CompactChunkVertex de Sodium 0.9.2 para Minecraft 26.3: 20 bytes com posição compactada, cor, UV e dados de luz/material/seção. A implementação de referência está na tag mc26.3-0.9.2 do repositório oficial do Sodium.

- Fonte: https://github.com/CaffeineMC/sodium/tree/mc26.3-0.9.2
- Decoder puro Java: **PackedChunkVertexDecoder**
- Geometria neutra e imutável: **GeometryMeshSnapshot**

Se o Sodium alterar o stride ou o layout, o pass incompatível é ignorado em vez de interpretado como se fosse o formato conhecido.

## Limites de segurança e memória

A integração com Sodium é opcional e usa um Mixin @Pseudo e reflexão; Sodium não é dependência obrigatória. A captura é CPU-only, não guarda referências a NativeBuffer do Sodium e usa limites explícitos de tamanho. Tarefas simultâneas de meshing que chegam enquanto uma cópia está em andamento são ignoradas para evitar filas e pressão imprevisível.

O modo gráfico padrão permanece seguro: nenhuma janela SDL3 extra, instância/superfície/dispositivo Vulkan, swapchain ou image view é criada. O Minecraft continua controlando integralmente a renderização.

## Plataforma de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loom: **1.19-SNAPSHOT**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## Bibliotecas nativas

O GitHub Actions compila a ponte JNI para Windows x86-64 e Linux x86-64 e inclui as bibliotecas no JAR. O mod mantém o modo seguro por padrão.

## Histórico recente

- **Beta 1.6:** contratos de cena puros em Java.
- **Beta 1.7:** captura de câmera e ciclo de vida de chunks.
- **Beta 1.8:** primeiro hook do Sodium; cópia bruta de uma seção para memória própria.
- **Beta 1.9:** captura limitada de várias seções e conversão do layout compacto em triângulos neutros para o renderer.

## Próximas etapas

1. Validar em jogo múltiplas seções, atualizações e remoções de chunks.
2. Melhorar a cobertura de caminhos de geometria e de outros renderizadores.
3. Projetar buffers de geometria Vulkan e sincronização explícita.
4. Somente após validar a etapa anterior, iniciar estruturas de aceleração e o pipeline de ray tracing.
