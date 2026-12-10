# Estado do port para Minecraft 26.3

## Diagnóstico confirmado

O Radiance é dividido em três partes, não em um único shader:

1. **Radiance:** mod Java que conecta o jogo ao renderizador.
2. **MCVR:** backend nativo C++/Vulkan que executa a renderização do mundo.
3. **Shaderpack-Advanced:** fontes GLSL do pacote de shaders avançado.

O README atual do Radiance lista fontes prontas para Minecraft 1.20.1, 1.21.1 e 1.21.4. A série 26.x aparece como port em andamento. A configuração principal do branch `main` ainda aponta para Minecraft 1.21.4, então não é correto simplesmente compilar esse branch como se fosse 26.3.

## Mudanças relevantes em 26.3

- O jogo 26.1+ usa classes não-obfuscadas; o Loom apropriado usa o plugin ID `net.fabricmc.fabric-loom`, não o plugin antigo de remapeamento.
- O ambiente de desenvolvimento usa Java 25.
- A documentação do Fabric para 26.3 recomenda Loom 1.17 e Gradle 9.6.0.
- O Minecraft 26.3 substituiu GLFW por SDL em partes de gerenciamento de janela e entrada. Isso precisa ser levado em conta ao portar a integração nativa e os pontos de entrada de renderização.

## Plano de migração

### Fase 1 — base independente (esta branch)

- Criar o mod Fabric com ID próprio: `germanort`.
- Fixar a versão-alvo em Minecraft 26.3.
- Não declarar nem carregar o mod Radiance como dependência.
- Confirmar a inicialização do cliente sem alterar o renderizador vanilla.

### Fase 2 — camada Java

- Portar seletivamente as classes de integração necessárias.
- Trocar nomes de pacotes, IDs, metadados e caminhos por equivalentes Germano RTX.
- Migrar mixins e hooks para as classes e APIs de 26.3.
- Manter a interface de comunicação com o backend nativo isolada.

### Fase 3 — backend nativo

- Portar o MCVR necessário para uma biblioteca própria.
- Regenerar os cabeçalhos JNI a partir das classes Java já migradas.
- Compilar para Windows x86-64 com C++23, CMake, MSVC 2022 e Vulkan SDK.
- Carregar a biblioteca própria, sem procurar DLLs do Radiance.

### Fase 4 — shaders e validação

- Auditar a licença dos shaders antes de importar fontes externas.
- Adaptar materiais, iluminação, céu, água, sombras e pós-processamento.
- Testar primeiro em mundo vazio; depois com entidades, resource packs e mods.
- Comparar estabilidade e FPS com o renderizador padrão.

## Limite desta entrega

Esta branch é somente o bootstrap do mod. Ela **não ativa Ray Tracing, não carrega Vulkan e não oferece DLSS**. A primeira prova funcional é o JAR iniciar sem crash; a prova de renderização virá somente depois da integração Java + JNI + backend nativo.
