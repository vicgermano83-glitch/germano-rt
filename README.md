# Germano RTX

Mod independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Versão em desenvolvimento:** 0.2.0-beta.1.7 (Minecraft Capture Adapter). O adaptador captura a pose dos olhos/direção do jogador e acompanha o ciclo de carregamento de chunks. Ele ainda não captura malhas dos modelos de blocos ou entidades.

## Beta 1.7 — Minecraft Capture Adapter

A Beta 1.7 conecta os eventos públicos do Fabric à estrutura neutra de cenas criada na Beta 1.6:

- Captura periódica da posição dos olhos e direção de visão do jogador.
- Contagem de eventos de carregamento/descarregamento de chunks.
- Publicação de snapshots imutáveis com frame ID e revisão do mundo.
- Nenhuma leitura em massa de blocos ou seções de chunks.
- Nenhum mixin no renderer, nenhuma alteração de framebuffer e nenhuma chamada Vulkan adicional.

**Importante:** esta etapa captura contexto de cena, não a geometria renderizada. O snapshot ainda contém zero malhas; o log informa isso explicitamente. A próxima etapa deve estudar o pipeline de extração de modelos/mesh do Minecraft e produzir uma malha de diagnóstico pequena, sem substituir o renderer atual.

## Beta 1.6 — Scene Capture Foundation

A Beta 1.6 introduziu contratos de cena em Java puro, sem dependências de Minecraft, Fabric, SDL3, LWJGL ou Vulkan:

- `Vec3`: valor vetorial imutável e validado.
- `CameraSnapshot`: pose e parâmetros de câmera.
- `MaterialSnapshot`: cor base, opacidade, metalicidade, rugosidade, emissão e chaves de textura.
- `MeshSnapshot`: buffers de posição, normal, UV e índices, com cópias defensivas e validação.
- `LightSnapshot`: fontes de luz pontuais e direcionais.
- `SceneSnapshot` / `SceneSnapshotBuilder`: publicação de um frame imutável, com IDs únicos e referências de materiais verificadas.

Detalhes: [Scene Capture Foundation](docs/SCENE_CAPTURE_FOUNDATION.md) e [Minecraft Capture Adapter](docs/MC_CAPTURE_ADAPTER.md).

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loom: **1.19-SNAPSHOT**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## Modo gráfico seguro

O modo padrão carrega a biblioteca nativa empacotada no JAR, mas não obtém o handle da janela SDL3, não consulta extensões Vulkan e não cria instâncias, superfícies, dispositivos, swapchains ou janelas auxiliares extras. O Minecraft mantém o controle do renderer e da apresentação.

O adaptador de cena usa apenas eventos de tick/chunk e getters de posição/direção do jogador. Ele não chama o backend gráfico.

## Diagnósticos Vulkan experimentais

Os diagnósticos anteriores continuam opt-in:

```text
-Dgermanort.enableVulkanDiagnostics=true
```

O teste isolado completo exige também:

```text
-Dgermanort.enableIsolatedSwapchainProbe=true
```

**Não habilite essas propriedades no perfil normal.** A execução com janela auxiliar permanece experimental, pois já houve regressão visual em testes anteriores.

## Bibliotecas nativas

O GitHub Actions compila a ponte nativa para Windows x86-64 (germanort.dll) e Linux x86-64 (libgermanort.so). As duas bibliotecas são incluídas nos recursos do JAR.

O ícone Fabric é armazenado como PNG base64 no repositório e decodificado pelo workflow de build para o caminho declarado em `fabric.mod.json`.

## Próximos passos

- [x] Criar um formato neutro de cena.
- [x] Capturar a pose básica do jogador e eventos de ciclo de vida de chunks.
- [ ] Capturar uma malha real de bloco a partir do pipeline de modelos do Minecraft.
- [ ] Validar texturas e metadados de materiais sem varredura excessiva.
- [ ] Medir custo de captura e memória.
- [ ] Projetar upload de geometria com sincronização explícita antes de qualquer frame próprio.
