# Harvest Moon por dentro · Guia da Native Edition

[English](GUIDE.md) · [Español](GUIDE.es.md) · **Português do Brasil**

[Como jogar](HOW_TO_PLAY.txt) · [Recursos e imagens](README.pt-BR.md) · [Arquivos do código](https://github.com/VoidPassenger/HarvestMoonNativeEdition)

Quem quer jogar pode começar pelo guia rápido. Aqui vamos acompanhar o caminho de uma ação, do botão pressionado até a imagem na tela e o registro no diário. Esta edição brasileira concentra os conceitos da reimplementação e os recursos específicos da Native Edition. Os guias em inglês e espanhol trazem também o histórico dos testes e o catálogo detalhado das rotinas do cartucho.

## 1. O que acontece quando abro o jogo?

O programa identifica a ROM, carrega os dados do cartucho e executa as rotinas reescritas em C. Você precisa de uma cópia própria de Harvest Moon dos EUA, Europa ou Alemanha, ou de Bokujou Monogatari do Japão. O idioma escolhido no globo controla a interface da edição. A ROM determina os textos originais da história.

No computador, mantenha a pasta `assets` junto do executável. A seleção automática verifica a pasta do programa. O Android também procura arquivos `.smc` em `/sdcard/` e `/sdcard/Download/`. O acesso depende das permissões do sistema. Se o jogo não encontrar o arquivo, use **Procurar arquivos**. Confira a bandeira e o nome antes de confirmar.

Duas operações ajudam a entender o projeto original.

- **Recompilar** transforma instruções da máquina em outra representação executável. Isso permite usar o comportamento do cartucho como referência.
- **Descompilar** recupera as operações de cada rotina e lhes dá uma forma legível. Uma sequência de somas, desvios e gravações na memória pode virar uma função que calcula a energia gasta ao usar o machado.

A implementação nativa usa o resultado dessa reescrita. O código em `src/` executa a lógica do jogo. O diretório `native/` reúne o aplicativo, a interface, os controles, a representação dos chips e as melhorias da edição.

## 2. O mínimo sobre o Super Nintendo

### Como ler os endereços

No código, `0x` indica um número hexadecimal. Na documentação do SNES é comum ver o mesmo número escrito com `$`. Um byte guarda um valor de 0 a 255. Quando o jogo usa dois bytes para um número, guarda primeiro o de menor peso. Assim, os bytes `34 12` representam `0x1234`, ou 4660 em decimal.

O processador 65C816 usa endereços com banco e posição. Um endereço do barramento e um índice do vetor de memória em C podem representar o mesmo dado de formas diferentes. Antes de comparar valores, confira se a função recebe um endereço do barramento ou um deslocamento dentro da memória de trabalho.

| Componente | O que faz no jogo |
|---|---|
| ROM | Fornece os dados originais, como mapas, textos, desenhos e tabelas de propriedades. |
| WRAM | Guarda a partida em execução, incluindo posição, data, cenas e personagens. |
| SRAM | Mantém os diários. No aplicativo, a cópia persistente fica no arquivo `.srm`. |
| VRAM | Guarda blocos gráficos e mapas de fundo usados para compor a imagem. |
| CGRAM | Contém as paletas. Uma mesma forma pode aparecer em cores diferentes. |
| OAM | Descreve os pedaços de imagem que compõem personagens, ferramentas e outros objetos. |

### Registradores, pilha e chamadas

O acumulador A participa de operações e comparações. X e Y costumam percorrer tabelas. O registrador de estado indica, entre outras coisas, se certas operações usam 8 ou 16 bits. Uma escrita de 16 bits no lugar de uma de 8 pode alterar o valor vizinho.

A pilha guarda retornos e valores temporários. No código do processador, `JSR` combina com `RTS` e `JSL` com `RTL`. O segundo par permite chamadas entre bancos. Ao comparar uma rotina reescrita com a original, verifique o endereço de retorno e os registradores que a próxima rotina realmente usa.

### O que é um quadro?

O jogo lê os controles, executa rotinas e prepara a imagem seguinte. Durante o intervalo de atualização da tela, uma interrupção chamada NMI ajuda a sincronizar as mudanças. As transferências por DMA movem blocos de dados. Um personagem pode estar na coordenada certa da WRAM e ainda aparecer errado se uma peça do desenho usar a paleta ou a prioridade incorreta.

Na Native Edition, `native/main.c` coordena os quadros com a SDL. `native/hw.c` integra a máquina e os estados rápidos. O código em `native/chips/` cuida dos dispositivos de vídeo e som.

## 3. Como conferir a reescrita

Escolha uma situação em que seja possível repetir a mesma sequência de comandos. Use a mesma ROM, data, posição inicial e ferramentas. Registre a região e as melhorias ativas. Ao investigar diferenças com o cartucho, comece pelas regras originais.

Há dois níveis de comparação úteis.

1. **Rotina isolada.** Prepare a memória e os registradores, execute a rotina e compare o que ela leu, gravou e devolveu. Varie os dados iniciais para alcançar decisões diferentes.
2. **Sequência completa.** Reproduza um dia, uma visita ou uma troca de mapa. Confira a imagem, o controle do personagem e o que persistiu depois de salvar e reabrir.

Um teste pode passar sem entrar no trecho que se pretendia verificar. Para testar a alimentação do último cocho, registre quantos animais existem, quais cochos já têm comida e quanto feno restou. Uma imagem do estábulo cheio sozinha não identifica quem colocou a última porção.

## 4. Onde procurar no projeto

| Assunto | Arquivos de referência |
|---|---|
| Entrada, janela, telas e estados rápidos | `native/main.c`, `native/hw.c` |
| Modos, preferências e diários | `native/config.c`, `native/diary.c`, `src/save.c` |
| Menus, fontes e desenhos | `native/launcher.c`, `native/pause.c`, `native/ui.c` |
| Toque e controle da televisão | `native/touch.c`, `native/host.h` |
| Traduções da interface | `native/i18n.c` e arquivos `native/i18n_*.inc` |
| Posições, objetos e campos de memória | `src/hm_vars.h`, `native/hm_ram.h` |
| Terreno, ampliação e estações | `src/farm.c`, `src/farm_extension.h` |
| Ações e animais | `src/actions.c`, `src/animals.c` |
| Eventos e chegada de visitantes | `src/mapevents.c`, `native/helper.c`, `native/workshop.c` |
| Relacionamentos | `native/suitors.c`, `native/goddess.c`, `native/wife.c` |
| Energia e duração do dia | `src/stamina.c`, `native/mods.c` |
| Testes repetíveis | `native/tests/` e `scripts/` |

## 5. Da fazenda à interface

### 5.1. Data, clima e energia

O ano tem quatro estações. O jogo guarda a estação de 0 a 3, o dia de 1 a 30 e a hora no formato de 24 horas. O contador interno de minutos vai de 0 a 14. Para mostrar o relógio, multiplique esse valor por quatro. Se a hora é 9 e o contador vale 10, a tela mostra 9h40.

A previsão de amanhã é um campo separado. Alguns valores representam festivais. Compare a previsão e a data antes de classificar uma visita ausente como erro.

No **Modo Original**, a partida parte das regras clássicas. No **Modo Aprimorado**, há 25% a mais de resistência e o período entre 6h e 18h dura seis minutos reais em velocidade normal, sem interrupções. **Personalizado** permite escolher os recursos. Durante a partida, abra **Melhorias** para modificar aquele diário. Com o relógio congelado por uma trapaça, a observação do tempo terá outro resultado.

### 5.2. Onde ficam os valores da partida?

Os endereços abaixo são deslocamentos no vetor de WRAM. Eles servem para interpretar uma captura de memória produzida pelos testes. O arquivo de diário tem outro formato.

| Campo | Posição | Tamanho |
|---|---|---|
| Mapa | `0x0022` | 1 byte |
| Estado do jogador e ação | `0x00D2` e `0x00D4` | 2 bytes cada |
| Coordenadas X e Y em pixels | `0x00D6` e `0x00D8` | 2 bytes cada |
| Direção | `0x00DA` | 2 bytes |
| Estado da entrada | `0x019A` | 1 byte |
| Energia máxima e atual | `0x0917` e `0x0918` | 1 byte cada |
| Objeto carregado | `0x091D` | 1 byte |
| Ferramentas na mão e na mochila | `0x0921` e `0x0923` | 1 byte cada |
| Previsão | `0x098C` | 1 byte |
| Dinheiro | `0x11F04` | 3 bytes |
| Vacas e galinhas | `0x11F0A` e `0x11F0B` | 1 byte cada |
| Forragem armazenada | `0x11F10` | 2 bytes |
| Estação, dia da semana e dia do mês | `0x11F19` a `0x11F1B` | 1 byte cada |
| Hora e contador de minutos | `0x11F1C` e `0x11F1D` | 1 byte cada |

### 5.3. Terreno e colisões

O mapa usa blocos de 16 × 16 pixels. O personagem tem um ponto de referência no chão. O desenho pode avançar sobre o bloco vizinho. Para investigar um problema com o telhado, confira primeiro a posição dos pés, depois a prioridade do telhado e, por fim, a posição da câmera.

A ampliação do terreno mantém a área original e acrescenta faixas a leste e ao sul. Cada nível acrescenta cinco colunas e quatro linhas. As funções de `farm_extension.h` resolvem a posição correta no mapa. Usar a largura original em uma área ampliada pode fazer uma ferramenta agir na linha errada.

Para testar, deixe objetos de referência perto das duas bordas, entre em outro prédio e volte. Repita na primavera, no verão, no outono, no inverno e de novo na primavera. O último passo revela desenhos de neve que tenham ficado em memória.

### 5.4. Ferramentas, tintas e sacolas

O jogo distingue o que o fazendeiro carrega acima da cabeça, a ferramenta na mão e a da mochila. No teclado padrão, **S** troca as duas ferramentas e **A** usa a selecionada. Os nomes dos botões do jogo podem ser diferentes das letras do teclado.

- **Sacola de colheita.** Tem nove espaços. Use **Q** para guardar ou retirar um objeto. Segure **Q** junto à caixa de envio para vender a pilha escolhida.
- **Sacola de feno.** É uma ferramenta do galpão ampliado. O pai da Ann apresenta a ideia a partir do quinto dia após a contratação do Milo. Três dias depois da visita, procure a sacola na loja. Custa 200 G e leva 12 porções. Encha-a no depósito e mire em um cocho vazio. O guia no canto superior direito do galpão explica o uso após a compra.
- **Tintas.** A loja oferece 36 cores. O galpão ampliado guarda cinco latas. Ao equipar uma tinta, confira o espaço que ela deixou na prateleira. Se as vagas estiverem ocupadas, leia a confirmação de substituição antes de aceitar a compra.

### 5.5. Animais e trabalho do ajudante

Com a melhoria ativa e a última reforma da casa concluída, procure o carpinteiro. A ampliação do estábulo e do galinheiro custa 5.000 G e 400 unidades de madeira. A obra começa no dia seguinte e dura três dias. Cada prédio ampliado comporta 20 animais.

A aba **Animais** reúne os registros individuais. Ao investigar alimentação, diferencie o estoque do depósito, a comida nos cochos e o registro de que o animal já comeu. A galinha ISA Brown põe ovos marrons. Confira a cor no chão, na mão e durante o arremesso.

Se você ativar o ajudante ao criar o diário, a casa dos fundos já estará no alto da fazenda e Milo chegará no dia 10 da primeira primavera. Se ativar durante a partida, a casa e a visita ficam para a manhã seguinte. A opção fica salva por diário e também no estado rápido. O caminho precisa estar disponível. A fila de visitas permite que uma obra e um evento do jogo original ocorram na mesma manhã. O ponto em que o jogador fica durante a despedida pode mudar quando a visita seguinte assume a cena.

A agenda sobre a mesa aceita até três trabalhos por dia. Alterar o dia atual pelo livro muda a próxima semana. Para rever a tarefa de hoje, fale com o Milo e confirme. No galinheiro, os ovos têm prioridade. No estábulo, confira a escovação, a ordenha e a comida separadamente. Com 20 animais e uma sacola para 12 porções, uma única carga não basta para 20 cochos vazios.

### 5.6. Relacionamentos e eventos

Em **Corações**, a seta alterna os grupos quando os pretendentes masculinos estão ativos. Com essa opção e o ajudante contratado, Milo também pode ser cortejado. Ele gosta de milho, leite grande e bolo. Com cinco corações, procure-o em casa ao entardecer. Com dez corações e a primeira ampliação da casa do jogador, ofereça a Pena Azul.

Um diálogo pode alterar o controle do jogador, o relógio e os personagens presentes no mapa. Em um teste de evento, registre o quadro anterior à conversa, o momento da escolha e a devolução do controle. Faça uma rodada aceitando o convite e outra recusando.

### 5.7. Menu M, celular e televisão

Abra o menu com **M**, **R3** ou o retrato do jogador. Use **C / V**, os botões de ombro ou as abas na tela. Ao usar uma segunda tela compatível, o inventário pode permanecer disponível enquanto a partida continua.

| Aba | O que conferir |
|---|---|
| Inventário | Ferramentas, galpão, sacola de colheita e movimentação de itens. |
| Corações | Retratos, afinidade e troca de grupo. |
| Fazenda | Horário, remessas, reservas, energia e previsão. |
| Animais | Espécie, idade, alimentação e cuidados diários. |

O conteúdo fica no centro de uma área de 256 × 224 pixels. O cenário do menu acompanha a largura da tela. O desenho e o toque usam a mesma posição das abas. Em uma tela mais estreita, o botão de voltar fica na linha das abas para deixar o saldo visível.

Os botões contextuais consultam o mapa, a direção, o alcance e o estado do jogador. Na casa do Milo, compare a entrada, a mesa e a bancada de ferramentas. Em cada lugar, vire o personagem de costas e confira se o comando desaparece.

O mesmo APK atende ARMv7 de 32 bits (`armeabi-v7a`), ARM64 e x86_64. Na Android TV, **OK** executa a única ação disponível ou abre uma lista. Segure por meio segundo para ver atalhos. **Voltar** cancela. Ao conectar um gamepad, confira a troca dos avisos. No PlayStation, Cruz confirma e Círculo volta. No Xbox, use A e B. O ajuste de ícones muda os símbolos exibidos. O mapeamento define o botão que realmente envia o comando.

## 6. Diários, estados rápidos e cópias de segurança

| Arquivo | Conteúdo | Quando usar |
|---|---|---|
| `.srm` | Diários e dados persistentes da fazenda | Para continuar a partida e migrar de aparelho. |
| `.st1` a `.st10` | Retratos da máquina em pontos específicos da partida | Para voltar ao instante gravado com a mesma ROM. |
| `.bag`, se existir | Contagens auxiliares da sacola | Mantenha junto dos arquivos da partida ao copiar uma instalação. |
| `config.ini` e `keybinds.ini` | Preferências do aplicativo e teclas | Para conservar a configuração local. |

O primeiro perfil de opções começa em `0x3B00` no arquivo de diário. Cada perfil ocupa 128 bytes. A leitura valida o identificador, o formato, o número do diário e a soma de verificação. O perfil inclui a ordem das ferramentas, as melhorias e as trapaças contínuas. Para um diário antigo sem perfil válido, as opções locais fornecem o ponto de partida.

Os estados rápidos recentes guardam sua própria cópia das opções. Ao carregar um estado antigo, você pode reencontrar as preferências daquele momento. Para verificar o isolamento entre diários, salve uma ordem de ferramentas diferente em cada um, feche o aplicativo e alterne os diários pelo menu do jogo. Só depois compare os estados rápidos.

No Android, use **Opções → Fazer backup dos diários** e confira o arquivo fora da pasta do aplicativo antes de desinstalar. A exportação do diário não inclui os estados rápidos. No computador, feche o jogo antes de copiar os arquivos. Mantenha o nome-base compatível com o da ROM.

## 7. Como reproduzir e relatar um problema

Em uma cópia do projeto com Python e um executável já compilado, abra o terminal na raiz. Substitua os caminhos pelos seus. O teste do Milo requer um estado rápido de uma partida diurna na fazenda, com o personagem livre para andar e sem diálogo em andamento.

```text
python native/tests/translations.py
python native/tests/milo.py game.sfc game.st1 --exe ./HarvestMoonNative.exe
```

O primeiro comando verifica as tabelas de idioma. O segundo coloca a cópia de trabalho em uma pasta temporária, prepara cenários e confere posições, estados e imagens. No Linux e no macOS, use o caminho do executável correspondente.

Para uma comparação curta, repita a cena com as mesmas ferramentas em 4:3 e 16:9. Teste uma vez sem zoom e outra com o zoom que apresentou o erro. Para investigar toque, informe a orientação da tela, o botão exibido e a ação que ocorreu.

Ao abrir um relato em [Issues](https://github.com/VoidPassenger/HarvestMoonNativeEdition/issues), inclua plataforma, região da ROM, modo, melhorias, horário no jogo e passos para reproduzir. Uma imagem antes e outra depois ajudam. Mantenha ROMs, chaves de assinatura e dados pessoais fora do relato.

## 8. Glossário rápido

- **Bloco ou tile** é uma unidade do mapa ou do desenho. A escala depende da rotina.
- **Sprite** é uma peça gráfica móvel. O personagem completo pode combinar várias.
- **Paleta** é uma tabela de cores. Um índice seleciona uma das entradas.
- **Quadro** é um passo da atualização do jogo ou uma imagem apresentada na tela.
- **Flag** é um indicador que registra uma condição, como uma visita pendente.
- **Slot** é uma posição reservada, por exemplo um espaço de ferramenta ou um estado rápido.
- **Rotina** é um trecho do programa com uma tarefa específica.
- **Teste de regressão** repete uma situação conhecida depois de uma mudança para detectar se o problema voltou.

## 9. Para aprofundar

O histórico da reimplementação está na seção 9 dos guias [em inglês](GUIDE.md) e [em espanhol](GUIDE.es.md). A seção 5 desses documentos detalha os sistemas do cartucho, incluindo clima, tempo, rotina dos moradores e transições de mapa. Para criar uma modificação com um patch, consulte [o guia de mods](docs/MODS.md).
