# Scene Capture Foundation — Beta 1.6

## Objetivo da versão

Criar um formato neutro para publicar os dados de uma cena capturada, sem iniciar Vulkan, tocar na janela SDL3 ou substituir a renderização do Minecraft.

Esta camada é a fronteira entre o futuro adaptador Minecraft 26.3 e o núcleo do Germano RTX.

## Pacote Java

Código: `src/main/java/dev/vicgermano/germanort/core/scene/`

| Tipo | Responsabilidade |
|---|---|
| `Vec3` | Vetor 3D imutável; rejeita valores não finitos |
| `CameraSnapshot` | Posição, direção, vetor para cima, FOV e planos de corte |
| `MaterialSnapshot` | Cor base, opacidade, metalicidade, rugosidade, emissão e chaves de textura |
| `MeshSnapshot` | Posições, normais, UVs e índices triangulados |
| `LightSnapshot` | Luz pontual ou direcional |
| `SceneSnapshot` | Pacote imutável de câmera, materiais, malhas e luzes para um frame |
| `SceneSnapshotBuilder` | Builder de uso único para compor e publicar um snapshot |

Os tipos não importam classes do Minecraft/Fabric nem tipos SDL3, LWJGL ou Vulkan. Assim, o contrato pode ser testado sem abrir o jogo ou carregar a biblioteca nativa.

## Integridade e propriedade dos dados

- Todos os valores numéricos precisam ser finitos.
- Câmeras inválidas, como vetores de direção e de cima paralelos, são rejeitadas.
- Parâmetros normalizados de material e cor precisam ficar no intervalo `[0, 1]`.
- Malhas precisam ter ao menos um triângulo, posições/normais/UVs com contagens consistentes e índices dentro do buffer.
- Os arrays da malha são copiados na criação e também quando consultados.
- As listas de materiais, malhas e luzes são copiadas e publicadas como listas imutáveis.
- IDs devem ser únicos por tipo de recurso; toda malha deve referenciar um material existente.
- O builder só pode publicar um snapshot uma vez.

A cópia defensiva evita que um buffer de captura seja reutilizado ou alterado enquanto uma fase posterior do renderer ainda consome o frame.

## Testes

Os testes ficam em `src/test/java/dev/vicgermano/germanort/core/scene/` e são executados pelo Gradle com JUnit 5. O task `build` executa o task `test` como parte do ciclo padrão do Gradle.

Cobertura atual:
- criação de cena válida e contagem de recursos;
- cópia defensiva dos buffers;
- imutabilidade das listas publicadas;
- referências de material inexistentes e IDs duplicados;
- índices inválidos;
- câmera degenerada e parâmetros de material inválidos;
- builder de uso único.

## Limites deliberados da Beta 1.6

Esta versão não:
- lê blocos, chunks, entidades, partículas ou texturas do mundo;
- instala mixins de captura;
- cria VkInstance, VkDevice, VkSurfaceKHR, swapchain, semáforos ou image views;
- envia comandos ou apresenta frames;
- altera o framebuffer ou o loop de renderização vanilla.

Essas limitações são intencionais. Primeiro precisamos validar o formato de dados e os contratos sem introduzir regressões gráficas.

## Próximos passos

1. Inspecionar os pontos de captura de geometria no Minecraft 26.3/Fabric e escolher hooks estreitos.
2. Criar um adaptador que transforme dados capturados em `SceneSnapshot`, inicialmente apenas para diagnóstico e contagem.
3. Verificar que o snapshot pode ser produzido e descartado sem segurar objetos mutáveis do jogo.
4. Medir custo de cópia e memória antes de decidir por buffers diretos, arenas ou upload nativo.
5. Somente depois disso, planejar o primeiro passe Vulkan usando o caminho gráfico do próprio Minecraft, com sincronização e apresentação explicitamente validadas.

A renderização vanilla permanece responsável pela imagem na tela em todas essas etapas.
