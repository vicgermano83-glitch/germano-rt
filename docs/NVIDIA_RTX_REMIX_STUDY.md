# Estudo técnico: NVIDIA RTX Remix para Minecraft Java

## Objetivo

Registrar o que o projeto público da NVIDIA pode ensinar ao Germano RTX e separar padrões arquiteturais reutilizáveis de componentes que não são compatíveis com nosso alvo.

Este documento é uma análise de arquitetura. Não adiciona o runtime RTX Remix, não copia código-fonte da NVIDIA e não altera o caminho de renderização do Minecraft.

## O que foi verificado no projeto da NVIDIA

Repositório analisado: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft

Na revisão de 11 de dezembro de 2026, o repositório público declara Minecraft Java 1.21.1 e módulos Fabric, Forge e NeoForge. A NVIDIA organiza o projeto em camadas:

| Camada | Responsabilidade |
|---|---|
| `renderer-core/` | Estado da cena, recursos, filas, orçamento e ordem dos frames, sem dependência do Minecraft ou de loader |
| `versions/1.21.1/minecraft/` | Captura e tradução dos dados específicos do Minecraft |
| `versions/1.21.1/fabric/` | Registro de hooks e adaptação estreita para Fabric |
| `rtxremix-java/` | Fachada Java e ponte JNI para a API C do Remix |
| integração gráfica do host | Janela, API gráfica, transferência de framebuffer, sincronização e apresentação |
| `packaging/` | Runtime, bibliotecas e distribuição |

O projeto também separa a ordem de um frame da implementação do host. O coordenador define as fases de captura; o host fornece as operações concretas. A sessão nativa tem um ciclo de vida explícito de inicialização, submissão, apresentação e encerramento.

A captura não se limita a chunks: a integração da NVIDIA trabalha com terreno, entidades, entidades de bloco, partículas, câmera, luzes, céu, nuvens e efeitos climáticos. Para terreno, o código transforma a geometria de seções em dados de malha e mantém contratos explícitos de propriedade e liberação dos buffers.

## O que NÃO devemos importar diretamente

O RTX Remix não é uma biblioteca Vulkan genérica que possamos anexar ao nosso projeto.

- O wrapper Java/JNI do Remix é uma fachada para a API C do runtime nativo. Ele não contém, por si só, o renderer de path tracing.
- O wrapper carrega o runtime do Remix por meio de `d3d9.dll`; o runtime e seus componentes têm termos de licença próprios.
- A integração gráfica publicada para Minecraft 1.21.1 usa o contrato de janela e framebuffer daquele alvo. O código consultado usa GLFW/Win32 e interoperabilidade OpenGL/Vulkan com semáforos e recursos compartilhados.
- Nosso alvo é Minecraft 26.3, Java 25, Fabric e a janela SDL3. Os contratos de janela, versão, ciclo gráfico e sincronização são diferentes.

Consequentemente, não devemos copiar a ponte JNI do Remix, carregar `d3d9.dll`, presumir handles GLFW, importar o código de interop OpenGL do alvo 1.21.1 ou declarar o runtime Remix como dependência do Germano RTX.

## O que vale aproveitar como padrão de engenharia

1. **Separar captura de renderização.** O código que lê blocos, entidades e texturas não deve criar objetos Vulkan nem decidir como apresentar o frame.
2. **Manter um núcleo independente.** Tipos de cena, snapshots, materiais, geometria e regras de ciclo de vida devem evitar imports de Minecraft, Fabric, SDL3, LWJGL e Vulkan.
3. **Ter adaptadores versionados.** A camada 26.3 converte os dados reais do jogo para os contratos neutros do núcleo; o módulo Fabric registra os hooks necessários.
4. **Definir a integração gráfica como contrato do host.** O host é o único responsável pela janela, instância/dispositivo disponíveis, recursos de saída, sincronização, resize e apresentação.
5. **Tratar propriedade e liberação de recursos explicitamente.** Cada buffer e recurso nativo deve ter um dono definido, uma regra de transferência e um caminho de encerramento, inclusive em falhas parciais.
6. **Ordenar o trabalho por fases e medir.** Captura de terreno, entidades, luzes e submissão precisam de fases previsíveis, limites de memória e métricas para evitar que o trabalho de captura bloqueie o frame.

## Arquitetura proposta para o Germano RTX

A divisão inicial recomendada é:

- `core/scene`: contratos Java independentes para geometria capturada, materiais, transformações, luzes e snapshots de frame.
- `versions/26.3/minecraft`: leitura de dados e captura específica do Minecraft 26.3.
- `fabric`: registro de eventos e mixins, sem duplicar regras de cena.
- `host/sdl3-vulkan`: acesso às capacidades gráficas reais do jogo e fronteira de sincronização/apresentação.
- `nativebridge`: JNI mínimo, com cabeçalhos gerados e verificação de assinatura/ABI.
- `native/renderer-vulkan`: recursos Vulkan e, em fases posteriores, o render graph e os shaders do Germano RTX.

Os nomes são uma proposta de organização, não diretórios já implementados.

## Implementação: Beta 1.6 — Scene Capture Foundation

A Beta 1.6 implementa a primeira fatia desta arquitetura no Germano RTX:

- contratos Java puros para vetores, câmera, materiais, malhas, luzes e snapshots de cena;
- buffers de malha com cópias defensivas para evitar mutação após publicação;
- validação de IDs e referências entre malhas e materiais;
- builder de uso único para publicar cada snapshot;
- testes JUnit 5 para integridade e imutabilidade.

O código fica em `src/main/java/dev/vicgermano/germanort/core/scene/`; a especificação está em [SCENE_CAPTURE_FOUNDATION.md](SCENE_CAPTURE_FOUNDATION.md). Esta é apenas a camada de dados: ainda não captura mundo real nem altera o renderer vanilla.

## Próxima etapa recomendada: Beta 1.7 — Minecraft Capture Adapter

1. Inspecionar os pontos de captura públicos/estáveis do Minecraft 26.3 e Fabric.
2. Criar um adaptador pequeno que leia uma fonte controlada de geometria do cliente e produza um `SceneSnapshot`.
3. Inicialmente registrar contagens e métricas, sem enviar dados ao Vulkan e sem mudar a imagem.
4. Testar entradas/saídas de mundo, recarga de recursos, unload de chunks e encerramento.
5. Medir custo de cópia e memória antes de selecionar buffers diretos ou uploads nativos.

O modo seguro permanece padrão. A integração de renderização só avança depois que a captura tiver ownership, métricas e ciclo de vida comprovados.

## Critério de segurança para avançar

- O jogo continua renderizando normalmente no modo padrão.
- Nenhuma janela auxiliar é criada.
- Nenhum recurso Vulkan de diagnóstico é criado durante a inicialização normal.
- Falha ou ausência da ponte deixa o Minecraft no caminho vanilla.
- Cada fase nova tem logs e testes que comprovam o que realmente aconteceu; compilar um JAR, sozinho, não comprova apresentação de frames.

## Licença e atribuição

O repositório público `rtx-remix-minecraft` declara licença Apache-2.0 para o código do mod e da ponte Java/JNI; o runtime RTX Remix e componentes de terceiros têm termos separados. Este documento usa o repositório como referência de arquitetura e não incorpora código-fonte dele.

Se uma futura mudança copiar ou adaptar código Apache-2.0, ela deverá manter os avisos de copyright, a licença e a atribuição exigida. Cada dependência nativa deverá ter sua própria revisão de licença.

## Fontes consultadas

- NVIDIA RTX Remix para Minecraft: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft
- Arquitetura multi-loader: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/docs/MULTI_LOADER_ARCHITECTURE.md
- Ponte Java/JNI: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/rtxremix-java/README.md
- Integração gráfica OpenGL: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/versions/1.21.1/minecraft/main/java/com/nvidia/rtxremix/minecraft/gl/MinecraftOpenGlGraphicsIntegration.java
- Coordenador de frames: https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/renderer-core/src/com/nvidia/rtxremix/core/RendererFrameCoordinator.java
- Anúncio oficial da NVIDIA: https://www.nvidia.com/pt-br/geforce/news/remix-1-6-dlss-5-comfyui-2-0-minecraft-rtx-beta/
