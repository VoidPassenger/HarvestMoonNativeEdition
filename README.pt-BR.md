# Harvest Moon: Native Edition

[English](README.md) · [Español](README.es.md) · **Português do Brasil**

**Native Edition é um fork independente de [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp)**, a reimplementação em C de Harvest Moon para Super Nintendo.

> [!IMPORTANT]
> Encontrou um bug nesta edição? Avise o responsável por este fork. **Não abra um chamado no projeto original por um problema encontrado no fork.** Informe a plataforma, o local do jogo e o que fez até o problema aparecer.

[![Baixe no RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/harvestmoonnativeedition)

## O que muda nesta edição

Em **Opções → Idioma**, escolha entre inglês, espanhol, italiano, português do Brasil, francês, alemão e russo para os menus, inventário e dicas da interface. As falas originais da história seguem o idioma da ROM.

### Menus e configurações

O globo no menu Native Edition e na tela de título abre as opções de ROM e idioma. Ao escolher uma ROM, aparecem as edições compatíveis e uma contagem regressiva. Pressione **OK** para abrir o seletor de arquivos imediatamente.

| Menu inicial | Configurações na tela de título | Opções |
|---|---|---|
| ![Menu inicial](docs/screenshots/launcher.png) | ![Configurações na tela de título](docs/screenshots/title_options.png) | ![Opções](docs/screenshots/options.png) |

### Tela e câmera

Escolha entre **4:3**, **16:9** e **Sem limite**, que acompanha a proporção da tela. A estrada da introdução, a passagem de três vias e o mirante da montanha ganharam cenário nas laterais. Na passagem, o personagem entra e sai pela borda visível, e o caminhão da carona mantém a velocidade no trecho ampliado. As correções também abrangem cercas, arbustos cortados, cores da grama sob chuva e transições entre cenas.

O zoom acompanha o personagem em 100%, 125%, 150% ou 200%. Mesmo perto dos cantos, o diálogo fica centralizado na horizontal e mantém seu tamanho de leitura.

| Original (4:3) | Tela ampla |
|---|---|
| ![Original (4:3)](docs/screenshots/widescreen_off.png) | ![Tela ampla](docs/screenshots/widescreen.png) |

### Controles por toque

- Os **botões por ação** aparecem conforme a situação. Há ícones para conversar, presentear, usar ferramentas, pescar, ler o diário ou entrar e sair da fonte termal. Na loja, **$** inicia a compra e **✓** confirma. Toque durante a escrita de uma fala para revelar o restante da página.
- O diálogo inicial mantém o alinhamento ao abrir a tela de nome. O botão de toque aparece diante de uma loja fechada quando há um aviso para ler. No primeiro dia, os balcões indicam as ações disponíveis.
- Escolha entre analógico, direcional circular e botões clássicos do SNES. O analógico acompanha um toque próximo à base. Ao segurar uma ação, você pode deslizar o dedo para fora do botão e soltá-lo quando quiser. No Android, ative **Toque para andar** para caminhar até um ponto do cenário. O direcional reaparece nas escolhas de diálogo.
- No editor, arraste para mover, use o gesto de pinça para redimensionar e ajuste a opacidade dos botões. Também é possível ocultar controles, ajustar o conjunto ou restaurar o padrão.
- O menu inicial mantém as nuvens animadas. Pelo toque, você pode pular a demonstração, escolher uma partida e voltar. Começar uma partida sobre um diário ocupado pede confirmação.

| Botões clássicos em tela ampla | Botões clássicos em 4:3 |
|---|---|
| ![Botões clássicos em tela ampla](docs/screenshots/android_classic_wide.jpg) | ![Botões clássicos em 4:3](docs/screenshots/android_classic_4_3.jpg) |

No modo por ação, os botões aparecem conforme o que o personagem pode fazer naquele momento, como usar uma ferramenta ou pegar um animal.

| Tela ampla | 4:3 com ferramenta | 4:3 com interação disponível |
|---|---|---|
| <img src="docs/screenshots/android_context_wide.jpg" alt="Tela ampla" width="260"> | <img src="docs/screenshots/android_context_tools.jpg" alt="4:3 com ferramenta" width="260"> | <img src="docs/screenshots/android_context_dog.jpg" alt="4:3 com interação disponível" width="260"> |

| Teclado | Controle |
|---|---|
| ![Teclado](docs/screenshots/controls.png) | ![Controle](docs/screenshots/gamepad.png) |

### Informações na tela, inventário e animais

O relógio mostra a hora e o retrato indica a energia com um anel verde, laranja ou vermelho. Toque no relógio para acionar Select. Os dois espaços de equipamento mostram a mão e a mochila, com destaque no item equipado. Somem quando ambos estão vazios. No Android, toque para trocar de ferramenta.

**Corações por proximidade** vem desativada por padrão. Ative em **Melhorias → Qualidade de vida** para ver o retrato, o nome e a contagem de corações acima de cada candidata próxima. Com **Pretendentes masculinos** ativado, os cinco homens também aparecem. O jogo mostra até três pessoas mais próximas no computador e uma no Android.

| Nina | Ann |
|---|---|
| ![Retrato, nome e corações acima da Nina](docs/screenshots/nearby_hearts.png) | ![Retrato, nome e corações acima da Ann](docs/screenshots/nearby_hearts_ann.png) |


O cachorro, o potro e o cavalo adulto conseguem contornar obstáculos ao ouvir o assobio. Os ícones aparecem quando o animal pertence ao jogador e está no mesmo mapa. No Android, toque no retrato para chamá-lo. Os retratos do cachorro e do cavalo aparecem de perfil na tela e na aba Animais.

O **menu de pausa estilo Harvest Moon 64** reúne inventário, corações, fazenda e animais, inclusive o cachorro e o cavalo. Abra com **M** no teclado, **R3** no controle ou, no Android, tocando no retrato do jogador com o anel de energia quando a melhoria estiver ativa.

Clique ou toque uma vez para inspecionar um item e novamente para selecionar. Segure e arraste para mover entre espaços compatíveis. Com o galpão remoto desativado, você pode consultar as ferramentas guardadas e retirá-las no galpão. Ativar a sacola de colheita acrescenta nove espaços ao inventário.

| Inventário | Corações | Fazenda | Animais |
|---|---|---|---|
| ![Inventário](docs/screenshots/pause_tools.png) | ![Corações](docs/screenshots/pause_hearts.png) | ![Fazenda](docs/screenshots/pause_farm.png) | ![Animais](docs/screenshots/pause_animals.png) |

### Estados salvos, melhorias e cheats

Os dez espaços de estado salvo exibem uma captura focada no personagem para ajudar a reconhecer o ponto da partida. Você também pode ajustar a duração dos dias, acelerar os diálogos, atravessar plantações, plantar uma semente por vez ou continuar jogando depois do terceiro ano. Há opções de ajuda da esposa na fazenda, filtros de imagem e mods em formato IPS ou BPS.

A opção **parar o relógio** congela a passagem das horas e permite avançar ao dia seguinte ao dormir. Há cheats de dinheiro, energia, madeira, água, ração, corações, felicidade, envios, clima e colisões. Com um diário carregado, também dá para encher o galpão, equipar uma ferramenta, melhorar a casa, obter frutas de poder e ajustar a hora ou a data ao acordar.

A melhoria **Ferramentas no nível máximo** troca a foice, a enxada, o martelo e o machado pelas versões de ouro e o regador pelo aspersor. Os cheats do cavalo liberam o encontro mais cedo e dão ao cavalo já adotado a forma adulta com alforjes. As três opções vêm desativadas.

- **Limpeza da fazenda.** Em Melhorias → Cheats, remova matos, pedras, pedregulhos e tocos da fazenda de uma vez. Cercas, cercas quebradas e plantações são preservadas.
- **Caminho da montanha.** Um cheat opcional abre a passagem bloqueada pela pedra antes do terremoto, sem mudar a data ou marcar o evento da história.

A **sacola de colheita** guarda até dez unidades iguais em cada um dos nove espaços, inclusive forragem. Pressione Q para guardar ou retirar um item, segure Q na caixa de envio para enviar a pilha selecionada ou pressione X no menu de pausa para enviar uma unidade. Com **Alimentação manual** ativada, dê forragem a uma vaca adulta diretamente da mão. A aba Animais mostra quais vacas e galinhas já comeram.

Em instalações novas, o computador começa em tela cheia e 16:9. O Android começa sem limite de largura, com analógico e botões por ação. A imagem suave, os indicadores e o menu estilo Harvest Moon 64 vêm ativados. O galpão remoto, a sacola de colheita e o toque para andar vêm desativados. As preferências já salvas são respeitadas.

### Pretendentes masculinos

Cinco homens podem ser cortejados com presentes, eventos, danças e casamento. A melhoria vem desativada em **Melhorias → Mods**. A aba Corações do menu de pausa mostra os retratos de frente corrigidos dos cinco pretendentes.

| Casamento | Em casa |
|---|---|
| ![Casamento](docs/screenshots/suitors_wedding.png) | ![Em casa](docs/screenshots/suitors_home.png) |

### Deusa da Primavera

Faça oferendas no lago da montanha para ganhar afeição. Com a Pena Dourada, você pode pedir a mão da Deusa. A história inclui casamento, vida na fazenda, filhos e um final próprio. A melhoria vem desativada em **Melhorias → Mods**.

| Corações | Casamento | Em casa |
|---|---|---|
| ![Hearts](docs/screenshots/goddess_hearts.png) | ![Wedding](docs/screenshots/goddess_wedding.png) | ![Home](docs/screenshots/goddess_home.png) |

| Conversa | Filho | Final |
|---|---|---|
| ![Talking](docs/screenshots/goddess_talk.png) | ![Child](docs/screenshots/goddess_child.png) | ![Ending](docs/screenshots/goddess_ending.png) |

### Atalhos padrão

| Ação | Teclado |
|---|---|
| Andar | Setas |
| Botões A, B, X e Y do SNES | X, Z, S e A |
| L e R do SNES | C e V |
| Start e Select | Enter e Shift direito |
| Abrir configurações ou inventário | Esc ou M |
| Avanço rápido | Segurar Tab |
| Carregar ou gravar um estado | F1 a F10 ou Shift + F1 a F10 |
| Alternar tela cheia | F11 |

## Como jogar

Use uma compilação de **Native Edition** para sua plataforma e selecione sua própria ROM de **Harvest Moon (EUA ou Europa)** ou **Bokujou Monogatari (Japão)**, em formato `.sfc` ou `.smc`. Você também pode selecionar um ZIP com a ROM dentro. O jogo extrai a ROM e inicia automaticamente. O jogo lembra a ROM escolhida na próxima vez que você abrir.

Durante o jogo, use **Opções → Fazer backup dos diários** para exportar os dois diários do cartucho em um arquivo .srm. **Restaurar diários** importa esse arquivo e reinicia o jogo. Os estados salvos numerados ficam separados.

O novo pacote Android, `io.github.voidpassenger.hmnative`, é instalado como outro aplicativo. Para migrar, copie o arquivo .srm da instalação anterior antes de desinstalá-la e use **Restaurar diários** na nova.

No Windows, extraia todos os arquivos do pacote na mesma pasta antes de abrir o jogo. No Android, instale o APK do fork e selecione a ROM no aparelho. A interface aceita teclado, mouse, controle USB ou Bluetooth e tela sensível ao toque, conforme o dispositivo.

### Downloads

**[Baixar a versão mais recente](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest)** · [Todas as versões](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases)

| Plataforma | Download |
|---|---|
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon@v2.17.0/icons/windows8/windows8-original.svg" width="18" height="18" alt=""> **Windows** 10/11 | [ZIP para Windows](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Windows.zip): extraia em uma pasta e abra `HarvestMoonNative.exe` |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon@v2.17.0/icons/apple/apple-original.svg" width="18" height="18" alt=""> **macOS** 11+ | [ZIP para macOS](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Mac.zip): extraia em uma pasta e abra `Harvest Moon.command` |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon@v2.17.0/icons/android/android-original.svg" width="18" height="18" alt=""> **Android** 8+ | [APK para Android](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Android.apk): abra no aparelho para instalar |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon@v2.17.0/icons/linux/linux-original.svg" width="18" height="18" alt=""> **Linux** (x86_64) | [tar.gz para Linux](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Linux.tar.gz): extraia em uma pasta e execute `./HarvestMoonNative` |

## Sobre a reimplementação original

O projeto original reimplementa em C as 778 rotinas do jogo de Super Nintendo. O autor verificou as 45.176 instruções em comparação com a ROM original. A reimplementação se baseia no desassemblado da comunidade [HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp).

### Compilação

Os scripts de compilação são `build.bat` para Windows, `build_mac.command` para macOS e `build_android.bat` para gerar o APK no Windows. No Linux, use `cmake -S native -B build/native` e depois `cmake --build build/native`. Consulte as [instruções de compilação e verificação](README.md#building-and-checking).

## Créditos

O projeto [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp) é a base desta edição. Consulte os [créditos completos](README.md#credits) para ver os projetos, bibliotecas e fontes utilizados.

Os ícones das plataformas são do [Devicon](https://devicon.dev/).

## Aviso legal

Use sua própria cópia de Harvest Moon dos EUA ou da Europa, ou de Bokujou Monogatari do Japão. O programa lê a ROM na inicialização. Harvest Moon e os elementos do jogo pertencem aos respectivos titulares.

### Licença

O código é distribuído sob a [licença PolyForm Noncommercial 1.0.0](LICENSE).
