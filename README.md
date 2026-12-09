# Germano RTX

Projeto de renderização para Minecraft Java. O repositório mantém a versão antiga e desenvolve a próxima geração em uma pasta separada.

## Versões

- **0.1.1 (legado):** os arquivos ZIP existentes permanecem preservados.
- **Nova geração:** desenvolvimento em [`germano-rt-v2/`](germano-rt-v2/README.md), na branch `germano-rt-radiance-port`.

A nova geração usa a arquitetura de código aberto do Radiance + MCVR, com identidade e integração próprias do Germano RTX. Ela **não usa Radiante** como dependência.

## Situação

A base upstream foi fixada, mas ainda não existe um JAR funcional para Minecraft 26.3. O código Java do Radiance no commit fixado ainda declara Minecraft 1.21.4. A porta para 26.3 precisa acontecer antes de qualquer build ser apresentado como compatível.

Veja [o estado da porta e as etapas técnicas](germano-rt-v2/PORTING.md).

## Checkout completo

Clone a branch de desenvolvimento com os submódulos:

```powershell
git clone --branch germano-rt-radiance-port --recurse-submodules https://github.com/vicgermano83-glitch/germano-rt.git
```

Se o repositório já estiver clonado:

```powershell
git submodule update --init --recursive
```

O script de pré-verificação fica em `germano-rt-v2/scripts/Test-PortTarget.ps1`. Ele bloqueia intencionalmente o processo enquanto a fonte Java continuar apontando para uma versão diferente de 26.3.
