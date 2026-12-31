# Vale das Águas — exemplo do Alpha

Projeto curto e editável, criado para experimentar o RPG Maker IL (não é um jogo comercial pronto).
Os três mapas, personagens, banco de dados e 10 eventos têm como objetivo testar os sistemas em conjunto.

## Como usar no Windows

1. Abra `il_editor.exe`.
2. No menu **File > Open Alpha Example...**, abra uma cópia do exemplo. **Save Project As...** salva em uma pasta de sua escolha; F12 também solicita salvamento. O original incluído no pacote não é alterado.
3. Pressione F12 (**Game > Test runtime**). É possível também abrir o projeto por **File > Open Project...** ou executar `il_runtime.exe "examples/vale-das-aguas.ilproject"` em um terminal na pasta do pacote (para salvar a partida, use preferencialmente sua própria cópia).

## Roteiro de teste

- Converse com Lia, na praça da vila, olhando para cima e pressionando Enter. Ela oferece duas poções e explica a missão.
- Visite o mercador à direita para comprar uma poção ou equipamento; a curandeira restaura HP e MP.
- Siga a trilha para leste até a floresta. Consulte a placa na margem do rio.
- Pare à esquerda do barco, olhe para ele e pressione Enter. Atravesse a água, vire para a terra e pressione Enter para desembarcar. A cachoeira bloqueia barcos; ao sul, a ponte permite cruzar a pé.
- Entre na caverna pela trilha ao norte da entrada. Na masmorra existe um baú à esquerda, com uma poção e um colete (apenas uma vez).
- Fale com o guardião na sala central e vença o combate para obter o cristal. Retorne pela saída ao sul e atravesse a ponte.
- Entregue o cristal à Lia e receba 100 moedas; a recompensa não se repete.

## Controles do runtime

- Movimento: setas ou WASD.
- Interação, embarque/desembarque e confirmação de diálogo: Enter, Espaço ou Z.
- Batalha: A (ataque), S (habilidades), I (itens), G (defesa); use números para selecionar alvos, setas e Enter nos menus. F permite tentar fugir quando habilitado.
- Tab abre o menu; F1 status, F2 itens, F3 habilidades, F4 equipamento, F5 formação, F6 salvar, F7 carregar. Confirme o slot duas vezes.
- F9 retorna à tela inicial. Esc fecha menus; na tela de jogo pode encerrar a execução.

## Artes e licenças

São usados exclusivamente PNGs dos pacotes enviados pelo usuário: **Ninja Adventure** (Pixel-boy e AAA) e **Kenney RPG Urban Kit** (Kenney), ambos CC0-1.0. O barco está adaptado para a folha direcional 3×4; não foram adicionadas músicas. Os textos de licença e os créditos originais são preservados em `licenses/` e no próprio .ilproject (Art Credits). As fontes e os hashes dos arquivos ZIP originais também constam no projeto.

A ferramenta `tools/create_alpha_demo.py` recompõe o exemplo a partir das bibliotecas já adaptadas. Requer Python e Pillow; não realiza downloads.

```sh
python tools/create_alpha_demo.py <RPG-Maker-IL-Bibliotecas-de-Arte> <RPG-Maker-IL-Autotiles-Configurados> examples/vale-das-aguas.ilproject
```

## Validação

CTest `alpha_demo` verifica o percurso, colisões, barco, ponte, loja, inventário, equipamento, batalha, recompensa única e ida/volta de projeto e save. O pacote Windows também executa a decodificação e renderização dos mapas e da batalha em janela invisível, e o editor abre, troca mapas, salva uma cópia e reabre o exemplo. O teste de interação manual e visual continua necessário.
