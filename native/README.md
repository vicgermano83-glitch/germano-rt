# Backend nativo

O backend ainda não foi incluído nesta branch.

## Alvo inicial

- Windows x86-64
- C++23
- CMake
- Visual Studio 2022 / MSVC
- Vulkan SDK e ferramentas de shader, incluindo `glslangValidator`

## Ordem de integração

1. Migrar as declarações JNI da camada Java.
2. Gerar os cabeçalhos JNI com o build Java correspondente a Minecraft 26.3.
3. Portar e compilar as partes necessárias do MCVR.
4. Instalar a biblioteca nativa no JAR do Germano RTX.
5. Tratar falhas de carregamento com fallback seguro para o renderizador vanilla.

O backend não deve depender de uma instalação do mod Radiance. A biblioteca final terá o nome e o ciclo de vida próprios do Germano RTX.

O MCVR tem licença principal GPL-3.0, mas seu próprio arquivo de licença lista diretórios e arquivos com exceções Apache-2.0 e MIT. Essas exceções e as licenças dos submódulos precisam ser preservadas durante a migração.
