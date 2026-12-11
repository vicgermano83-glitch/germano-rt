# Germano RTX

Mod independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Versão atual:** 0.2.0-beta.1.6 (Beta 1.6 — Scene Capture Foundation). O modo padrão continua carregando a ponte JNI sem criar recursos gráficos SDL3/Vulkan extras. O renderizador e a swapchain originais do Minecraft permanecem sob controle exclusivo do jogo.

## Beta 1.6 — Scene Capture Foundation

A Beta 1.6 introduz contratos de cena em Java puro, sem dependências de Minecraft, Fabric, SDL3, LWJGL ou Vulkan:

- `Vec3`: valor vetorial imutável e validado.
- `CameraSnapshot`: pose e parâmetros de câmera.
- `MaterialSnapshot`: cor base, opacidade, metalicidade, rugosidade, emissão e chaves de textura.
- `MeshSnapshot`: buffers de posição, normal, UV e índices, com cópias defensivas e validação.
- `LightSnapshot`: fontes de luz pontuais e direcionais.
- `SceneSnapshot` / `SceneSnapshotBuilder`: publicação de um frame imutável, com IDs únicos e referências de materiais verificadas.

Os testes automatizados validam imutabilidade, buffers, câmera, materiais e integridade das referências. Esta versão ainda não captura dados do mundo nem altera a renderização vanilla. Nenhuma janela SDL3 ou recurso Vulkan adicional é criado pelo caminho padrão.

Detalhes dos contratos e testes: [Scene Capture Foundation](docs/SCENE_CAPTURE_FOUNDATION.md).\n\n## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loom: **1.19-SNAPSHOT**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## Modo padrão: estabilidade

O modo padrão carrega a biblioteca nativa empacotada no JAR, mas não obtém o handle da janela SDL3, não consulta extensões Vulkan e não cria uma segunda VkInstance, VkSurfaceKHR, VkDevice, swapchain ou janela auxiliar durante a inicialização normal.

Essa proteção reduz a interação do Germano RTX com o caminho gráfico do Minecraft. Ela não prova, por si só, qual componente causou a tela preta observada durante o teste da Beta 1.

## Diagnóstico experimental em etapas (desativado por padrão)

A Beta 1.5 separa o teste completo da janela de Minecraft. Quando as duas propriedades estão ativas, o teste cria uma janela auxiliar, uma VkInstance e uma superfície independentes; não consulta nem cria objetos Vulkan para a janela principal.

**Etapa 1 — janela principal, instância/superfície e dispositivo da superfície do Minecraft:**

```text
-Dgermanort.enableVulkanDiagnostics=true
```

**Teste completo independente — janela SDL3 auxiliar oculta, VkInstance/superfície próprios, dispositivo/swapchain e VkImageViews:**

```text
-Dgermanort.enableVulkanDiagnostics=true
-Dgermanort.enableIsolatedSwapchainProbe=true
```

Use as propriedades somente em uma instância de teste duplicada no Modrinth. A segunda propriedade só funciona junto com a primeira. Antes de criar a janela auxiliar, o mod faz um smoke test de vínculo JNI dos métodos de criação/destruição de VkImageView usando argumentos inválidos que são rejeitados antes de qualquer chamada Vulkan. O teste completo não adquire imagens, não submete comandos e não apresenta frames.

Se o Minecraft iniciar em OpenGL, a janela SDL3 não terá SDL_WINDOW_VULKAN. Nesse caso, a Beta 1.3 encerra o diagnóstico antes de criar qualquer objeto Vulkan do Germano RTX e informa claramente que o teste de image views não foi executado. Isso é um encerramento seguro, não uma falha de VkImageView.

## Bibliotecas nativas

O GitHub Actions compila a ponte nativa para Windows x86-64 (germanort.dll) e Linux x86-64 (libgermanort.so). As duas bibliotecas são incluídas nos recursos do JAR; o mod seleciona e extrai a correspondente ao sistema operacional.

## Histórico técnico

- Alpha.5: probes de instância, superfície, GPU, dispositivo e filas Vulkan foram validados na máquina de desenvolvimento.
- Beta 1: uma swapchain de teste em janela auxiliar enumerou três imagens, mas o jogo apresentou tela preta durante o teste.
- Beta 1.1: diagnósticos extras desligados por padrão; o usuário confirmou a inicialização normal novamente.
- Beta 1.2: o diagnóstico opt-in passou a criar VkImageView para cada imagem da swapchain auxiliar.
- Beta 1.3: diagnóstico dividido em duas propriedades; logs identificam as etapas concluídas e o estágio onde uma falha ocorre. Em OpenGL, a rotina encerra antes da criação de objetos Vulkan.
- Beta 1.4: corrigido o vínculo C/JNI das funções de criação e destruição de VkImageView. O CMake agora gera o cabeçalho JNI a partir da classe Java e o inclui na compilação nativa para detectar divergências de assinatura. A compilação ainda precisa ser confirmada em runtime.
- Beta 1.5: o teste completo cria sua própria janela SDL3, VkInstance, VkSurfaceKHR, VkDevice, swapchain e image views. Ele não reutiliza a VkInstance nem a janela do Minecraft. Um smoke test JNI confirma que os dois métodos nativos de image view resolvem antes do teste.

O log de teste mais recente mostrou uma inicialização em Vulkan com ImmediatelyFast presente e outra inicialização em OpenGL sem ele. A segunda entrou e saiu do mundo normalmente, mas não executou o teste de swapchain/image views. Isso torna o backend gráfico uma variável importante para investigar; ainda não identifica sozinho a causa da tela preta anterior.

## Próximas etapas

- [x] Preservar a inicialização padrão sem recursos gráficos adicionais.
- [x] Tornar os diagnósticos Vulkan opt-in.
- [x] Separar a validação da superfície principal do teste de swapchain auxiliar.
- [x] Registrar o progresso das cinco fases do teste isolado.
- [x] Criar e destruir VkImageView antes da swapchain, em diagnóstico opt-in.
- [ ] Validar em runtime o estágio 5/5 de VkImageViews e o smoke test JNI na DLL recompilada.
- [ ] Reproduzir e isolar a regressão visual da Beta 1 com testes controlados.
- [ ] Criar recursos de sincronização em um alvo de teste isolado.
- [ ] Adquirir uma imagem e submeter um primeiro comando Vulkan de teste.
- [ ] Apresentar um frame de teste fora do caminho de renderização normal do Minecraft.
- [ ] Planejar integração com o loop de renderização do jogo somente após validação independente.

## Independência do Radiance

O projeto não declara dependência de runtime do Radiance e não carrega DLL/SO dele. A reutilização futura de componentes derivados de Radiance/MCVR continua sujeita às licenças e avisos de terceiros em docs/THIRD_PARTY_NOTICES.md.

## Pesquisa: NVIDIA RTX Remix

O projeto oficial da NVIDIA foi analisado como referência de arquitetura, não como dependência de runtime. As conclusões, diferenças de compatibilidade e o desenho proposto para o Germano RTX estão em [docs/NVIDIA_RTX_REMIX_STUDY.md](docs/NVIDIA_RTX_REMIX_STUDY.md).

Consulte também docs/PORTING_STATUS.md, docs/RENDERER_BRIDGE_DESIGN.md e native/README.md.
