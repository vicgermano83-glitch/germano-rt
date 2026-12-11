# Minecraft Capture Adapter — Beta 1.7

## Objetivo

A Beta 1.7 conecta eventos de cliente do Fabric ao contrato renderer-neutral criado na Beta 1.6. A meta é provar que podemos obter contexto de mundo e câmera sem depender de um Mixin interno do renderer.

## Implementação

`src/client/java/dev/vicgermano/germanort/capture/MinecraftCaptureAdapter.java`

- Usa `ClientTickEvents.END_CLIENT_TICK` para capturar a posição dos olhos e o vetor de visão do jogador.
- Usa `ClientChunkEvents.CHUNK_LOAD` e `CHUNK_UNLOAD` para manter uma contagem aproximada dos chunks ativos e incrementar uma revisão do mundo.
- Publica um `SceneSnapshot` imutável a cada cinco ticks de cliente.
- Mantém disponível o último snapshot por `latestSnapshot()`.
- Registra uma amostra no log na primeira captura e a cada vinte snapshots seguintes.

## Limites desta etapa

A pose usa os olhos/direção do jogador como aproximação da câmera. Ela ainda não acompanha corretamente uma câmera externa em terceira pessoa, câmera cinematográfica, espectador ou transformações específicas de mods.

A contagem de chunks é um contador de eventos de ciclo de vida; não é uma enumeração de seções efetivamente enviadas ao GPU e não garante, por si só, quais chunks estão visíveis.

O snapshot desta versão tem zero meshes, materiais e luzes. Isso é intencional: o adaptador ainda não extrai a geometria do buffer de renderização do Minecraft. Nenhum dado é enviado ao Vulkan, nenhuma janela é criada e o renderer vanilla continua inalterado.

## Próxima etapa proposta — captura de geometria

1. Identificar a interface de extração de modelos/meshes compatível com Minecraft 26.3 e o renderer selecionado (incluindo a presença de Sodium/Nvidium).
2. Criar um adaptador de diagnóstico que captura uma única seção/bloco em memória própria, sem reter buffers transitórios.
3. Validar posições, normais, UVs, índices e associação de material.
4. Só então expandir para seções completas e avaliar o custo de memória/cópia.

A integração deve ser compatível com o renderer ativo ou declarar claramente quando não existir uma API comum. Não assumir que os buffers internos do Sodium, Nvidium e renderer vanilla são intercambiáveis.
