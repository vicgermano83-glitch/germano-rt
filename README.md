# Germano RTX

Mod independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Estado atual:** o JAR inclui o bootstrap Fabric e a ponte JNI SDL3/Vulkan. A biblioteca nativa é compilada para Windows e Linux e embutida no JAR. O mod já faz uma inspeção diagnóstica da janela SDL3 após a inicialização do cliente; o renderizador vanilla continua ativo e ainda não existe apresentação de frames Vulkan nem Ray Tracing no jogo.

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Gradle: **9.8.2**
- Fabric Loom: **1.19-SNAPSHOT**, plugin `net.fabricmc.fabric-loom`
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

## JAR e bibliotecas nativas

O GitHub Actions compila a ponte nativa em duas plataformas:

- Windows x86-64: `germanort.dll`
- Linux x86-64: `libgermanort.so`

As duas bibliotecas são inseridas nos recursos do JAR. Ao iniciar, o mod detecta o sistema operacional, extrai a biblioteca correspondente para a pasta `germanort` da instância e tenta carregá-la. Não é necessário copiar a DLL ou SO manualmente.

Depois que o cliente termina de inicializar, o evento `CLIENT_STARTED` aciona uma inspeção somente de leitura da janela SDL3. O mod registra no log o handle, as flags, a dimensão em pixels e, quando a janela é Vulkan-capable, a lista de extensões Vulkan exigidas pelo SDL3. Essa inspeção não cria uma instância/dispositivo Vulkan, não cria superfície, não apresenta frames e não muda o renderizador vanilla.

Se a janela não tiver sido criada com `SDL_WINDOW_VULKAN`, o log orienta selecionar **Prefer Vulkan** nas configurações gráficas e reiniciar o jogo. Falhas de diagnóstico são registradas como avisos; o caminho vanilla permanece ativo.

## Compilar

Requisitos:

- JDK 25
- Gradle 9.8.2
- CMake 3.24+
- Compilador C++20 ou mais recente
- Vulkan-Headers
- Visual Studio 2022 x64 no Windows ou GCC/Clang no Linux

No CI, os binários nativos são gerados primeiro e baixados como artefatos antes do build Java. Para um build local que inclua a ponte nativa, coloque os binários em `src/main/resources/natives/windows-x86_64/` e `src/main/resources/natives/linux-x86_64/` antes de executar:

```bash
gradle --no-daemon build
```

O JAR é gerado em `build/libs/`.

## O que já funciona e o que falta

- [x] Mod Fabric independente com ID `germanort`.
- [x] Minecraft 26.3 / Java 25 / Loom 1.19.
- [x] Source sets separados para código comum e cliente.
- [x] Ponte JNI compilada em Windows e Linux.
- [x] Detecção de plataforma e extração da biblioteca nativa pelo JAR.
- [x] Build Java e nativo verificado no GitHub Actions.
- [x] Localizar e inspecionar a janela SDL3 após a inicialização do cliente.
- [x] Consultar a flag `SDL_WINDOW_VULKAN` e listar extensões SDL3 quando disponíveis.
- [ ] Validar a inspeção dentro da instância real do Minecraft 26.3.
- [ ] Criar `VkInstance`, `VkDevice`, swapchain e apresentar um frame.
- [ ] Conectar o loop de renderização do Minecraft ao backend.
- [ ] Implementar Ray Tracing e adaptar os shaders.

## Independência do Radiance

O projeto não declara dependência do mod Radiance e não carrega DLL/SO dele. A arquitetura JNI e a biblioteca nativa têm nome e namespace próprios do Germano RTX.

A migração de componentes derivados de Radiance/MCVR continua sujeita às licenças GPL-3.0 e às exceções Apache-2.0/MIT registradas em [docs/THIRD_PARTY_NOTICES.md](docs/THIRD_PARTY_NOTICES.md).

Consulte [docs/PORTING_STATUS.md](docs/PORTING_STATUS.md), [docs/RENDERER_BRIDGE_DESIGN.md](docs/RENDERER_BRIDGE_DESIGN.md) e [native/README.md](native/README.md).
