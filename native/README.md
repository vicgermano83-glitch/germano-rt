# Backend nativo

O backend ainda não foi incluído nesta branch. A prioridade é definir uma janela de apresentação compatível com SDL3 antes de portar o restante do renderizador.

## Alvo inicial

- Windows x86-64
- C++23
- CMake
- Visual Studio 2022 / MSVC
- Vulkan SDK e ferramentas de shader, incluindo `glslangValidator`
- SDL3 fornecido pelo ambiente de execução do Minecraft 26.3

## Bloqueio técnico encontrado

O MCVR de referência usa `GLFWwindow*` no contrato interno de janela e procura os símbolos da biblioteca GLFW carregada pelo LWJGL. O Minecraft 26.3 passou a usar SDL3. Esses tipos e APIs não são intercambiáveis.

O Germano RTX não deve simplesmente converter o handle da janela SDL3 para `GLFWwindow*`. O backend precisa de uma implementação de superfície Vulkan que use as APIs SDL3, incluindo consulta das extensões necessárias, criação da superfície e sincronização de tamanho.

## Ordem de integração

1. Definir a abstração de apresentação SDL3.
2. Criar e testar uma superfície Vulkan SDL3 isolada do jogo.
3. Definir as declarações JNI próprias do Germano RTX e gerar os cabeçalhos a partir do código Java.
4. Portar as partes necessárias do MCVR para o backend independente.
5. Integrar o ciclo de resize, apresentação e shutdown.
6. Instalar a biblioteca nativa no JAR do Germano RTX.
7. Tratar falhas de carregamento com fallback seguro para o renderizador vanilla.

O backend não deve depender de uma instalação do mod Radiance. A biblioteca final terá nome, símbolos JNI e ciclo de vida próprios.

## Licenças

O MCVR tem licença principal GPL-3.0, mas seu próprio arquivo de licença lista componentes específicos sob Apache-2.0 e MIT. As exceções e licenças dos submódulos precisam ser preservadas durante a migração. Veja [docs/THIRD_PARTY_NOTICES.md](../docs/THIRD_PARTY_NOTICES.md).
