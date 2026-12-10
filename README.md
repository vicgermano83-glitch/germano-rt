# Germano RTX

Mod independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Versão atual:** 0.2.0-beta.1.2 (Beta 1.2 — Offscreen Resource Probe). O modo padrão carrega a ponte JNI do Germano RTX, mas não chama APIs SDL3/Vulkan extras durante a inicialização. O renderizador e a swapchain originais do Minecraft permanecem sob controle exclusivo do jogo.

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Fabric Loom: **1.19-SNAPSHOT**
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## Modo padrão: Stability Fix

A Beta 1.1 mantém o carregamento da biblioteca nativa empacotada no JAR, mas não obtém o handle da janela SDL3, não consulta extensões Vulkan, não cria uma segunda `VkInstance`, `VkSurfaceKHR`, `VkDevice`, swapchain ou janela auxiliar durante a inicialização normal.

Essa alteração reduz a interação do Germano RTX com o caminho gráfico do Minecraft ao mesmo nível de bootstrap da Alpha.5. Ela é uma medida de isolamento e diagnóstico; não prova, por si só, qual componente causou a tela preta observada na Beta 1.

## Diagnóstico experimental (desativado por padrão)

O teste Vulkan da Beta 1 foi mantido para desenvolvimento, mas só é executado quando a propriedade JVM abaixo é definida:

```text
-Dgermanort.enableVulkanDiagnostics=true
```

Não habilite essa propriedade no perfil de uso normal. O teste cria recursos SDL3/Vulkan adicionais e existe apenas para investigação controlada. Ele não apresenta frames e não substitui o renderer vanilla.

## Bibliotecas nativas

O GitHub Actions compila a ponte nativa para Windows x86-64 (`germanort.dll`) e Linux x86-64 (`libgermanort.so`). As duas bibliotecas são incluídas nos recursos do JAR; o mod seleciona e extrai a correspondente ao sistema operacional.

## Histórico técnico

- Alpha.5: carregamento JNI e probes de instância, superfície, GPU, dispositivo e filas Vulkan foram validados na máquina de desenvolvimento.
- Beta 1: a swapchain de teste em janela auxiliar foi criada e enumerou três imagens no log enviado. A execução do jogo, porém, apresentou tela preta e foi encerrada à força.
- Beta 1.1: os diagnósticos extras ficaram desligados por padrão para recuperar a inicialização estável.
- Beta 1.2: o diagnóstico opt-in cria `VkImageView` para cada imagem da swapchain auxiliar oculta e destrói esses views antes da swapchain. Não adquire imagens, não submete comandos e não apresenta frames.

## Próximas etapas

- [x] Preservar o carregamento da biblioteca nativa sem inicializar recursos gráficos extras por padrão.
- [x] Tornar os diagnósticos Vulkan opt-in.
- [ ] Reproduzir e isolar a regressão visual da Beta 1 com testes controlados.
- [x] Criar e destruir `VkImageView` para cada imagem da swapchain auxiliar, em diagnóstico opt-in.
- [ ] Criar recursos de sincronização em um alvo de teste isolado.
- [ ] Adquirir uma imagem e submeter um primeiro comando Vulkan de teste.
- [ ] Apresentar um frame de teste fora do caminho de renderização normal do Minecraft.
- [ ] Planejar integração com o loop de renderização do jogo somente após validação independente.

## Independência do Radiance

O projeto não declara dependência de runtime do Radiance e não carrega DLL/SO dele. A reutilização futura de componentes derivados de Radiance/MCVR continua sujeita às licenças e avisos de terceiros em [docs/THIRD_PARTY_NOTICES.md](docs/THIRD_PARTY_NOTICES.md).

Consulte [docs/PORTING_STATUS.md](docs/PORTING_STATUS.md), [docs/RENDERER_BRIDGE_DESIGN.md](docs/RENDERER_BRIDGE_DESIGN.md) e [native/README.md](native/README.md).
