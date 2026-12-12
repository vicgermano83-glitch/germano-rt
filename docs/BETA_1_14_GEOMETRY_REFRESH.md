# Beta 1.14 — content-aware geometry refresh

## Problema corrigido

A rotina que decide se a geometria precisa ser enviada novamente à GPU comparava apenas o ID do mesh e as contagens de vértices/triângulos. O ID do Sodium é estável por seção e camada; portanto, uma seção podia ser reconstruída com a mesma quantidade de geometria, mas com posições, iluminação, cores ou UVs diferentes, sem provocar novo upload.

## Alterações

- Cada `GeometryMeshSnapshot` calcula um fingerprint imutável de todos os atributos, índices, origem da seção e camada.
- A captura de seções não usa mais uma trava global: construções concorrentes do Sodium podem ser copiadas em paralelo; a publicação e os limites de memória continuam protegidos por `STORE_LOCK`.
- O uploader inclui esse fingerprint na assinatura da cena.
- Remeshes com a mesma topologia mas conteúdo diferente agora invalidam os buffers e provocam novo upload, respeitando o intervalo mínimo de upload existente.
- Os testes garantem que o fingerprint muda quando um atributo muda, mesmo com as mesmas contagens, e permanece estável para conteúdo idêntico.
- O PNG de diagnóstico passa a usar o nome `offscreen-beta-1.14.png`.
- A coleção de seções é limpa quando o jogador sai do mundo ou a identidade do objeto `Level` muda, detectado no tick do cliente; um epoch invalida capturas ainda em processamento nas workers do Sodium para que não publiquem geometria do mundo anterior depois da limpeza.
- Quando o snapshot fica vazio ou o jogador sai do mundo, os buffers Vulkan antigos são destruídos depois de aguardar o dispositivo.

## Limite desta versão

Isto corrige atualização de dados no preview Vulkan isolado. Não ativa ray tracing, BLAS/TLAS, ray-tracing pipelines, nem compõe a imagem na janela do Minecraft.
