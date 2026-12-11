# Minecraft Capture Adapter — Beta 1.9

## Beta 1.7: contexto do mundo

A Beta 1.7 conectou eventos do cliente Fabric ao contrato renderer-neutral:

- Captura periódica da pose do jogador por ClientTickEvents.END_CLIENT_TICK.
- Revisão e contagem aproximada de chunks por eventos ClientChunkEvents.
- Publicação de snapshots imutáveis a cada cinco ticks.
- Nenhuma leitura em massa de blocos ou seções e nenhuma alteração ao renderer.

A pose continua sendo uma aproximação baseada no jogador; câmeras externas, espectador e transformações específicas de mods ainda precisam de adaptação.

## Beta 1.8: cópia bruta de uma seção Sodium

A Beta 1.8 adicionou uma integração opcional por Mixin @Pseudo para ChunkBuilderMeshingTask. O hook roda no retorno de execute, antes de o resultado ser entregue à etapa de upload. A cópia foi limitada a 4 MiB e preservava o payload compactado original de uma única seção.

## Beta 1.9: geometria neutra de múltiplas seções

A Beta 1.9 substitui a amostra única por um cache limitado:

- Até 64 seções, 1 MiB de bytes de origem por seção, 12 MiB de bytes de origem no total e 48 MiB aproximados de arrays de geometria.
- Uma nova compilação da mesma seção substitui sua versão anterior.
- As seções são removidas do cache quando o chunk correspondente descarrega.
- Seções mais antigas são descartadas quando um limite de memória é alcançado.
- A captura concorrente é deliberadamente try-and-skip: não cria fila de tarefas de meshing nem bloqueia as outras tarefas esperando por uma cópia.

### Layout compactado conhecido

O decodificador corresponde ao Sodium 0.9.2 para Minecraft 26.3, classe CompactChunkVertex, stride de 20 bytes:

| Offset | Campo | Decodificação |
|---:|---|---|
| 0–7 | Posição XYZ | 3 componentes de 20 bits divididas em duas palavras de 32 bits; normalizadas em faixa de 32 e origem -8 |
| 8–11 | Cor | RGBA compactado em uma palavra de 32 bits |
| 12–15 | UV | U e V compactados em 15 bits mais um bit de sinal do viés |
| 16–19 | Luz e dados | block light, sky light, flags de material e índice de seção |

A posição decodificada permanece relativa à origem inteira da seção. A origem é armazenada separadamente, evitando misturar transformações do mundo com a captura do buffer.

Cada quatro vértices formam um quadrilátero. O adaptador emite dois triângulos (0,1,2) e (2,3,0); uma normal é calculada por quadrilátero. Cores e UVs são mantidos como floats normalizados; os canais de iluminação e os bytes de flags ficam separados por vértice.

Fonte de referência consultada: https://github.com/CaffeineMC/sodium/tree/mc26.3-0.9.2

### Publicação de cena

GeometryMeshSnapshot é uma estrutura imutável Java puro. Ela não mantém referências a Sodium, Minecraft, Fabric, SDL3, LWJGL ou Vulkan. SceneSnapshot passa a conter uma lista destas geometrias, e o adaptador publica a lista do cache junto com a pose da câmera.

A estimativa de memória considera os arrays primitivos, não overhead de objetos da JVM. O cache permanece limitado por seção, tamanho bruto e tamanho decodificado.

### O que ainda não está implementado

- Não há upload para buffers Vulkan.
- Não há BLAS ou TLAS.
- Não há shader de ray tracing.
- Não há apresentação de frame próprio nem escrita em framebuffer do Minecraft.
- A captura cobre o hook de meshing do Sodium; não garante cobrir renderização vanilla, entidades, partículas, Nvidium ou outros caminhos modificados.

## Próximas etapas

1. Confirmar em runtime a captura de várias seções e o comportamento dos limites.
2. Validar substituição e remoção do cache durante movimentos e alterações do mundo.
3. Projetar o upload CPU→GPU usando buffers próprios e sincronização explícita, sem interferir na swapchain de Minecraft.
4. Validar a geometria na GPU antes de iniciar estruturas de aceleração e ray tracing.
