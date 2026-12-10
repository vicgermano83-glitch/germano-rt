# Germano RTX

Projeto independente de renderização para **Minecraft Java 26.3 + Fabric**.

> **Estado desta branch:** base do mod configurada. O núcleo Vulkan/Ray Tracing ainda não foi integrado; este código apenas confirma a inicialização do mod e mantém o renderizador vanilla ativo.

## Alvo de desenvolvimento

- Minecraft Java: **26.3**
- Java: **25**
- Gradle: **9.6.0**
- Fabric Loom: **1.17.21**, usando o plugin `net.fabricmc.fabric-loom` para versões não-obfuscadas
- Fabric Loader: **0.20.1** para compilar; o metadata aceita **0.19.5 ou superior**

O projeto não declara dependência do mod Radiance e ainda não importa classes dele. A intenção é portar e adaptar os componentes necessários para o próprio namespace `dev.vicgermano.germanort`, sem exigir que o jogador instale o Radiance.

## Compilar

É necessário ter o JDK 25 e Gradle 9.6.0 instalados. Na raiz do projeto:

```bash
gradle build
```

O JAR será gerado em `build/libs/`.

Para abrir o ambiente de desenvolvimento:

```bash
gradle runClient
```

## O que já existe

- Projeto Fabric separado, com ID `germanort`.
- Entrypoint exclusivo do cliente.
- Configuração de build para Minecraft 26.3 e Java 25.
- Mensagem de inicialização que deixa claro que o backend nativo ainda não está conectado.

## Próximas etapas

1. Confirmar que o mod inicia em uma instância limpa de 26.3.
2. Portar a camada Java de integração de renderização para 26.3.
3. Construir o backend nativo Vulkan/C++ e ligá-lo ao mod via JNI.
4. Adaptar os shaders e os materiais do Germano RTX ao novo backend.
5. Testar compatibilidade e desempenho na RTX 3050.

Consulte [docs/PORTING_STATUS.md](docs/PORTING_STATUS.md) e [native/README.md](native/README.md) antes de avançar para o backend.

## Nota importante

O arquivo `GERMANO-RTX-ShaderPack-0.1.1.zip` que já existia no repositório foi preservado. Ele é um pacote/configuração de renderização, não substitui o código Java do mod nem o backend nativo.
