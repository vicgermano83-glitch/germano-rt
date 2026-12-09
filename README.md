# Germano RTX

Projeto de renderização para Minecraft Java. O repositório mantém a versão antiga e desenvolve a próxima geração em uma pasta separada.

## Versões

- **0.1.1 (legado):** arquivos originais preservados, sem alterações.
- **0.2.0-alpha.1 (em desenvolvimento):** [Germano RTX v2](germano-rt-v2/README.md), na branch `germano-rt-radiance-port`.

A nova geração reaproveita a arquitetura aberta Radiance + MCVR e o shaderpack Advanced, com identidade própria do Germano RTX. Ela **não usa Radiante** como dependência.

## Estado real do projeto

A branch já contém os três upstreams fixados, a configuração Gradle/Fabric para 26.3, o wrapper Gradle 9.8.2, o manifesto próprio e uma barreira de segurança para impedir empacotamento prematuro.

**Ainda não existe JAR funcional para Minecraft 26.3.** O código Java herdado do Radiance é de 1.21.4 e precisa ser migrado dos nomes Yarn para os nomes Mojang de 26.3; os mixins, o contrato JNI e a DLL Windows também precisam ser ajustados e testados.

Veja [o plano técnico e a matriz de testes](germano-rt-v2/PORTING.md).

## Checkout completo

Clone a branch com os submódulos:

```powershell
git clone --branch germano-rt-radiance-port --recurse-submodules https://github.com/vicgermano83-glitch/germano-rt.git
cd germano-rt/germano-rt-v2
```

Se já tiver clonado sem os submódulos:

```powershell
git submodule update --init --recursive
```

O pré-teste fica em `germano-rt-v2/scripts/Test-PortTarget.ps1`. O build final só será liberado quando todas as verificações de port estiverem concluídas.
