# Harvest Moon: Native Edition

[English](README.md) · [Español](README.es.md) · **Português do Brasil**

**Native Edition é um fork independente de [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp)**, a reimplementação em C de Harvest Moon para Super Nintendo.

> [!IMPORTANT]
> Encontrou um bug nesta edição? Avise o responsável por este fork. **Não abra um chamado no projeto original por um problema encontrado no fork.** Informe a plataforma, o local do jogo e o que fez até o problema aparecer.

[![Baixe no RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/harvestmoonnativeedition)

## 2.3.2

- **Corações por proximidade.** A melhoria vem desativada por padrão. Ative em Melhorias → Qualidade de vida para ver retrato, nome e contagem de corações acima dos candidatos próximos. Com Pretendentes masculinos ativo, os cinco homens usam os mesmos cartões. Aparecem até três candidatos no computador e um no Android.
- **Menu de pausa.** A aba Corações usa os retratos de frente corrigidos dos cinco pretendentes masculinos da versão 1.5.2 do projeto original.
- **Diálogo inicial e lojas.** A primeira conversa na fazenda mantém o alinhamento horizontal ao abrir a tela de nome. O botão de toque aparece na porta de uma loja fechada quando há um aviso para ler. No primeiro dia, o balcão mostra as ações disponíveis, e é possível se aproximar dos personagens para conversar.
- **RecompLauncher.** Os pacotes de computador trazem o manifesto ao lado do executável na raiz do arquivo compactado. O manifesto oferece os sete idiomas, a opção de seguir o sistema e os três modos de tela. A imagem suave é o padrão.

## 2.3.1

Use o botão de globo no canto superior direito do menu Native Edition ou da tela de título do jogo para trocar a ROM ou o idioma da interface. Na tela de seleção com a logo Native Edition, pressione **Selecionar ROM**. As edições compatíveis aparecem por cinco segundos com uma contagem regressiva. Pressione **OK** para abrir o seletor de arquivos imediatamente.

A sacola comporta nove pilhas de dez, inclusive forragem. Selecione um espaço para retirar ou vender seus itens. A alimentação manual é opcional e a aba Animais mostra quem comeu hoje. Há suporte às ROMs americana, europeia e japonesa, a hacks de código, à pasta de saves do RecompLauncher e a backups dos diários.

## Como jogar

Use uma compilação de **Native Edition** para sua plataforma e selecione sua própria ROM de **Harvest Moon (EUA ou Europa)** ou **Bokujou Monogatari (Japão)**, em formato `.sfc` ou `.smc`. Você também pode selecionar um ZIP com a ROM dentro. O jogo extrai a ROM e inicia automaticamente. O jogo lembra a ROM escolhida na próxima vez que você abrir.

Durante o jogo, use **Opções → Fazer backup dos diários** para exportar os dois diários do cartucho em um arquivo .srm. **Restaurar diários** importa esse arquivo e reinicia o jogo. Os estados salvos numerados ficam separados.

O novo pacote Android, `io.github.voidpassenger.hmnative`, é instalado como outro aplicativo. Para migrar, copie o arquivo .srm da instalação anterior antes de desinstalá-la e use **Restaurar diários** na nova.

No Windows, abra `HarvestMoonNative.exe` com a biblioteca `SDL3.dll` na mesma pasta. No Android, instale o APK do fork e selecione a ROM no aparelho. A interface aceita teclado, mouse, controle USB ou Bluetooth e tela sensível ao toque, conforme o dispositivo.

### Downloads


**[⬇ Baixar a v2.3.2](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/tag/v2.3.2)** · [Todas as versões](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases)

| Plataforma | Download |
|---|---|
| **Windows** 10/11 | [**HarvestMoon-2.3.2-Windows.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Windows.zip): extraia a pasta inteira e abra `HarvestMoonNative.exe` |
| **Mac** (macOS 11+) | [**HarvestMoon-2.3.2-Mac.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Mac.zip): extraia e abra `Harvest Moon.command` |
| **Android** 8+ | [**HarvestMoon-2.3.2-Android.apk**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Android.apk): abra no aparelho para instalar |
| **Linux** (x86_64) | [**HarvestMoon-2.3.2-Linux.tar.gz**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Linux.tar.gz): extraia e execute `./HarvestMoonNative` |

| Menu inicial | Configurações na tela de título | Opções |
|---|---|---|
| ![Menu inicial](docs/screenshots/launcher.png) | ![Configurações na tela de título](docs/screenshots/title_options.png) | ![Opções](docs/screenshots/options.png) |

## O que muda nesta edição

Em **Opções → Idioma**, escolha entre inglês, espanhol, italiano, português do Brasil, francês, alemão e russo para os menus, inventário e dicas da interface. As falas originais da história seguem o idioma da ROM.

### Tela e câmera

Escolha entre **4:3**, **16:9** e **Sem limite**, que acompanha a proporção da tela. A estrada da introdução, a passagem de três vias e o mirante da montanha ganharam cenário nas laterais. Na passagem, o personagem entra e sai pela borda visível, e o caminhão da carona mantém a velocidade no trecho ampliado. As correções também abrangem cercas, arbustos cortados, cores da grama sob chuva e transições entre cenas.

O zoom acompanha o personagem em 100%, 125%, 150% ou 200%. Mesmo perto dos cantos, o diálogo fica centralizado na horizontal e mantém seu tamanho de leitura.

| Original (4:3) | Tela ampla |
|---|---|
| ![Original (4:3)](docs/screenshots/widescreen_off.png) | ![Tela ampla](docs/screenshots/widescreen.png) |

### Controles por toque

- Os **botões por ação** aparecem conforme a situação. Há ícones para conversar, presentear, usar ferramentas, pescar, ler o diário ou entrar e sair da fonte termal. Na loja, **$** inicia a compra e **✓** confirma. Toque durante a escrita de uma fala para revelar o restante da página.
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

O relógio mostra a hora e o retrato indica a energia com um anel verde, laranja ou vermelho. No toque, o retrato abre o inventário e o relógio aciona Select. Os dois espaços de equipamento mostram a mão e a mochila, com destaque no item equipado. Somem quando ambos estão vazios. No Android, toque para trocar de ferramenta.

**Corações por proximidade** vem desativada por padrão. Ative em **Melhorias → Qualidade de vida** para ver o retrato, o nome e a contagem de corações acima de cada candidata próxima. Com **Pretendentes masculinos** ativado, os cinco homens também aparecem. O jogo mostra até três pessoas mais próximas no computador e uma no Android.

| Nina | Comprador da fazenda |
|---|---|
| ![Retrato, nome e corações acima da Nina](docs/screenshots/nearby_hearts.png) | ![Retrato, nome e corações acima do comprador](docs/screenshots/nearby_hearts_suitor.png) |


O cachorro e o cavalo adulto conseguem contornar obstáculos ao ouvir o assobio. Os ícones aparecem quando o animal pertence ao jogador e está no mesmo mapa. No Android, toque no retrato para chamá-lo. O ícone do cachorro usa o amarelo do sprite original.

O **menu estilo Harvest Moon 64** reúne inventário, corações, fazenda e animais, inclusive o cachorro e o cavalo. Clique ou toque uma vez para inspecionar um item e novamente para selecionar. Segure e arraste para mover entre espaços compatíveis. Com o galpão remoto desativado, você pode consultar as ferramentas guardadas e retirá-las no galpão. Ativar a sacola de colheita acrescenta nove espaços ao inventário.

| Inventário | Corações | Fazenda | Animais |
|---|---|---|---|
| ![Inventário](docs/screenshots/pause_tools.png) | ![Corações](docs/screenshots/pause_hearts.png) | ![Fazenda](docs/screenshots/pause_farm.png) | ![Animais](docs/screenshots/pause_animals.png) |

### Estados salvos, melhorias e cheats

Os dez espaços de estado salvo exibem uma captura focada no personagem para ajudar a reconhecer o ponto da partida. Você também pode ajustar a duração dos dias, acelerar os diálogos, atravessar plantações, plantar uma semente por vez ou continuar jogando depois do terceiro ano. Há opções de ajuda da esposa na fazenda, filtros de imagem e mods em formato IPS ou BPS.

A opção **parar o relógio** congela a passagem das horas e permite avançar ao dia seguinte ao dormir. Há cheats de dinheiro, energia, madeira, água, ração, corações, felicidade, envios, clima e colisões. Com um diário carregado, também dá para encher o galpão, equipar uma ferramenta, melhorar a casa, obter frutas de poder e ajustar a hora ou a data ao acordar.

Em instalações novas, o computador começa em tela cheia e 16:9. O Android começa sem limite de largura, com analógico e botões por ação. A imagem suave, os indicadores e o menu estilo Harvest Moon 64 vêm ativados. O galpão remoto, a sacola de colheita e o toque para andar vêm desativados. As preferências já salvas são respeitadas.

Em **Melhorias → Mods**, você pode ativar **Deusa da Primavera** e **Pretendentes masculinos** separadamente. Os dois começam desativados.

## Atalhos padrão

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

## Compilação, créditos e licença

Os scripts de compilação são `build.bat` para Windows, `build_mac.command` para macOS e `build_android.bat` para gerar o APK no Windows. No Linux, use `cmake -S native -B build/native` e depois `cmake --build build/native`. Consulte as [instruções de compilação e verificação](README.md#building-and-checking).

O projeto de origem se baseia no trabalho da comunidade [HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp). Os [créditos completos](README.md#credits) identificam os projetos, bibliotecas e fontes utilizados. O código é distribuído sob a [licença PolyForm Noncommercial 1.0.0](LICENSE). Harvest Moon e os elementos do jogo pertencem aos respectivos titulares.
