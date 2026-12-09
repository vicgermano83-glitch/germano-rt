# Germano RTX — nova geração

> Estado: integração das fontes upstream concluída; porta para Minecraft 26.3 ainda pendente.

## Objetivo inicial

- Minecraft Java **26.3**
- **Fabric**
- Windows x64 como primeira plataforma
- Renderer de mundo em Vulkan, com UI OpenGL
- Integração gráfica independente de Radiante
- Identidade, opções e apresentação próprias do Germano RTX

## Componentes

| Componente | Função |
| --- | --- |
| [Radiance](upstream/Radiance) | Integração Java com Minecraft/Fabric, mixins, opções e pipeline |
| [MCVR](upstream/MCVR) | Renderer nativo C++23, Vulkan, hardware ray tracing e JNI |
| [Shaderpack-Advanced](upstream/Shaderpack-Advanced) | Fontes dos shaders avançados e configuração dos passes |

Os três repositórios estão fixados em commits específicos como submódulos Git. Isso torna a origem do código reproduzível e evita acompanhar mudanças upstream sem revisão.

## Bloqueio atual de compatibilidade

A versão fixada do Radiance declara em `gradle.properties`:

- Minecraft: `1.21.4`
- Yarn: `1.21.4+build.8`
- Fabric Loader: `0.16.9`
- Fabric API: `0.110.5+1.21.4`

Logo, essa fonte ainda **não compila como um mod 26.3**. O README upstream indica 26.x como porta em andamento, mas o commit atual usado aqui ainda é a release 0.1.6 para 1.21.4.

O teste `scripts/Test-PortTarget.ps1` falha de propósito enquanto essa divergência existir. Não vamos gerar um JAR com metadados 26.3 em cima de APIs/mixins de 1.21.4.

## Pipeline de desenvolvimento

1. Portar a camada Java do Radiance para as APIs, mappings, Fabric Loader e Fabric API de 26.3.
2. Compilar a camada Java para gerar os headers JNI da versão correta.
3. Confirmar que as assinaturas JNI continuam alinhadas com o MCVR; adaptar o lado C++ se necessário.
4. Compilar o renderer nativo Windows x64 com MSVC 2022, C++23, CMake e ferramentas de shader do Vulkan SDK.
5. Integrar e validar os shaders com a mesma interface usada pelo MCVR.
6. Só então aplicar a identidade Germano RTX, testar em jogo e empacotar o JAR junto da DLL nativa correspondente.

## Layout

```text
germano-rt-v2/
  upstream/
    Radiance/             # submódulo, commit fixado
    MCVR/                 # submódulo, commit fixado
    Shaderpack-Advanced/  # submódulo, commit fixado
  scripts/
    Test-PortTarget.ps1
  LICENSE
  PORTING.md
  UPSTREAMS.md
  port-target.json
```

## Licença

O código desta nova geração é distribuído sob GPL-3.0, respeitando os avisos e licenças de terceiros mantidos pelos projetos upstream. A licença MIT existente na raiz continua preservada para o material legado; a licença GPL deste diretório aplica-se à nova geração.
