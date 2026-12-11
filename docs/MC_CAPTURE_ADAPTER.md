# Minecraft Capture Adapter — Beta 1.8

## Beta 1.7: contexto de mundo

A Beta 1.7 conectou eventos do cliente Fabric ao contrato renderer-neutral:

- Captura a pose do jogador usando `ClientTickEvents.END_CLIENT_TICK`.
- Mantém uma revisão e uma contagem aproximada de chunks usando `ClientChunkEvents.CHUNK_LOAD` e `CHUNK_UNLOAD`.
- Publica um `SceneSnapshot` imutável a cada cinco ticks.
- Não toca nos recursos de renderização do Minecraft.

A pose ainda é uma aproximação baseada no jogador; câmeras externas, espectador e transformações específicas de mods ainda precisam de adaptação.

## Beta 1.8: primeira cópia de geometria Sodium

A Beta 1.8 acrescenta uma integração opcional com Sodium por meio de um Mixin marcado como `@Pseudo`. A classe-alvo é `ChunkBuilderMeshingTask`; o hook é executado no retorno de `execute`, depois de o Sodium terminar a malha de uma seção e antes de o resultado ser entregue à etapa de upload.

O adaptador usa reflexão e não declara Sodium como dependência obrigatória. Quando Sodium não está instalado ou a classe-alvo não existe, o Mixin é opcional e não deve impedir o carregamento do mod.

### Propriedade e limites da cópia

- Captura somente o primeiro resultado não vazio disponível durante a sessão.
- Limita a cópia total a 4 MiB.
- Lê as malhas por camada de renderização e soma os segmentos de vértices do resultado.
- Copia imediatamente os bytes do `NativeBuffer` de Sodium para arrays pertencentes ao Germano RTX; não mantém referências aos buffers nativos temporários de Sodium.
- Registra origem da seção, camadas, contagem de vértices, bytes copiados e stride inferido.
- A captura é apenas uma amostra CPU de diagnóstico. Ainda não envia esses dados ao Vulkan nem altera a renderização do Minecraft.

O formato compacto padrão de Sodium 0.9.2 usa 20 bytes por vértice. Esses registros são dados compactados (posição, cor, UV, luz e bits de material/seção), e não arrays genéricos de floats. A Beta 1.8 preserva o payload bruto para evitar uma decodificação incorreta.

### Compatibilidade e próximos limites

O hook foi direcionado à implementação de Sodium 0.9.2 para Minecraft 26.3, que é a versão informada no perfil testado. A presença de Nvidium no perfil não é, por si só, prova de que todos os caminhos internos de renderização dele sejam interceptados; esta etapa captura o resultado da tarefa de malha do Sodium.

O renderer vanilla ainda não tem um adaptador de malha nesta versão. Se o Sodium mudar nomes ou estruturas internas em outra versão, a captura opcional poderá deixar de obter dados, mas o fallback é não capturar — nunca interferir na renderização normal.

## Próximas etapas

1. Validar no perfil do usuário se o hook é atingido e se registra ao menos uma seção.
2. Decodificar corretamente o layout de vértice capturado, incluindo coordenadas relativas da seção, cor, UV e iluminação.
3. Capturar múltiplas seções com uma política de memória limitada.
4. Preparar um upload independente para buffers do Germano RTX.
5. Somente após essa validação, iniciar um primeiro passe Vulkan sem substituir o swapchain ou a janela do Minecraft.
