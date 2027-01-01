# Omawrite++

![Editor e prévia ao vivo do Omawrite++](docs/previa.png)

Editor Markdown para o Omarchy, baseado no [Omawrite](https://github.com/omacom/omawrite/tree/f4e8f013ce8146ef0688573aef0f6ea3f272ad9b). O executável, o identificador de janela, as preferências e os rascunhos usam o nome `omawrite-pp`. É possível manter os dois aplicativos instalados. O lançador usa o ícone Papercraft do Omawrite fornecido pelo tema do Omarchy.

[Próximas fases e critérios de conclusão](PROXIMAS-FASES.md) · [Guia de uso](docs/fase-3.md) · [Desempenho](docs/desempenho.md) · [Releases](https://github.com/sabb4th/omawrite-pp/releases)

## Instalar no Omarchy ou Arch Linux

Baixe o pacote para x86_64 e o arquivo `SHA256SUMS` na [release v0.2.0](https://github.com/sabb4th/omawrite-pp/releases/tag/v0.2.0). No diretório dos downloads, confira a soma e instale o pacote.

```sh
sha256sum -c SHA256SUMS && sudo pacman -U ./omawrite-pp-0.2.0-1-x86_64.pkg.tar.zst
```

Abra **Omawrite++** com Super + Espaço ou execute `omawrite-pp`. Use Ctrl+R para abrir a prévia. Caso já tenha compilado o aplicativo em `~/.local`, confira com `command -v omawrite-pp` qual versão tem prioridade. O pacote instala o executável em `/usr/bin`.

## Compilar a partir do código

São necessários CMake 3.21+, um compilador C++17 e Qt 6 com Quick Controls, D-Bus, PrintSupport e os cabeçalhos privados de Gui para os testes. No Omarchy, os pacotes principais são `base-devel`, `cmake`, `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `qt6-webengine` (inclui Qt Quick PDF), `qt6-webchannel`, `sqlite` com FTS5, `md4c` 0.6+, `tree-sitter`, `libzip` e `hunspell`. Instale também as gramáticas desejadas, incluindo `tree-sitter-c` para o teste de realce, e dicionários Hunspell. A escolha de arquivos depende do portal XDG da sessão gráfica.

```sh
./bin/test
./build/omawrite-pp
./build/omawrite-pp caminho/nota.md
```

A compilação e os testes rodam sequencialmente, com prioridade baixa. Para instalar no lançador local, use `cmake --install build --prefix "$HOME/.local"`. O comando `./build/omawrite-pp --help` funciona sem uma sessão gráfica.

## Escrita

Clique no nome do perfil no canto superior direito para ajustar a coluna de 64 a 80 caracteres, o zoom e a tipografia. O perfil **Mono** usa IBM Plex Mono. **Duo** estreita alguns caracteres latinos, espaços e sinais. **Quattro** usa uma fonte proporcional, com preferência por IBM Plex Sans e alternativas instaladas no sistema. No mesmo painel, clique em **Fonte** para filtrar as famílias instaladas. Com a prévia aberta, use **Prévia** para trocar apenas o estilo de leitura.

A entrelinha começa em 140% e pode variar de 110% a 180%. Em documentos sem histórico de edição, o ajuste aparece na hora. Se houver ações para desfazer ou refazer, o painel avisa que o ajuste valerá a partir do próximo documento aberto ou criado. Assim você mantém o histórico de alterações.

Em janelas pequenas a coluna encolhe. Os marcadores de títulos, listas, tarefas e citações ficam na margem quando há espaço. Eles continuam no arquivo e podem ser editados. As barras desaparecem durante a escrita. Mover o mouse, pressionar Alt ou F10 traz os controles de volta.

A biblioteca e a busca deslizam ao abrir e fechar. Ao escolher um título no **Sumário**, o editor desliza até a seção. A prévia ganha uma transição na primeira exibição. Para desligar esses efeitos, abra **Modos** com Ctrl+Shift+L e desative **Animações da interface**. A preferência fica salva para a próxima sessão.

Clique no contador inferior para alternar entre palavras, caracteres e estimativa de leitura a 220 palavras por minuto. A contagem inclui o Markdown e trata sequências Unicode como grafemas.

A roda do mouse acumula o movimento enquanto você gira e muda de direção assim que você inverte o giro. O touchpad acompanha os dedos. No modo máquina de escrever, é possível rolar para consultar outra seção e voltar ao centro ao retomar a digitação.

| Atalho | Ação |
|---|---|
| Page Up, Page Down | Mover o cursor e a página juntos. Segure Shift para estender a seleção |
| Ctrl+R, Ctrl+Shift+R | Alternar prévia dividida ou leitura em janela inteira |
| Ctrl+E | Abrir a biblioteca, com a aba Sumário |
| Ctrl+Shift+O | Abrir a busca rápida da biblioteca |
| Ctrl+Espaço | Sugerir vínculos e etiquetas no editor |
| Ctrl+Shift+P | Buscar um comando, corrigir a palavra atual ou marcar a seleção |
| Ctrl+Shift+L, Ctrl+Shift+A | Abrir Modos ou alternar as marcas de autoria |
| Ctrl+Alt+E | Conferir o PDF, exportar, copiar ou inserir texto de DOCX |
| Ctrl+Shift+M ou clique direito | Abrir Formatar e as ações da tabela atual |
| Ctrl+1 a Ctrl+6 | Alternar o nível de título |
| Ctrl+Shift+E, Ctrl+Shift+H | Código em linha e destaque |
| Ctrl+Shift+K, Ctrl+Shift+4 | Wikilink e fórmula |
| Ctrl+Shift+F | Abrir tipografia |
| Ctrl+Shift+D | Alternar foco entre frase, parágrafo e desligado |
| Ctrl+Shift+T | Centralizar a linha do cursor no modo máquina de escrever |
| F11 ou Super+F | Alternar tela cheia |
| Alt ou F10 | Mostrar as barras |
| Ctrl+=, Ctrl+-, Ctrl+roda, Ctrl+0 | Ampliar, reduzir ou restaurar o tamanho |
| Ctrl+O, Ctrl+N | Abrir arquivo ou nova janela |
| Ctrl+S, Ctrl+Shift+S | Salvar ou salvar como |
| Ctrl+F, Ctrl+H | Localizar ou substituir |
| Ctrl+B, Ctrl+I, Ctrl+Shift+X, Ctrl+K | Negrito, itálico, tachado e link |
| Ctrl+Z, Ctrl+Shift+Z ou Ctrl+Y | Desfazer ou refazer |
| Ctrl+Shift+C, Ctrl+P | Copiar como HTML ou imprimir |
| Ctrl+W, Ctrl+Q | Fechar a janela com confirmação de alterações pendentes |
| F1 ou Ctrl+? | Ver atalhos |

O editor acompanha tema, idioma e escala de texto do Omarchy. Arquivos gravados são salvos após 5 segundos sem edição ou 30 segundos de escrita contínua. Durante a composição de caracteres o editor tenta de novo a cada segundo. A posição do cursor é guardada no atributo estendido `user.net.omawrite.editingPosition` com alternativa nas preferências do Qt. Um rascunho novo aguarda a primeira gravação explícita. O editor oferece recuperação após encerramento anormal e avisa sobre alterações externas.

[Modos](docs/modos.png) · [Painel de tipografia](docs/tipografia.png) · [Foco e máquina de escrever](docs/foco.png)

## Edição Markdown

O menu **Modos** reúne foco, máquina de escrever, realce gramatical, estilo e autoria. Consulte [como usar os cinco modos](docs/modos.md).

**Listas e tarefas.** Enter continua a lista e desmarca a próxima tarefa. Enter em um item vazio encerra a lista. Tab e Shift+Tab alteram o recuo. Clique na caixa para alternar seu estado. Shift+Enter insere uma quebra simples.

**Delimitadores.** O editor completa parênteses, colchetes, chaves, aspas, asteriscos, sublinhados, crases e cifrões conforme o contexto. Backspace entre as duas partes de um par automático vazio remove ambas. Espaços de borda ficam fora da ênfase. Use **Formatar** para citações e alertas NOTE, TIP, IMPORTANT, WARNING e CAUTION.

**Tabelas.** Use **Formatar → Inserir tabela** ou escreva um cabeçalho seguido pela linha de separação Markdown. Navegue pelas células com Tab e Shift+Tab. Enter avança uma linha e cria outra ao final. A tabela se ajusta após uma pausa na digitação. O menu dentro de uma tabela oferece linhas, colunas, ordenação pela coluna atual, alinhamento, transposição e espaçamento. Unir guarda os dois conteúdos na primeira célula separados por `<br>`. Dividir exige uma célula vazia à direita. A transposição zera o alinhamento das colunas.

**Trechos.** Digite `;data`, `;hora`, `;link`, `;nota` ou `;tabela` e pressione Tab ou Espaço. Tab e Shift+Tab percorrem os campos. Esc encerra a navegação. Para criar atalhos próprios, salve um objeto JSON em `~/.config/Omacom/omawrite-pp/snippets.json`. O aplicativo consulta o arquivo a cada expansão.

```json
{
  ";reuniao": "## ${1:Assunto} · {{date}} {{time}}\n\n- ${2:Decisão}\n- [ ] ${3:Próximo passo}${0}"
}
```

Os campos numerados seguem a ordem crescente e `${0}` marca a posição final. O gatilho começa com ponto e vírgula no início da linha ou depois de espaço.

## Desenvolvimento

Leia o [guia da prévia, da biblioteca, da revisão e da exportação](docs/fase-3.md) e a [auditoria anterior de rolagem](docs/auditoria.md).

Consulte [os critérios de aceitação](docs/aceitacao.md). A suíte usa a plataforma Qt offscreen. O teste de comunicação com o portal cria um D-Bus privado e informa quando o ambiente impede essa operação. Para listar os resultados individuais, rode `./bin/test -V`.

O código segue a [licença MIT](LICENSE) do Omawrite. As fontes IBM Plex Mono incluídas no projeto original seguem a [SIL Open Font License](fonts/OFL.txt). A prévia inclui [KaTeX 0.16.27](src/preview/katex/LICENSE) para exibir fórmulas sem conexão.
