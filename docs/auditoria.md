# Omawrite++ · Auditoria da escrita e da rolagem

> Registro histórico. Consulte a [entrega da prévia e das fases seguintes](fase-3.md) para ver a situação atual.

**26 de dezembro de 2026** · Base auditada `c660ecc`, derivada do Omawrite `f4e8f01`. Referência local do iA Writer 0.8 para Linux x86-64.

**A próxima entrega do plano é a fase 3, a prévia.** A base, a interface de escrita e os cenários principais de edição estão disponíveis. Já existem algumas peças de fases posteriores. A maior lacuna antes de conectar a prévia é definir como retomar a atualização quando o editor avançou várias revisões de uma vez.

## O que mudou na rolagem

Para reproduzir a sensação de travamento, injetei eventos de teclado e roda na janela Qt, com o cursor no início de um documento de 481 linhas com títulos, listas e parágrafos. A janela mede 1.080 × 720 e a área de leitura tem 636 px de altura. São medidas do **Omawrite++**, antes e depois da correção, com Qt 6.12.1, plataforma offscreen e renderização por software. Os instantes de amostragem são aproximados.

| Cenário | Antes | Depois |
|---|---|---|
| Shift + Page Down, posição inicial, após 70 ms e após 470 ms | 87 → 87 → 87 px | 0 → 333 → 605 px |
| 24 eventos de ⅛ de passo da roda, separados por cerca de 4 ms | 0 px ao concluir a sequência | 251 px ao concluir a sequência |
| Inversão do giro após 30 ms de pausa, posição na inversão, 75 ms depois e ao parar | 31 → 180 → 240 px | 303 → 186 → 163 px |
| Um passo da roda, após 60 ms e ao estabilizar | 14 → 120 px | 87 → 140 px |

O efeito mais importante é a inversão. Antes, o texto continuava descendo depois do pedido de subir. A roda reiniciava a curva a cada evento e a nova distância se somava ao destino pendente. Page Down apenas movia o cursor e o editor rolava o mínimo para torná-lo visível.

- [ScrollMotion.qml](../src/ScrollMotion.qml) mantém posição, destino e velocidade em uma única animação. O movimento usa amortecimento crítico, respeita o tempo de cada quadro e descarta o percurso restante na inversão. Escolhi 7 vezes o tamanho da fonte por passo da roda e taxas de amortecimento de 38/s na roda e 29/s no teclado. São parâmetros próprios, ajustáveis após testar dispositivos reais.
- [Main.qml](../src/Main.qml) acompanha o deslocamento em pixels do touchpad sem somar outra inércia. Page Up e Page Down preservam a altura visual do cursor quando possível e deixam algumas linhas em comum entre as páginas. A seleção com Shift acompanha o movimento. Girar a roda permite ler longe do cursor mesmo em modo máquina de escrever.
- A máscara de foco acompanha a posição da página. O editor prepara os marcadores numa faixa maior que a tela. Em uma nota de 5.001 linhas, três passos da roda produziram 14 mudanças de posição e 2 atualizações da faixa. A digitação de `# ` continua com alinhamento imediato.
- [scroll_tests.cpp](../tests/scroll_tests.cpp) cobre a roda fracionada, a troca de direção, os limites, a troca para touchpad, o zoom, o teclado, a leitura longe do cursor, o modo máquina de escrever, o redimensionamento e o encurtamento do documento durante a animação.

**Escala fracionária.** A 125%, arredondar cada evento de 1 px lógico para o pixel físico mais próximo fazia o deslocamento efetivo cair para 0,8 px. O teste agora envia 50 eventos consecutivos e exige 50 px de deslocamento lógico. A animação da roda mantém precisão interna e arredonda só na apresentação. Os eventos de touchpad preservam o deslocamento fornecido pelo sistema.

A comparação com o iA Writer é estática. Não medi latência ou velocidade no aplicativo de referência nem em um touchpad físico. O teste de 5.001 linhas cobre o editor de texto. A prévia HTML de 5.000 blocos terá de ser medida separadamente.

## Onde conferir no iA Writer

Os caminhos de pesquisa nesta seção partem da pasta `rea/`, que contém o repositório `omawrite-pp/`. O levantamento usou `OMAWRITE-PP-COMPLETO.md`, principalmente as seções 9, 11 e 12, `omawrite-pp-plan.md`, `omawrite-pp-knowledge-base.md`, os relatórios em `rea-output/` e os arquivos extraídos. O código do editor é independente. O aplicativo compilado dispensa esses arquivos.

| Pergunta | Evidência local | Consequência para o projeto |
|---|---|---|
| Onde a roda é tratada? | `decompiled/ia-writer-Draft/functions/0x55acf0.c`, `Draft::wheelEvent`, trata regiões horizontais e delega eventos ao Qt. O ELF `extracted/ia-writer` contém também `Glide::wheel`, `step` e `eventFilter`. | Estudar só o widget de texto deixa de fora o filtro de eventos. A existência dos símbolos sozinha não revela a curva de animação. |
| Quem controla a opacidade das barras? | Em `decompiled/ia-writer-Editor/functions/`, `0x275330.c` e `0x2784f0.c` tratam atividade e opacidade. `0x2762b0.c` consulta o estado de `Glide` em gestos horizontais. | Manter o aviso visual de rolagem independente da barra de título que desaparece ao digitar. Os gestos laterais para trocar painéis ficam para quando houver painéis. |
| Como manter a linha centralizada? | `0x249660.c`, `Editor::typewriter`, usa a centralização do editor de texto do Qt. | O Omawrite++ usa o retângulo do cursor no `TextEdit` QML. Leitura manual e edição precisam poder assumir o controle em momentos diferentes. |
| Onde entra a matemática da prévia? | `0x2761a0.c` trata a sincronização com a prévia. `extracted/update-preview.js`, linhas 384–542, trata âncoras e fim da página. `decompiled/ia-writer-samples/scrollsync_positionAt.c` mapeia posições. | LIS e PCHIP ajudam a localizar o mesmo trecho em duas superfícies com alturas diferentes. A velocidade da roda é um problema separado. |
| O que o outro aplicativo oferece? | `extracted/menus.ui` e `extracted/release-notes/whats-new-pt-BR.html` descrevem modos, prévia, biblioteca, atalhos, autoria e exportação. | Conferir o resultado de cada ação. A presença do item no menu, isoladamente, não demonstra como ele funciona. |

### Integridade dos arquivos de referência

Conferi `target_sha256` de cada um dos 19 índices contra o respectivo ELF extraído. Para cada entrada verifiquei `status`, arquivo em `relative_path` e SHA-256 do conteúdo. **3.371 entradas conferidas, zero divergências**. São 1.456 do CLI `writer` e 1.915 de 18 módulos da interface. Há seis amostras `.c` fora da contagem. Onze índices seguem o formato do REA e oito o formato local `omawrite-kuna-batches-v1`. Não usar `rea decompile-all --resume` nos oito índices locais.

| Agrupamento da interface | Entradas | Material mais útil |
|---|---:|---|
| Draft e Editor | 617 | `rea-output/editor-library.tsv`, `decompiled/ia-writer-Draft/decompile-index.json` |
| WriterNativeDocument, MDEditPlan, MDReferences, MDInlineMarkerController e markdownediting | 270 | `rea-output/omawrite-modulos.md` e índices por módulo |
| pagehtml e contentblocks | 93 | `decompiled/ia-writer-pagehtml/` e `rea-output/omawrite-modulos.tsv` |
| Library, libraryindex, fuzzy, librarysearch, quicksearch, librarycompletion e libraryoutline | 780 | `rea-output/libraryindex.md`, `rea-output/fuzzy-librarysearch.md` e `rea-output/editor-library.tsv` |
| PdfPages e docx | 155 | `decompiled/ia-writer-PdfPages/` e `decompiled/ia-writer-docx/` |

Os hashes verificam os arquivos armazenados. Há rotinas auxiliares, caminhos de exceção e imprecisões de pseudocódigo. A contagem de endereços não mede funcionalidades concluídas nem cobre todo o binário. Para localizar entradas individuais, usar `rea-output/indice-funcoes.html`.

## Andamento do plano original

O plano enumera a preparação como fase 0 e as entregas como fases 1 a 8. A coluna de situação usa os critérios do plano e o que está integrado à interface. Não atribuí um percentual a etapas de tamanhos tão diferentes.

| Fase | Situação no Omawrite++ | Comparação e próximo critério de aceitação |
|---|---|---|
| 0 · Base | **Concluída**. CMake, alvo próprio, instalação local, testes Qt e compilação sequencial. | A base original permanece separada. [CMakeLists.txt](../CMakeLists.txt) liga as dependências utilizadas hoje. Incluir as de prévia quando o painel existir. |
| 1 · Escrita | **Funcional**. Coluna ajustável, perfis Mono, Duo e Quattro, marcadores na margem, foco por frase/parágrafo, máquina de escrever, título e rodapé discretos, temas do Omarchy. | [TypographyLayout](../src/typographylayout.cpp), [FocusMask](../src/FocusMask.qml) e [testes de escrita](../tests/writing_tests.cpp). Perfis e tipografia são próprios. A entrelinha pode ficar pendente até o próximo arquivo para preservar o histórico. Validar finamente títulos quebrados, texto bidirecional e tabelas largas. |
| 2 · Edição | **Critérios principais atendidos**. Revisões assíncronas, seleção UTF-16, pares, listas, tarefas, tabelas, atalhos de formatação, campos, salvamento e posição do cursor. | `rea-output/omawrite-modulos.md` e `WriterNativeDocument::update` em `0xb7d040.c`. Os testes cobrem seleção depois de emoji, um desfazer, IME em tabela e pares colados versus automáticos. Ainda há percursos do texto inteiro e falta exercitar um IME real no desktop. |
| 3 · Prévia | **Próxima entrega**. [DocumentWorker](../src/documentsession.cpp) classifica linhas e reaproveita parte dos tokens. O editor ainda não possui painel HTML. | `pagehtml::wholeScript` em `0x3603f0.c`, `diff` em `0x361b30.c`, `Editor::received` em `0x26e410.c` e `update-preview.js`. Implementar prévia dividida e integral, modelos próprios, matemática, realce de código, atualização parcial, virtualização e sincronia. Validar 5.000 blocos com imagens. |
| 4 · Inclusões | **Preparação parcial**. Detecção de referências e monitor separado de arquivos locais existentes. | `contentblocks::process` em `0x4fb620.c` e `documentLocation` em `0x4e6390.c`. Faltam expansão comum à prévia e exportação, cache, CSV, aviso de ciclos, caminhos ambíguos e mapeamento da origem. |
| 5 · Biblioteca | **Pendente**. Ctrl+F busca no arquivo aberto. A formatação de `[[links]]` já existe. | `rea-output/libraryindex.md` e `fuzzy-librarysearch.md`. Faltam árvore de pastas, SQLite/FTS5, busca por caminhos, símbolos e conteúdo, autocompletar e sumário com movimentação de seções. Testar arquivos homônimos e renomeação de pastas. |
| 6 · Produtividade | **Parcial**. [SnippetEngine](../src/markdowneditengine.cpp) expande campos, data e hora, inclusive de `snippets.json`. Há uma lista de atalhos. | Faltam paleta pesquisável, configuração de atalhos recarregável e corretor ortográfico. Verificar conflitos e sugestões em português antes de habilitar o menu. |
| 7 · Revisão e autoria | **Pendente**. Dois dos cinco [modos de escrita](modos.md) estão ativos. O realce atual distingue sintaxe Markdown. | Restam classificação gramatical, revisão de estilo e autoria por intervalo. Usar dicionários, regras e modelos abertos. Testar marcação explícita, movimentação de trechos e desfazer. |
| 8 · Exportação | **Recursos básicos herdados**. [Backend](../src/backend.cpp) imprime e copia HTML por `QTextDocument`. Há instalação local pelo CMake. | `PdfPages` e `docx` oferecem referências para paginação e conversão. Faltam prévia paginada, fluxo de PDF e DOCX, exportações com inclusões, modelos equivalentes aos da prévia e pacote `PKGBUILD`. |

## Interface e modos

Conferi o menu de modos em português, a escrita com foco e linha centralizada no tema escuro, o tema claro em dinamarquês e o menu espelhado em árabe. A comparação com a captura fornecida mostra duas diferenças de uso. O acesso no rodapé do Omawrite++ é textual e há dois controles ativos. O plano prevê acrescentar os três modos linguísticos e de autoria quando houver resultados para mostrar. O lançador continua usando o ícone Papercraft de nome `omawrite`, conforme a preferência registrada.

Um ajuste útil em janelas estreitas é abreviar a família da fonte no cabeçalho e expor o nome completo ao passar o ponteiro. Na captura de 800 px com uma fonte personalizada e zoom alto, o nome da família foi truncado. A prioridade maior é manter a posição do texto estável quando as barras aparecem.

## Achados que merecem prioridade

1. **Antes de aplicar qualquer alteração parcial na prévia, registrar a revisão de origem.** Em [documentsession.cpp](../src/documentsession.cpp), o trabalhador atualiza seu buffer e a sessão publica só o resultado mais recente. Se a prévia exibe A e uma análise de B é descartada, o próximo cálculo pode descrever B → C. Aplicá-lo sobre A pode produzir conteúdo incorreto. É um risco para a futura prévia. A versão atual publica o conjunto de blocos. Proponho enviar revisão de base e de destino, pedir uma cópia completa em caso de divergência e testar A → B → C com B descartada.
2. **Medir digitação em documentos grandes separadamente da rolagem.** `Backend::editorTextChanged` ainda lê o documento inteiro com `toRawText`. `DocumentWorker::analyze` percorre palavras, grafemas e linhas, mesmo quando reaproveita marcações. Medir digitação no início e no fim de 5.000 e 50.000 linhas, incluindo colagem e desfazer. Se o custo crescer com o documento, propagar o intervalo editado e acumular contagens por bloco.
3. **Preservar a posição da leitura quando a altura mudar.** Para a fase 3, ancorar o primeiro bloco visível e seu deslocamento, inclusive quando uma imagem terminar de carregar. Evitar que a página de destino envie o mesmo evento de volta. O arquivo `update-preview.js` indica entrada na virtualização acima de 4.000 peças e um caminho de saída ao reduzir para 2.000 ou menos. Numeração CSS e seleção exigem testes próprios.
4. **Conferir a recuperação das inclusões.** `Backend::updateInclusions` monitora arquivos existentes dentro da pasta da nota. Se um arquivo desaparecer e voltar mais tarde, o caminho pode ficar fora da lista até nova análise. Testar remoção, recriação, salvamento por renomeação e mudança de pasta. Observar também o diretório pai quando necessário.
5. **Dar às tabelas largas um comportamento previsível.** `Draft::scrollRegion` em `0x559a00.c` indica tratamento horizontal localizado. O editor atual quebra linhas no `TextEdit`. [TableEngine](../src/tableengine.cpp) ainda zera alinhamentos na transposição e une conteúdo com `<br>`. Definir a regra de conversão e testar tabelas com caracteres largos, símbolos e barras escapadas antes de exportar.

## Vale descompilar mais?

**Não há bloqueio para iniciar a fase 3.** A primeira lista de prioridades do plano foi escrita antes dos testes das fases 1 e 2. Hoje, o melhor motivo para ampliar a pesquisa seria uma diferença concreta observada no uso.

| Dúvida ainda em aberto | Pesquisa mínima, apenas se necessária |
|---|---|
| O giro real ainda difere do iA Writer no mesmo dispositivo? | Primeiro comparar uma roda comum, uma de alta resolução e um touchpad em escalas de 100% e 125%. Registrar o deslocamento com um passo, uma sequência e uma inversão. Se houver diferença perceptível, os símbolos mais diretos são `Glide::configure` (`0x284ae0`), `Glide::wheel` (`0x285340`), `Glide::step` (`0x284fb0`) e `Glide::eventFilter` (`0x286390`). |
| A seleção deve revelar quanto texto acima e abaixo da linha? | Observar a seleção além do limite da janela. Em caso de dúvida, investigar `scrolling::revealedOffset` (`0x5d00c0`) e `scrolling::autoscrollSpeed` (`0x5d01e0`). |
| A prévia volta para o ponto errado ao rolar nos dois sentidos? | Usar primeiro `scrollsync_positionAt.c` e `update-preview.js`. Só se necessário, investigar `scrollsync::sourceAt` (`0x3c9270`), `around` (`0x3c9600`) e `fromPage` (`0x3c9790`). |
| Ainda faltam modelos para coordenação e estética? | `Session`, `SessionWorker`, `DraftLayout`, `typography`, `frame` e `bars` podem esclarecer casos específicos. Os testes atuais já cobrem revisão, composição, foco, posição e barras. Revisitar somente diante de uma falha reproduzível. |

Nesta auditoria não houve nova descompilação. Se for necessário pesquisar depois, manter uma tarefa por vez, prioridade baixa, um núcleo, no máximo 40 endereços por lote e pausa de pelo menos 20 segundos entre lotes. Preservar os índices e evitar análise global em segundo plano.

## Como verificar

A execução final das quatro suítes levou 99,17 s em um núcleo. O Qt registrou 175 resultados aprovados, incluindo inicialização e encerramento, sem falhas ou casos ignorados. A suíte de rolagem passou também a 125%, 150% e 200%. A tabela de medições usa as execuções locais registradas em `build/scroll-baseline.log` e `build/scroll-verified.log`, que ficam fora do Git.

O `qmllint` ainda sinaliza 12 referências a `Qt.application.layoutDirection` em componentes existentes. O menu espelhado foi renderizado na conferência em árabe. O ambiente de testes offscreen também emitiu avisos de `propagateSizeHints` na janela de atalhos.

Na raiz de `omawrite-pp/`, executar `./bin/test -V` para todas as suítes ou `ctest --test-dir build -R '^scroll_tests$' --parallel 1 -V` para a rolagem após compilar. Para testar escala fracionária, prefixar o segundo comando com `QT_SCALE_FACTOR=1.25`. Os tempos intermediários variam com a máquina. Os critérios relevantes são movimento durante a entrada, mudança de direção, posição de chegada e preservação da seleção.
