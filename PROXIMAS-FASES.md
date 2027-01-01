# Próximas fases do Omawrite++

A versão de referência é a [v0.2.0](https://github.com/sabb4th/omawrite-pp/releases/tag/v0.2.0). O [guia de uso](docs/fase-3.md) descreve o que já funciona. Este roteiro mantém os números do plano original. As caixas em aberto representam trabalho proposto.

**Próxima verificação** — executar `headingInContext` com o Qt WebEngine e conferir a digitação no Wayland. O novo teste combina títulos e rolagem em notas longas. Se houver movimento, identificar se começa no editor ou na prévia antes de mudar a sincronização.

| Ordem | Fase | O que já existe | Próximo resultado esperado |
|---|---|---|---|
| 1 | 0–3 · Escrita e prévia | Editor, perfis de fonte, foco, rolagem e prévia por blocos | Escrita estável e rolagem previsível no Wayland |
| 2 | 4 · Blocos de conteúdo | Inclusões locais e compartilhamento entre prévia e exportação | Referências precisas em várias pastas |
| 3 | 5 · Biblioteca | SQLite, FTS5, sumário, busca e sugestões | Índice atualizado sem atrasar a digitação |
| 4 | 6 · Produtividade | Paleta, atalhos adicionais, trechos e Hunspell | Configuração com mensagens de erro e sugestões no contexto |
| 5 | 7 · Revisão | Regras locais e atribuição explícita de autoria | Análise contextual opcional e preservação da origem em revisões |
| 6 | 8 · Publicação | Prova de PDF, cinco formatos de saída e pacote para Arch x86_64 | Documentos mais fiéis e empacotamento automatizado |

## Fases 0 a 3 · Estabilidade da escrita e da prévia

### O que já verificamos

- [x] Corrigir o retorno ao primeiro título com Shift+Page Down seguido de Page Up. A [correção](https://github.com/sabb4th/omawrite-pp/commit/7981395a6f1aff75fb2bfb92a3b4d8d2508e0d59) cobre janelas de 706, 720 e 738 pixels de altura.
- [x] Repetir as quatro suítes de escrita, edição, rolagem e prévia na v0.1.1. Em 28/12/2026, os executáveis locais produziram **48 resultados aprovados**, sem falhas ou casos ignorados, em 32,56 s. Ambiente de referência com Omarchy 4.6.3, Qt 6.12.1, um núcleo, baixa prioridade, Qt offscreen e renderização por software.

| Cenário executado | Resultado observado | O que ainda falta medir |
|---|---|---|
| [Escrita](tests/writing_tests.cpp) · `headingStaysStillWhileTyping` | Após `# `, as barras continuaram ocultas durante 17 caracteres. A posição do texto e a do cursor ficaram dentro da tolerância de 1 px. | Apagar o marcador e digitar no meio de uma nota longa com prévia dividida. |
| [Edição](tests/editing_tests.cpp) · `newestWins` | A sessão publicou a revisão mais recente no cenário de teste. | Confirmar a revisão efetivamente exibida após uma sequência de edições e trocas de vista. |
| [Rolagem](tests/scroll_tests.cpp) · `pageAndSelection` | Na janela de 1.080 × 720, Page Down com Shift deslocou o texto em 0, 358 e 605 px nas leituras inicial, de 70 ms e de 470 ms. Page Up devolveu o cursor e a vista ao início. | Comparar a resposta física da roda e do touchpad no Wayland. |
| [Prévia](tests/preview_tests.cpp) · `liveWindow` | A nota com 5.001 parágrafos iguais manteve menos de 250 blocos na página. O teste levou o editor até o meio e trouxe a vista de volta ao topo pela prévia. | Comparar a seção visível nas duas vistas com alturas variadas, inclusive depois de carregar uma imagem. |

As posições são amostras de uma execução. A duração das suítes inclui esperas dos testes. Para avaliar a fluidez, precisamos medir separadamente o tempo de resposta à tecla e o tempo até a página refletir a edição. O WebEngine emitiu avisos gráficos no ambiente sem tela e um aviso sobre a futura descontinuação da forma atual de criar perfis.

### 1. Títulos, cursor e barras

- [x] Criar o caso `headingInContext` em [preview_tests.cpp](tests/preview_tests.cpp) com parágrafos numerados, eventos de teclado e composição de `ã`. O teste confere a posição do texto e do cursor, a rolagem e as barras em cada tecla do título e após um quadro. Verifica também se a prévia permanece visível entre revisões.
- [x] Conferir em [writing_tests.cpp](tests/writing_tests.cpp) a mudança única de largura ao abrir e fechar a biblioteca, os atalhos durante as transições e a persistência da preferência de [animações](docs/modos.md#animações-da-interface).
- [x] Corrigir o deslocamento horizontal de `### ` após estreitar a coluna. Em uma janela de 1.080 × 720 com divisão em 40%, a margem de 38 px ficava menor que o marcador. O editor agora reserva a largura medida de `### ` antes da digitação, até 20% da área de escrita. O caso `narrow-split` com IBM Plex Mono falhou com a margem anterior e passou com a nova.

Em 31/12/2026, as notas curta e longa passaram com a prévia fechada. Uma execução adicional com o navegador simulado passou nos oito cenários de digitação. O ambiente de teste bloqueou a inicialização do Qt WebEngine. A sincronização com a página real e o comportamento no Wayland seguem pendentes.

- [ ] Em uma janela de 1.080 × 720, abrir Ctrl+R, posicionar o cursor numa linha vazia perto do parágrafo 2.500 de 5.001 e esperar a prévia alcançar a edição. Digitar `# ` e `Uma manhã no cais`, apagar o marcador e reaplicá-lo. Repetir com `## ` e `### `. Comparar com a mesma edição em [uma nota curta](docs/exemplo.md) e com a prévia fechada.
- [ ] Medir a origem do primeiro caractere do título, a posição do cursor na janela, a rolagem e a opacidade das barras logo após cada tecla e no quadro seguinte. Repetir com foco por frase, máquina de escrever e os dois modos combinados. Separar a entrada de caracteres compostos da digitação simples.

**Aceite proposto.** Quando houver margem suficiente e a linha não quebrar, o corpo do título e o cursor desenhado devem ficar a até 1 px das posições esperadas. Depois de sumirem, as barras devem permanecer ocultas enquanto o editor conservar o foco e o ponteiro estiver parado. Remover o marcador deve preservar o texto e restaurar a apresentação de parágrafo. Em janela estreita, verificar também se o marcador continua acessível.

**Como investigar.** Se o salto ocorrer com a prévia fechada, observar a ordem de `refreshLayout()`, `followCaret()` e `ensureCursorVisible()` em [Main.qml](src/Main.qml) e o recuo em [TypographyLayout](src/typographylayout.cpp). Se aparecer apenas na divisão, registrar a primeira mudança de `contentY` e a origem da chamada em [PreviewPane.qml](src/PreviewPane.qml). Se apenas as barras piscarem, registrar foco, estado de digitação e visibilidade dos painéis.

### 2. Rolagem, imagens e troca de vista

- [x] Testar uma nota de 100 seções numeradas com tabelas, código, parágrafos de tamanhos diferentes e um PNG em uma nota incluída. Em [writing_tests.cpp](tests/writing_tests.cpp), `inlineImageChangesRefreshOnlyThePreview` cria a pasta e a imagem, substitui o PNG de 32 por outro de 240 pixels de altura e confere a alteração de um único bloco. Depois, remove e recria o arquivo. O cursor permanece na seção 51.
- [x] Testar a geometria de [page.js](src/preview/page.js) no motor JavaScript do Qt com [medidas simuladas](tests/preview_dom.js). Em `pageGeometry`, o bloco de índice 40 permanece 7 px acima do topo após o aumento de 208 px na imagem. Uma resposta antiga que antes reposicionava a página em 2.000 px agora preserva o gesto mais recente em 700 px. A página com 5.001 blocos alcança os dois extremos após recalcular as alturas.
- [x] Testar em [scroll_tests.cpp](tests/scroll_tests.cpp) o percurso de até uma tela ao escolher uma seção no Sumário, a interrupção pelo touchpad simulado, a navegação sem animações e a centralização no modo máquina de escrever.
- [ ] Conferir no WebEngine a distância da seção ao topo antes e depois da substituição da imagem. O teste de arquivos e o de geometria exercitam essas etapas separadamente.
- [ ] Rolar a partir de cada painel até o início, o meio e o fim. Inverter a direção durante a animação, trocar da roda para o touchpad, arrastar o divisor e testar Ctrl+R, Ctrl+Shift+R e Esc. Repetir enquanto chega uma nova revisão.
- [ ] Rodar `viewChangesKeepEditorState` com o WebEngine. O teste arrasta o divisor, escolhe Serif para a prévia, alterna as vistas e confere a fonte de escrita, a seleção e Ctrl+Z. As variantes Mono e fonte personalizada passaram com o navegador simulado.

**Aceite proposto.** Sem nova entrada, o movimento deve parar sem retorno ao trecho anterior. Depois de estabilizar a imagem, o mesmo parágrafo de referência deve continuar visível. As duas vistas devem alcançar os extremos sem prender o cursor. Trocar o estilo de leitura deve preservar a seleção e o histórico de escrita.

**Como investigar.** Comparar o momento do gesto com as medições devolvidas pelo WebChannel. Verificar se uma resposta antiga consegue reposicionar a vista depois de um novo gesto. Conferir a restauração da âncora em [page.js](src/preview/page.js), a interpolação em [ScrollMap.js](src/ScrollMap.js) e a interrupção da animação em [ScrollMotion.qml](src/ScrollMotion.qml). O editor já aplica diretamente os deslocamentos em pixels do touchpad. Testar a inversão antes de adicionar qualquer suavização extra.

### 3. Medir antes de otimizar

- [x] Instrumentar o editor, a análise, a publicação e a aplicação na página. O [programa de medição](tests/writing_bench.cpp) permite ativar o WebEngine para medir a confirmação, o quadro seguinte e a duração interna da atualização.
- [x] Comparar a primeira abertura, 30 edições isoladas e uma sequência contínua na nota curta, na de 5.001 parágrafos e na mista. A [comparação local](docs/desempenho.md) cobre até a publicação no modelo Qt e inclui as [180 amostras](docs/desempenho.csv).
- [x] Reduzir a espera e o trabalho repetido por revisão. A [sessão](src/documentsession.cpp) reconta as linhas afetadas e reutiliza o HTML fora de edições simples. A [página](src/preview/page.js) mede apenas o bloco substituído quando a geometria anterior é válida. Os [testes diferenciais](tests/editing_tests.cpp) comparam a saída com uma análise completa.
- [ ] Repetir as três medições com o WebEngine real no Wayland. Registrar a confirmação de aplicação e o quadro seguinte. Incluir na validação manual uma nota com imagens locais.

### 4. Validação e passagem para a fase 4

Para repetir o recorte automático a partir da raiz do projeto em Linux, use um núcleo disponível. O exemplo usa o núcleo 0. Se já houver uma compilação atualizada, basta executar o segundo comando.

```sh
taskset -c 0 nice -n 16 ./bin/build
QT_QUICK_BACKEND=software QSG_RENDER_LOOP=basic OMP_NUM_THREADS=1 \
  taskset -c 0 nice -n 16 ctest --test-dir build --parallel 1 --no-tests=error -V \
  -R '^(writing|editing|scroll|preview)_tests$'
```

Antes de encerrar esta etapa, executar também `./bin/test -V` e registrar a conferência manual no Wayland. As medições manuais seguem pendentes.

| Ambiente e cenário | Evidência a registrar | Estado |
|---|---|---|
| Omarchy e Wayland · títulos | Qt, tema, resolução, escala, perfil, modo de foco e eventual deslocamento do texto | Pendente |
| Mouse e touchpad · inversão | Dispositivo, vista de origem, trecho antes e depois e ocorrência de movimento residual | Pendente |
| Nota mista · imagem, divisor e tipografia | Parágrafo de referência, posição, seleção e desfazer | Pendente |
| Três notas · custo por revisão | Mediana e percentil 95 antes e depois, com a mesma configuração | [Medido até o modelo Qt](docs/desempenho.md). Navegador pendente |

**Próxima decisão.** Avançar para a fase 4 quando os casos de regressão estiverem cobertos e a validação manual estiver registrada. Se restar alguma divergência, anotar a combinação exata que a reproduz. A primeira tarefa da fase 4 será resolver duas notas homônimas sem perder a origem do bloco durante a rolagem.

## Fase 4 · Blocos de conteúdo

- [ ] Permitir escolher a origem de uma inclusão entre pastas explicitamente adicionadas à biblioteca. Manter o caminho relativo atual como primeira opção. Em caso de ambiguidade, mostrar os caminhos completos para escolha.
- [ ] Atualizar a prévia quando uma dependência aninhada mudar, for renomeada, desaparecer ou voltar. Preservar o mapeamento entre o bloco renderizado e a linha da nota principal.
- [ ] Conferir a mesma expansão em cópia, Markdown, HTML, PDF e DOCX. Cobrir CSV com aspas, separadores e quebras de linha, referências cíclicas e arquivos fora das pastas autorizadas.

**Critério de conclusão.** Com duas notas chamadas `Resumo.md`, prévia e exportação exibem a escolhida. Um ciclo ou arquivo indisponível gera um aviso na posição da inclusão e mantém o restante da nota legível.

Começar por [ContentBlocks](src/contentblocks.cpp), [Backend](src/backend.cpp) e [content_tests](tests/content_tests.cpp).

## Fase 5 · Biblioteca e busca

- [ ] Medir a primeira indexação e as atualizações após alterar um único arquivo. Registrar duração, uso de memória e número de arquivos relidos.
- [ ] Reduzir varreduras amplas durante renomeações e salvamentos em sequência. Priorizar a edição aberta quando a indexação e a prévia coincidirem.
- [ ] Testar buscas rápidas em sequência, aliases de wikilinks, nomes repetidos, hashtags e filtros por pasta. Verificar a seleção atual do sumário e a reordenação por teclado e arraste.

**Critério de conclusão.** Ao renomear uma pasta, os resultados antigos desaparecem sem duplicar entradas. Uma consulta lenta anterior nunca substitui a atual. Mover uma seção com subtítulos respeita H1 a H6 e permite desfazer com uma ação.

Começar por [LibraryIndex](src/libraryindex.cpp), [LibraryController](src/librarycontroller.cpp), [LibraryPanel.qml](src/LibraryPanel.qml) e [library_tests](tests/library_tests.cpp).

## Fase 6 · Comandos, trechos e ortografia

- [ ] Mostrar qual atalho está em conflito ou reservado e qual arquivo precisa de correção. Manter a última configuração válida se a nova tiver erro.
- [ ] Conferir correspondência entre paleta, ajuda de atalhos e comandos disponíveis em cada modo. Completar traduções dos controles que ainda aparecem em inglês.
- [ ] Oferecer sugestões ortográficas junto à palavra e facilitar a escolha de dicionário por documento. Testar português brasileiro, inglês e a ausência de dicionários.
- [ ] Validar trechos pessoais com campos repetidos, data e hora, navegação reversa, cancelamento e desfazer.

**Critério de conclusão.** Corrigir um arquivo de configuração atualiza o comando sem reiniciar. Um atalho duplicado produz aviso e preserva o salvamento. Aceitar uma sugestão altera somente a palavra escolhida.

Começar por [CommandPalette.qml](src/CommandPalette.qml), [ReviewController](src/reviewcontroller.cpp), [editing_tests](tests/editing_tests.cpp) e [review_tests](tests/review_tests.cpp).

## Fase 7 · Estilo, gramática e autoria

- [ ] Avaliar um analisador local opcional com licença compatível. Comparar as regras atuais e o analisador em frases ambíguas em português e inglês. Conservar o funcionamento sem modelos instalados.
- [ ] Explicar cada alerta de estilo e permitir ignorar uma ocorrência ou desativar uma regra. Verificar código, destinos de links e fórmulas.
- [ ] Preservar as marcas de origem ao reordenar seções, colar, desfazer e refazer. Planejar recuperação entre revisões externas com confirmação quando houver ambiguidade. A autoria continua sendo uma declaração do usuário.

**Critério de conclusão.** Revisar uma nota não modifica seu Markdown. Depois de salvar e reabrir, os intervalos marcados continuam corretos. Um texto externo incompatível nunca recebe marcas antigas silenciosamente.

Começar por [ReviewController](src/reviewcontroller.cpp), [MarkdownHighlighter](src/markdownhighlighter.cpp), [Modos](docs/modos.md) e [review_tests](tests/review_tests.cpp).

## Fase 8 · Exportação e distribuição

- [ ] Configurar margens, capa, cabeçalhos, rodapés e numeração na prova e no PDF final. Conferir destinos de links e marcadores de títulos.
- [ ] Melhorar tabelas, imagens e estilos no DOCX. Avaliar equações editáveis em OMML e uma representação alternativa quando a conversão falhar. Documentar o que a inserção de DOCX preserva.
- [ ] Comparar uma nota de referência em PDF, DOCX, ODT, HTML e Markdown. Incluir acentos, citações, tabelas, equações, imagens locais e uma inclusão aninhada.
- [ ] Automatizar a geração do pacote em ambiente limpo, conferir dependências e gerar SHA256SUMS. Testar instalação, atualização e remoção no Arch/Omarchy, mantendo a coexistência com o Omawrite original.

**Critério de conclusão.** Comparar a prova paginada com o PDF salvo. Abrir o DOCX no LibreOffice e conferir conteúdo, ordem e imagens. Em uma instalação limpa, abrir o aplicativo pelo lançador e testar Ctrl+R sem os arquivos do projeto.

Começar por [DocumentExport](src/documentexport.cpp), [PdfProof.qml](src/PdfProof.qml), [ExportPanel.qml](src/ExportPanel.qml) e [content_tests](tests/content_tests.cpp).

## Como registrar uma entrega

1. Reproduzir o caso com uma nota sintética, sem dados pessoais. Conferir os [critérios de aceitação](docs/aceitacao.md).
2. Acrescentar um teste de regressão e executar `./bin/test -V`. Os scripts locais usam uma tarefa por vez. Evitar compilações simultâneas.
3. Para alterações de interface, conferir temas claro e escuro, janela estreita e uso real no Wayland. Registrar separadamente o que foi observado em testes automáticos e no desktop.
4. Marcar a tarefa concluída e incluir o commit, o teste ou a medição correspondente. Atualizar o guia de uso e as limitações conhecidas antes da próxima release.
