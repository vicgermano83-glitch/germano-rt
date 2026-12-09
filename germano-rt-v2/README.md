# Germano RTX — nova geração

> Estado: fontes upstream fixadas e projeto Gradle 26.3 preparado. A migração dos mappings/mixins e o renderer nativo ainda estão em andamento.

## Alvo

- Minecraft Java **26.3**
- Fabric Loader **0.20.1**
- Windows x64 primeiro
- Java **25**, Gradle **9.8.2**, Fabric Loom **1.19-SNAPSHOT**
- Fabric API **0.169.0+26.3**
- Mundo Vulkan + interface OpenGL
- ID próprio: `germano_rtx`
- Sem Radiante

## Componentes

| Componente | Função |
| --- | --- |
| [Radiance](upstream/Radiance) | Integração Java com Minecraft/Fabric, mixins, opções e pipeline |
| [MCVR](upstream/MCVR) | Renderer nativo C++23, Vulkan, hardware ray tracing e JNI |
| [Shaderpack-Advanced](upstream/Shaderpack-Advanced) | Fontes dos shaders avançados e configuração dos passes |

Os três repositórios estão fixados em commits específicos como submódulos Git. O código Java do Radiance é usado como ponto de partida; o projeto Gradle novo já usa o fluxo não-remapeador de 26.3.

## O que já está preparado

- Wrapper Gradle 9.8.2 e configuração Fabric 26.3.
- Build Gradle adaptado do projeto Radiance, preservando geração de headers JNI, variantes de UI e validações do binário nativo.
- Manifesto Fabric com ID e nome Germano RTX.
- Submódulos e licença da nova geração.
- Gate que impede produzir JAR enquanto algum teste obrigatório estiver pendente.

## O que ainda impede o JAR

1. Migrar as classes Java de Yarn 1.21.4 para Mojang mappings 26.3.
2. Revisar manualmente os mixins para as alterações do renderizador de 26.3.
3. Gerar os headers JNI da fonte migrada e confirmar a compatibilidade com o MCVR.
4. Compilar `core.dll` para Windows x64.
5. Testar carregamento e renderização numa instância Fabric 26.3 real.

O task `verifyPortCompletion` bloqueia `build` enquanto algum item em `port-status.json` estiver falso. O task `compileJava` continua disponível para diagnóstico durante a migração.

## Compilação (quando a migração estiver pronta)

No Windows, com JDK 25, Git, Visual Studio 2022 C++ x64, CMake e Vulkan SDK instalados:

```powershell
git submodule update --init --recursive
.\gradlew.bat compileJava
```

A compilação nativa do MCVR deve acontecer depois da geração dos headers JNI e instalar os recursos nativos no projeto. O JAR só poderá ser construído após a matriz de testes ficar verde.

## Licença

O código desta nova geração é distribuído sob GPL-3.0, respeitando avisos e licenças de terceiros. A licença MIT existente na raiz continua preservada para os arquivos legados.
