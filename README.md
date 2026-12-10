# Germano RTX

Projeto independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Estado desta branch:** bootstrap Fabric configurado. O núcleo Vulkan/Ray Tracing ainda não foi integrado; o mod registra a inicialização e mantém o renderizador vanilla ativo.

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Gradle Wrapper: **9.8.2**
- Fabric Loom: **1.19-SNAPSHOT**, com o plugin `net.fabricmc.fabric-loom` para versões não-obfuscadas
- Fabric Loader: **0.20.1**
- Fabric API: **0.169.0+26.3**

As versões acima acompanham o template oficial do Fabric para a branch 26.3 consultado em dezembro de 2026. Confirme novamente o template antes de atualizar a toolchain no futuro.

O projeto não declara dependência do mod Radiance e não importa classes dele. O objetivo é portar e adaptar os componentes necessários para o namespace próprio `dev.vicgermano.germanort`, sem exigir que o jogador instale Radiance.

## Compilar

É necessário ter o JDK 25 e Gradle 9.8.2 (ou usar o Gradle Wrapper quando os scripts forem adicionados). Na raiz do projeto:

```bash
gradle build
```

O JAR será gerado em `build/libs/`.

Para abrir o ambiente de desenvolvimento:

```bash
gradle runClient
```

## Estado atual

- Projeto Fabric independente com ID `germanort`.
- Source sets separados para código comum e código exclusivo do cliente.
- Configuração para Minecraft 26.3, Java 25 e toolchain atual do Fabric.
- Entrypoint de cliente sem substituição do renderizador vanilla.
- Nenhuma DLL/SO do Radiance é carregada.
- Backend Vulkan/Ray Tracing ainda não conectado.

## Próximas etapas

1. Mapear e portar a camada Java de integração sem reaproveitar hooks incompatíveis.
2. Criar o backend nativo próprio, adaptado ao SDL3 usado pelo Minecraft 26.3.
3. Ligar Java e C++ via JNI e só então ativar os hooks de renderização.
4. Adaptar shaders, materiais, iluminação e pós-processamento.
5. Validar em mundo vazio e depois com entidades, resource packs e mods.

Consulte [docs/PORTING_STATUS.md](docs/PORTING_STATUS.md), [docs/RENDERER_BRIDGE_DESIGN.md](docs/RENDERER_BRIDGE_DESIGN.md) e [native/README.md](native/README.md).

## Nota importante

O arquivo `GERMANO-RTX-ShaderPack-0.1.1.zip` que já existia no repositório foi preservado. Ele é um pacote/configuração de renderização, não substitui o código Java do mod nem o backend nativo.
