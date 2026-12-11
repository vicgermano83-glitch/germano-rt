# Estado do port para Minecraft 26.3

## Diagnóstico confirmado

O Radiance é dividido em três partes, não em um único shader:

1. **Radiance:** mod Java que conecta o jogo ao renderizador.
2. **MCVR:** backend nativo C++/Vulkan que executa a renderização do mundo.
3. **Shaderpack-Advanced:** fontes GLSL do pacote de shaders avançado.

O projeto Germano RTX tem sua própria ponte SDL3/Vulkan, sem dependência de runtime do Radiance. A reutilização futura de código continua sujeita às licenças e avisos de terceiros.

## Toolchain desta branch

- Minecraft **26.3**
- Java **25**
- Gradle **9.8.2**
- Fabric Loom **1.19-SNAPSHOT**, plugin net.fabricmc.fabric-loom
- Fabric Loader **0.20.1**
- Fabric API **0.169.0+26.3**

## Mudanças relevantes em 26.3

- Minecraft 26.1+ usa classes não-obfuscadas; o plugin correto do Loom é net.fabricmc.fabric-loom.
- Minecraft 26.3 usa **SDL3** para janela, entrada e integração com a plataforma, no lugar do GLFW.
- Não é seguro enviar um handle SDL3 para código JNI antigo que espera GLFWwindow*; o Germano RTX usa as APIs SDL3 para obter extensões Vulkan e criar sua superfície.

## Plano de migração

### Fase 1 — base independente (concluída)

- [x] Criar o mod Fabric com ID próprio: germanort.
- [x] Fixar o alvo em Minecraft 26.3.
- [x] Separar source sets comuns e exclusivos do cliente.
- [x] Não declarar nem carregar o mod Radiance como dependência.
- [x] Manter o renderizador vanilla ativo enquanto a integração está incompleta.

### Fase 2 — contrato e diagnóstico da janela (concluída)

- [x] Definir uma API Java própria no namespace dev.vicgermano.germanort.
- [x] Criar uma ponte JNI própria para consultar a janela SDL3 e as extensões Vulkan.
- [x] Acionar o diagnóstico pelo evento Fabric ClientLifecycleEvents.CLIENT_STARTED.

### Fase 3 — recursos Vulkan diagnósticos (experimental)

- [x] Criar e destruir instância, superfície e dispositivo em testes controlados.
- [x] Separar o teste auxiliar da janela principal.
- [x] Implementar a criação/destruição de VkImageView para a swapchain auxiliar.
- [ ] Validar em runtime o estágio de VkImageViews e o smoke test JNI na DLL atual.
- [ ] Criar sincronização, adquirir imagem e submeter comandos num alvo de teste isolado.
- [ ] Apresentar um frame de teste fora do caminho de renderização normal do Minecraft.

### Fase 4 — integração com Minecraft e shaders

- [ ] Capturar geometria real de blocos e entidades.
- [ ] Adaptar materiais, iluminação, céu, água, sombras e pós-processamento.
- [ ] Testar com resource packs e mods.

## Beta 1.6 — Scene Capture Foundation

A Beta 1.6 criou estruturas imutáveis para câmera, materiais, malhas, luzes e snapshots. Os testes automatizados validam seus contratos. A versão não captura o mundo real; nenhum hook de renderização foi instalado.

Especificação: [SCENE_CAPTURE_FOUNDATION.md](SCENE_CAPTURE_FOUNDATION.md).

## Beta 1.7 — Minecraft Capture Adapter

A Beta 1.7 registra hooks públicos de lifecycle do Fabric: tick do cliente e carga/descarga de chunks. Publica snapshots de contexto com pose ocular/direção do jogador, frame ID e revisão dos eventos de chunk. A contagem de chunks é aproximada e não representa buffers enviados ao GPU.

O snapshot ainda tem zero malhas. A próxima etapa deve integrar-se ao pipeline de extração de geometria do renderer ativo, sem pressupor compatibilidade interna entre Sodium, Nvidium e o renderer vanilla.

Especificação: [MC_CAPTURE_ADAPTER.md](MC_CAPTURE_ADAPTER.md).
