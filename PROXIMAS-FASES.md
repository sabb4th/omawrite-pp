# Próximas fases do Omawrite++

A [v0.1.0](https://github.com/sabb4th/omawrite-pp/releases/tag/v0.1.0) é o ponto de partida. Este roteiro mantém a numeração original e propõe a ordem do trabalho. As caixas abertas indicam tarefas futuras. O [guia de uso](docs/fase-3.md) descreve o que já está disponível.

**Próxima entrega sugerida — estabilizar a escrita e a rolagem sincronizada.** Antes de ampliar a biblioteca ou a exportação, vamos medir como o editor responde a digitação, imagens e mudanças de direção no touchpad. O primeiro caso a reproduzir é a edição de um título com `# ` em uma nota longa com a prévia aberta.

| Ordem | Fase | O que já existe | Próximo resultado esperado |
|---|---|---|---|
| 1 | 0–3 · Escrita e prévia | Editor, perfis de fonte, foco, rolagem e prévia por blocos | Escrita estável e rolagem previsível no Wayland |
| 2 | 4 · Blocos de conteúdo | Inclusões locais e compartilhamento entre prévia e exportação | Referências precisas em várias pastas |
| 3 | 5 · Biblioteca | SQLite, FTS5, sumário, busca e sugestões | Índice atualizado sem atrasar a digitação |
| 4 | 6 · Produtividade | Paleta, atalhos adicionais, trechos e Hunspell | Configuração com mensagens de erro e sugestões no contexto |
| 5 | 7 · Revisão | Regras locais e atribuição explícita de autoria | Análise contextual opcional e preservação da origem em revisões |
| 6 | 8 · Publicação | Prova de PDF, cinco formatos de saída e pacote para Arch x86_64 | Documentos mais fiéis e empacotamento automatizado |

## Fases 0 a 3 · Estabilidade da escrita e da prévia

- [x] Corrigir o retorno ao primeiro título com Shift+Page Down seguido de Page Up. Na v0.1.0, o cursor podia parar após o marcador ou a página podia ficar parcialmente deslocada. A correção da v0.1.1 é coberta por `ScrollTests::pageAndSelection` com janelas de 706, 720 e 738 pixels de altura.
- [ ] Registrar uma linha de base no Omarchy com Qt, tema, escala, resolução, dispositivo de rolagem e tamanho das notas. Comparar uma nota curta, uma com 5.001 blocos e outra com imagens e tabelas.
- [ ] Digitar e apagar `# `, `## ` e `### ` no início e no meio da página. Verificar o cursor, a margem e a visibilidade das barras. Repetir com foco, máquina de escrever e prévia dividida.
- [ ] Rolar nos dois sentidos com mouse, touchpad e Page Up/Down. Inverter rapidamente o sentido, arrastar o divisor e alternar Ctrl+R e Ctrl+Shift+R durante a edição.
- [ ] Medir o tempo entre digitar e ver a nova revisão na página. Separar o custo da análise Markdown, da atualização visual e do recálculo de alturas. Reaproveitar análise de blocos quando as medições justificarem e comparar a saída com uma análise completa.
- [ ] Preservar o painel único de tipografia. Verificar que trocar o estilo da prévia mantém fonte, cursor e histórico do editor.

**Critério de conclusão.** Digitar títulos não provoca tremor nem pisca as barras. Uma imagem carregada acima da área visível mantém a seção de leitura. O fim do documento é alcançável pelas duas vistas, sem movimentos de retorno. Publicar medições antes e depois e registrar os testes manuais em Wayland.

Pontos de partida em [Main.qml](src/Main.qml), [PreviewPane.qml](src/PreviewPane.qml), [ScrollMap.js](src/ScrollMap.js), [page.js](src/preview/page.js) e [DocumentSession](src/documentsession.cpp). Ampliar [scroll_tests](tests/scroll_tests.cpp) e [preview_tests](tests/preview_tests.cpp).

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
