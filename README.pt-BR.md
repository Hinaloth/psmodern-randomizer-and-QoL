# PSModern

[English](README.md) | Português (Brasil)

[![CI](https://github.com/carbiecarbie/psmodern/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/carbiecarbie/psmodern/actions/workflows/ci.yml?query=branch%3Amain)
[![Última versão](https://img.shields.io/github/v/release/carbiecarbie/psmodern)](https://github.com/carbiecarbie/psmodern/releases)
[![Licença: GPL-3.0-or-later](https://img.shields.io/github/license/carbiecarbie/psmodern)](LICENSE)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

> [!IMPORTANT]
> O PSModern é um projeto de fã, não oficial, e **não inclui nenhum dado do
> jogo**. Você precisa de um dump do seu próprio cartucho de **Phantasy Star**
> para Master System (versão americana US Rev-A ou brasileira da Tec Toy).

O **PSModern** é uma reimplementação de código aberto em C++ de **Phantasy
Star** (Sega Master System, 1987/88) para **Windows, macOS e Android**, com
saves compatíveis entre plataformas. **O jogo inteiro já é jogável do começo ao
fim** em inglês ou português, preservando a imagem, o som, as regras e o ritmo
do cartucho original — com recursos modernos opcionais que começam todos
desligados.

| Tela inicial | Opções | Tela larga |
| --- | --- | --- |
| ![Tela inicial do PSModern](docs/images/start-screen.png) | ![Categorias de Opções na janela de RPG](docs/images/options.png) | ![Uma cidade no modo tela larga 16:9 de 344x192](docs/images/widescreen.png) |

<p align="center">
  <img src="docs/images/enhanced-battle.png" width="512" alt="Alis escolhendo um comando contra Medusa, com os pontos de vida e magia dos quatro integrantes do grupo"><br>
  <em>Combate contra Medusa com a interface opcional NOVA.</em>
</p>

## Reescrito em C++, sem emulador Z80

O projeto começou rodando o cartucho original em um Z80 virtual e reescrevendo
cada rotina em C++, uma por uma, comparando tudo com o original. Essa etapa
terminou: **o PSModern hoje roda só em C++ e não contém nenhum interpretador
Z80.** A sua ROM serve apenas como fonte de dados (gráficos, mapas, textos e
músicas).

O Z80 continua existindo apenas na suíte de testes, atuando como juiz ao lado do
código em C++ para conferir estado e ciclos instrução por instrução. No caminho,
documentamos [como o jogo funciona por dentro][how-it-works] (em inglês), em
linguagem acessível para quem não programa.

## Recursos opcionais

Com todas as opções desligadas, o PSModern se comporta exatamente como o
cartucho original. Você ativa só o que quiser pelo menu **Opções** dentro do
jogo (`Escape` ou botão `Y` no controle durante a exploração):

- **Encontros e recompensas ajustáveis:** controle a frequência de batalhas
  aleatórias (`0%` a `200%`) e o ganho de EXP (`100%` a `400%`). Por padrão, as
  mesetas de batalha acompanham a EXP. Você também pode escolher uma
  taxa independente de `100%` a `800%`. Usar
  **25% de encontros** e **400% de EXP / Meseta** deixa o ritmo parecido com o
  modo fácil do relançamento SEGA AGES no Nintendo Switch. Lutas fixas e da
  história não mudam.
- **Automapa de masmorras:** aperte `M` (ou `X` no controle) dentro de uma
  masmorra para ver os trechos já explorados do andar atual, salvo junto com
  cada partida. Escolha Lateral em Jogabilidade para acompanhar o andar
  enquanto caminha em tela larga.
- **Tela larga (Widescreen):** amplia o mapa-múndi, as cidades e o voo da nave
  para até `344x192` usando os próprios mapas e tiles do cartucho (no Windows e
  no macOS mostra de 320 a 344 colunas, conforme o formato da sua tela, então
  telas 16:10 também ficam preenchidas). Batalhas, menus e
  masmorras continuam centralizados nos `256x192` originais. Escolha `SIM` para
  escala inteira (pixels nítidos) ou `TOTAL` para aproveitar mais da tela com
  uma leve suavização.
- Escolha **TV de tubo** em **Imagem e som → Filtro de imagem** para ver a
  textura dos fósforos e o brilho de uma TV de tubo.
  A mesma opção funciona com as interfaces Original e Nova e em todos os
  modos de tela larga.
- **Aceleração (`1x` / `2x` / `4x`):** aperte `Tab` (ou `RB`) para acelerar o
  jogo mantendo a música e os efeitos sonoros no andamento e tom normais.
- **Nova interface (experimental, ainda não testada):** modo opcional
  (**Jogabilidade → Janelas do jogo → Aprimoradas**) com fonte proporcional, custo e efeito das
  magias, comparação de equipamentos nas lojas, contagem da bolsa e EXP para o
  próximo nível, usando os mesmos saves. Este recurso é experimental e ainda não
  foi testado — você pode voltar para `ORIGINAL` a qualquer momento.
- **Troca de idioma ao vivo:** alterne entre inglês e português durante a
  exploração sem reiniciar o jogo (quando tiver as duas ROMs adicionadas),
  usando um único arquivo de save compartilhado entre todos os idiomas.
- **Texto original em japonês:** escolha **Idioma → Cartucho → Japonês (ROM)**
  com as ROMs americana (US Rev-A) e japonesa registradas. O jogo segue as
  regras da versão americana e lê o texto e a fonte originais do seu dump japonês.
- **Traduções do SMS Power!:** importe a
  [versão oficial 2.6.1][sms-power-release] para habilitar oito das suas
  variantes com qualquer um dos cartuchos jogáveis e os mesmos saves:
  **SMS POWER!** (inglês localizado), **SMS LITERAL** (inglês literal),
  **SMS FRANCAIS**, **SMS FR. ETENDU** (francês com textos extras),
  **SMS PORTUGUES**, **SMS ESPANOL**, **SMS CATALA** e **SMS DEUTSCH**. Todas
  usam a nova interface (`NOVA`), que ainda é experimental. As dicas e os
  rótulos curtos que ela mostra durante o jogo seguem o idioma da variante. Os
  de francês, espanhol, catalão e alemão foram escritos pelo próprio projeto e
  ainda não foram revisados por falantes nativos; correções são bem-vindas.
- **Trilha sonora FM japonesa:** se você também tiver o cartucho japonês,
  alterne entre `PSG` e `FM` em **Imagem e som → Trilha e efeitos** para ouvir a
  música e os efeitos sonoros em FM.
- **Controles configuráveis:** teclado e controle funcionam juntos, e todas as
  teclas e botões podem ser alterados na tela **CONTROLES** dentro do jogo.
- **Mais opções de conforto:** em **Qualidade de vida**, **Chaves das portas** abre uma porta trancada ou
  mágica com um botão quando a chave está na bolsa, **Cursor dos menus** faz
  os menus lembrarem onde você deixou o cursor, e **Botão do Hovercraft**
  embarca no Hovercraft, depois que você o tiver, com só um botão quando você
  está de frente para o mar, e desembarca de frente para a terra. **Mapa
  revelado** mostra no automapa o andar inteiro da masmorra em que você está,
  **Paredes falsas** marca as passagens escondidas do jogo no automapa com hachuras até
  você atravessá-las, e **Alçapões** mostra os alçapões antes da queda (com o
  Mapa revelado, todos os da masmorra).

As opções são organizadas em páginas para você encontrá-las mais rápido:

<p align="center">
  <img src="docs/images/options-pages.png" alt="A página Qualidade de vida em Alçapões, a página Jogabilidade com o automapa em Botão e a página Imagem e som em português">
</p>

## Randomizador de itens

**RANDOMIZER**, abaixo de **PLAY** na tela inicial, começa um jogo em que os
itens trocaram de lugar entre baús das masmorras, recompensas de chefes,
presentes da história, os dois itens enterrados e as lojas. Toda semente pode
ser terminada. Digite ou sorteie uma semente e escolha o que muda: o estoque
das lojas, os baús de dinheiro, companheiros como itens, pessoas que dão um
item e uma dica, itens-chave baratos, baús vazios e experiência como item.
Avisos no pé da tela dizem o que você recebeu. Cada semente tem seus próprios
saves e uma lista de onde tudo foi parar ([detalhes][randomizer]).

<p align="center">
  <img src="docs/images/randomizer.png" alt="A tela inicial com Randomizer abaixo de Play, e a tela do randomizador com uma semente e suas configurações">
</p>

## Como instalar e jogar

### O que você precisa

Um dump `.sms` do seu próprio cartucho, **descompactado** (fora do `.zip`). O
PSModern valida o arquivo e avisa se a ROM não for uma das versões aceitas.

| Versão | SHA-1 |
| --- | --- |
| Americana (US Rev-A) | `07fcf297be4f4c9d92cd3f119a7ac48467e06838` |
| Brasileira (Tec Toy) | `fd8dad6acb6fa75dc8e9bbaea2a7e9fd486fc2dd` |

Extras opcionais:

- **Texto japonês e som FM:** registre a cópia do seu cartucho japonês (SHA-1
  `c9a40ddd217c58dddcd6b5c0fe66c3a50d3e68e4`) em **ADICIONAR ROM** na tela
  inicial. O texto requer a US Rev-A. O som FM é uma opção independente e
  funciona nos dois cartuchos jogáveis. Veja os ajustes de
  [idioma](docs/player-controls.md#language) e [som](docs/player-controls.md#sound) (em inglês).
- **Traduções do SMS Power!:** abra **TRADUCAO SMS POWER!** na tela
  inicial e escolha **Baixar e instalar**. Para instalar manualmente, importe
  **Source code (zip)** da [versão oficial 2.6.1][sms-power-release]. Escolha
  uma variante em **Idioma → SMS Power!** e confirme **Aplicar idioma**. As variantes inglesas importadas com uma versão
  anterior continuam funcionando; importe o ZIP de novo para ter as outras
  seis.

### Windows

1. Baixe `PSModern-<versão>-windows-x64.zip` na [página de Releases][releases] e
   extraia o conteúdo em uma pasta própria.
2. Dê dois cliques em `psmodern.exe`.

> [!NOTE]
> Como o `psmodern.exe` não tem assinatura digital, o Windows SmartScreen pode
> exibir um aviso de "editor desconhecido". Clique em **Mais informações** e
> depois em **Executar assim mesmo**.

### macOS (Apple silicon e Intel, macOS 11+)

1. Baixe `PSModern-<versão>-macos-universal.zip` na
   [página de Releases][releases], abra o arquivo e arraste o `PSModern.app`
   para a pasta Aplicativos.
2. Abra o `PSModern.app`.

> [!NOTE]
> O app não é notarizado pela Apple, então o macOS bloqueia a primeira
> abertura. Clique no `PSModern.app` com a tecla Control pressionada, escolha
> **Abrir** e depois **Abrir** de novo. No macOS 15 ou mais novo, tente abrir
> uma vez e depois clique em **Abrir Mesmo Assim** em **Ajustes do Sistema >
> Privacidade e Segurança**.

### Android (ARM, Android 7.0+)

1. Baixe `PSModern-<versão>-android-arm.apk` na [página de Releases][releases]
   pelo celular e instale (pode ser necessário permitir **Instalar apps
   desconhecidos** para o navegador ou gerenciador de arquivos).
2. Abra o **PSModern**. Funciona em pé ou deitado, com controles na tela ou
   controle físico.

### Primeira execução

Na primeira vez, use **Choose ROM file** para selecionar o seu arquivo
`.sms` descompactado. O PSModern passa a lembrar dele automaticamente
(no Android, o app guarda uma cópia interna). Escolha **Jogar** (no Android,
toque em **1**) na tela inicial ou use **Adicionar ROM**, **Idioma** e
**Controles** para ajustar do seu jeito.

### Saves

Os saves usam o formato `.sav` original do cartucho (compatível com emuladores
de Master System), acompanhados de uma cópia `.bak` e pequenos arquivos
auxiliares para opções, automapa e horários. A nova interface mostra a data
e a hora do último salvamento em cada espaço. Agradecemos a
[neohyuga](https://github.com/neohyuga/psmodern) pelas contribuições para
as recompensas de batalha e os horários dos saves. Todos os idiomas e plataformas usam o mesmo
formato.

Para transferir saves entre Windows, macOS e Android, feche o PSModern nos dois
aparelhos, faça backup da pasta de destino e copie os arquivos de dentro de
`shared/`:

- **Windows:** `%APPDATA%\PSModern\shared`
- **macOS:** `~/Library/Application Support/PSModern/shared`
- **Android:** `Android/data/org.psmodern.game/files/shared/`

## Controles rápidos

Teclado e o primeiro controle conectado funcionam ao mesmo tempo. Tudo pode ser
remapeado na tela **CONTROLES** (pela tela inicial ou pelo menu Opções).

| Ação | Teclado | Controle |
| --- | --- | --- |
| Mover | Setas | D-pad ou analógico esquerdo |
| Botão 1 / Botão 2 | `Z` / `X` | `A` / `B` (por posição) |
| Pause / Reset | `Enter` / `Backspace` | `Start` / `Back` |
| Desligar e ligar | `F5` | - |
| Aceleração (`1x`/`2x`/`4x`) | `Tab` | `RB` (ombro direito) |
| Menu de Opções | `Escape` | `Y` |
| Mapa da masmorra (com Automapa ligado) | `M` | `X` |
| Tela cheia | `Alt+Enter` | - |

No teclado do Mac, `Enter`, `Backspace` e `Alt` são `Return`, `Delete` e
`Option`.

Também dá para abrir direto pela linha de comando (no macOS, use
`PSModern.app/Contents/MacOS/PSModern`):

```sh
psmodern.exe "caminho/para/o-seu-jogo.sms" --encounter-rate 25 --experience-rate 400
```

Veja o [Guia do jogador e controles][controls] (em inglês) para os detalhes
completos de remapeamento, opções, nova interface, regras do automapa, tela
larga, saves e parâmetros de linha de comando.

## Compilando a partir do código-fonte

O build no Windows usa o [toolchain MSYS2 UCRT64 fixado][dependencies]. Em um
shell UCRT64:

```sh
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-rel
ctest --test-dir build-rel --output-on-failure
./build-rel/psmodern.exe "caminho/para/o-seu-jogo.sms"
```

- **macOS:** com as Xcode Command Line Tools, CMake e Ninja,
  `tools/package-macos.sh <pasta-de-saída>` compila o SDL2 e o `PSModern.app`
  universal; veja [macOS build](docs/dependencies.md#macos-build) (em inglês)
  para builds de desenvolvimento e testes.
- **Android:** siga o
  [guia de compilação Android](docs/dependencies.md#android-family-build) (em
  inglês) para compilar o APK por conta própria.

Os testes que precisam de ROM são pulados automaticamente quando ela não está
configurada. Veja [Desenvolvimento][development] para caminhos de ROMs de teste,
gravações e verificação em lockstep.

## Documentação

Toda a documentação técnica abaixo está em inglês:

- [Como o jogo funciona por dentro][how-it-works] — capítulos em linguagem
  simples sobre o hardware do Master System, controles, números aleatórios,
  grupo, som, masmorras, texto, mapa-múndi, menus, batalhas, interações, cenas e
  interrupções.
- [Guia do jogador e controles][controls] — controles, opções, nova interface,
  automapa, tela larga, saves e linha de comando.
- [Situação do projeto][status] e [Roteiro][roadmap] — arquitetura atual,
  verificação e planos futuros.
- [Histórico][history] — resumo de cada marco concluído.
- [Peculiaridades do original][quirks] — comportamentos curiosos do cartucho
  mantidos de propósito e diferenças entre as versões americana e brasileira.
- [Design][design] — objetivos e decisões de arquitetura.

## Créditos, aviso legal e licença

**Créditos da tradução SMS Power!:** Maxim (coordenação e programação), Z80
Gaiden (programação), Paul Jensen (tradução e edição), Satsu (tradução
adicional), Popfan (revisão do texto literal) e Frank Cifaldi (edição da
variante localizada). Francês: ichigobankai, Wil76, Elz e Vingazole, com
Cleeem na variante francesa estendida. Português brasileiro: ajkmetiuk.
Espanhol: kusfo. Catalão: kusfo e RetroAND. Alemão: Popfan. O quadro depois do
final e a tela **TRADUCAO SMS POWER!** mostram os tradutores da variante
escolhida.

O PSModern não é oficial e não tem ligação nem aprovação da SEGA ou da Tec Toy.
Phantasy Star é marca registrada da SEGA.

Distribuído sob a GNU General Public License versão 3 ou posterior
([GPL-3.0-or-later](LICENSE)). As bibliotecas de runtime incluídas no `.zip` da
release e suas licenças estão listadas em `THIRD-PARTY.txt`.

[releases]: https://github.com/carbiecarbie/psmodern/releases
[sms-power-release]: https://github.com/maxim-zhao/psrp/releases/tag/v2.6.1
[how-it-works]: docs/how-it-works/README.md
[controls]: docs/player-controls.md
[randomizer]: docs/player-controls.md#randomizer
[status]: docs/project-status.md
[roadmap]: docs/roadmap.md
[history]: docs/project-history.md
[quirks]: docs/original-quirks.md
[design]: docs/design.md
[dependencies]: docs/dependencies.md
[development]: docs/development.md
