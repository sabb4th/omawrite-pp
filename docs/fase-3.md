# Omawrite++ · Da escrita à publicação

Esta entrega reúne a prévia da fase 3 e as primeiras integrações das fases 4 a 8. A base continua em C++17, Qt Quick e QML. O programa funciona sem o AppImage, o REA e os dados do iA Writer.

## Estado do plano

| Fase | Entrega utilizável | Trabalho restante |
|---|---|---|
| 3 | Prévia ao vivo com atualização por blocos, seis estilos e rolagem nos dois sentidos | Medir a aplicação no navegador em notas extensas com muitas imagens |
| 4 | Inclusões locais em prévia, cópia e exportação | Resolução entre pastas da biblioteca |
| 5 | Índice local, busca, sumário e sugestões | Medir o custo de reindexação em coleções grandes |
| 6 | Paleta de comandos, atalhos adicionais, trechos e Hunspell | Mostrar conflitos de atalhos na interface |
| 7 | Regras locais e autoria explícita | Análise contextual e histórico de revisões |
| 8 | Prova de PDF e exportação em cinco formatos | Equações do Word, cabeçalhos e distribuição em pacote |

Os textos novos estão disponíveis em português brasileiro e europeu, inglês, árabe, dinamarquês, espanhol do México e francês. Nos demais idiomas, esses controles ainda aparecem em inglês. O ícone continua sendo o Papercraft do Omawrite fornecido pelo tema do Omarchy.

## Um controle de tipografia

Abra **Ctrl+Shift+F**. Escolha Mono, Duo ou Quattro, ou abra **Fonte**, pesquise uma família instalada e pressione Enter. A seleção antiga do Omawrite continua disponível no mesmo painel. Tamanho, largura da coluna e entrelinha são ajustes de escrita. Se já houver histórico de desfazer, a mudança de entrelinha fica para o próximo documento.

Com a prévia aberta, o campo **Prévia** escolhe o estilo da página de leitura. Isso permite, por exemplo, escrever em Mono e revisar em Serif. A escolha de leitura preserva a fonte do editor.

![Tipografia](tipografia.png)

## Fase 3 · Prévia ao vivo

1. Abra uma nota e pressione **Ctrl+R**. Arraste o divisor para ajustar a largura ou dê dois cliques para restaurá-la.
2. Edite um parágrafo e role qualquer lado. As duas vistas usam os blocos correspondentes como referência, mesmo quando as linhas quebram em lugares diferentes.
3. Use **Ctrl+Shift+R** para leitura em janela inteira. Esc volta à divisão e Ctrl+R volta ao editor.

![Nota com tarefas, equação, código e tabela](previa-escura.png)

O editor só carrega o WebEngine ao abrir a prévia. O programa agrupa teclas próximas e também tenta publicar durante a escrita contínua. Ao editar uma linha isolada de prosa ou um título simples, pode reaproveitar os demais blocos. Mudanças estruturais ou dependências externas exigem a análise completa com MD4C.

Quando a revisão confere, o modelo envia apenas a faixa alterada. Se uma atualização se perder, a página recebe uma cópia completa. A troca de um único bloco visível permite medir só aquele trecho e manter a posição de leitura. Consulte as [medições de escrita e prévia](desempenho.md) para comparar as três notas de teste.

Acima de 4.000 blocos, a página mantém uma janela de elementos próximos e estima as alturas dos demais. A sincronização filtra pontos fora de ordem, interpola entre âncoras e aproxima os extremos. Uma imagem incorporada fica fora da estimativa por comprimento de texto. Quando a altura muda, a página tenta manter o mesmo bloco no topo, com o mesmo deslocamento. Um gesto na prévia invalida comandos de rolagem calculados antes dele.

A prévia acompanha imagens locais de notas salvas, inclusive em trechos incluídos. Experimente escrever `![Mapa](imagens/mapa.png)` e substituir o PNG mantendo o caminho. Se apagar o arquivo, a prévia mostra o texto alternativo até a imagem voltar. A lista de dependências monitoradas comporta até 256 caminhos, com prioridade para as inclusões.

As fórmulas usam KaTeX local. O realce de código usa gramáticas Tree-sitter instaladas no sistema ou no diretório local de parsers do Neovim. Sem gramática compatível, o código permanece legível como texto. A prévia bloqueia HTML ativo, navegação por links e imagens de rede. Prefira PNG, JPEG, WebP ou GIF locais. A referência a SVG pode permanecer no Markdown sem renderização na página.

## Fase 4 · Blocos de conteúdo

Salve a nota e coloque uma referência por linha, fora de trechos de código.

```markdown
/capitulos/introducao.md

/imagens/mapa.png

/dados/leituras.csv
```

A barra inicial indica a pasta da nota. As inclusões aninhadas partem da pasta do arquivo incluído e ficam dentro da árvore da nota principal. A expansão conserva o texto original no editor. A prévia, a cópia e a exportação incorporam o conteúdo disponível. Confira quais arquivos locais uma nota de terceiros inclui antes de compartilhar o resultado.

O leitor limita a profundidade a 16, o número de referências a 256, cada texto a 2 MiB e a leitura de textos incluídos a 8 MiB no total. As imagens na prévia têm limite de 6 MiB por arquivo e 16 MiB somados. Ciclos, referências inválidas e arquivos inacessíveis produzem avisos locais. A resolução por nome em outras pastas da biblioteca ainda fica fora desta etapa.

## Fase 5 · Biblioteca e sumário

Abra **Ctrl+E** e use **+** para escolher uma pasta. O índice SQLite com FTS5 fica em `~/.local/share/Omacom/omawrite-pp/index.db` na configuração padrão. Ele contém texto das notas selecionadas. Inclua apenas pastas que deseja indexar.

| Consulta | O que procurar |
|---|---|
| `name:Rsm` | Aproximação de um nome como Resumo |
| `text:"inverno frio"` | Expressão no conteúdo |
| `text:inverno NOT verao` | Um termo sem o outro |
| `text:NEAR(inverno frio, 2)` | Palavras próximas |

**Ctrl+Shift+O** abre a busca rápida da biblioteca. Para navegar pelos títulos da nota atual, mesmo antes de salvá-la, pressione **Ctrl+E** e selecione **Sumário**. Clique no título ou filtre a lista e pressione Enter. Alt+↑ e Alt+↓ movem a seção. Desfaça com Ctrl+Z.

Ao escolher um título, o editor posiciona o texto perto do topo ou no centro, se o modo máquina de escrever estiver ligado. A animação percorre no máximo uma tela. Use a roda ou o touchpad para assumir a rolagem. Para ir direto ao destino, desligue **Animações da interface** em **Modos**.

No editor, pressione **Ctrl+Espaço** para sugerir destinos de links, wikilinks e etiquetas. A atualização do índice ocorre em segundo plano. O desempenho em bibliotecas muito grandes ainda precisa de medição.

## Fase 6 · Comandos, trechos e corretor

Abra **Ctrl+Shift+P** para buscar comandos. Escolha o idioma da ortografia e ative o corretor. Com o cursor em uma palavra assinalada, abra a paleta novamente para consultar sugestões ou ignorar a palavra. O Hunspell usa pares `.aff` e `.dic` instalados, inclusive em `~/.local/share/hunspell`. A distribuição do aplicativo não inclui os dicionários.

No diretório padrão `~/.config/Omacom/omawrite-pp/`, salve um arquivo `shortcuts.json` para associar atalhos extras. Os atalhos aceitos usam Ctrl+Alt e uma letra de A a Z. E é reservado para a exportação. Combinações inválidas ou repetidas são ignoradas. Ainda falta diagnóstico visual de conflitos.

```json
{"style":"Ctrl+Alt+Y","syntax":"Ctrl+Alt+G"}
```

Os trechos pessoais continuam em `snippets.json`. Consulte o [exemplo de campos navegáveis](../README.md#edição-markdown).

## Revisão e autoria

Na fase 7, **Ctrl+Shift+L** reúne os [cinco modos de escrita](modos.md). As cores gramaticais e os avisos de estilo usam vocabulário, sufixos e expressões em português e inglês. Podem perder casos ou produzir falsos positivos. O arquivo `review.json` ao lado de `shortcuts.json` permite incluir termos, ignorar sugestões e classificar palavras. Ambos são recarregados ao salvar.

```json
{
  "style": ["em última análise", "vale ressaltar"],
  "ignore": ["Omarchy"],
  "classes": {"caderno":"noun", "revisar":"verb"}
}
```

As classes aceitas são `noun`, `verb`, `adjective`, `adverb` e `conjunction`. Para registrar autoria, selecione texto e use a paleta para marcar como humano, IA ou referência. Também há comandos de colagem com origem explícita. **Ctrl+Shift+A** mostra ou oculta as marcas. A origem é declarada pelo usuário. Os metadados ficam na pasta local de dados, separados do Markdown, e só são recuperados se o conteúdo conferir. Editar externamente ou mover a nota pode impedir a recuperação. Ainda falta um histórico entre versões.

![Modos de escrita](modos.png)

## Fase 8 · Exportação

Abra **Ctrl+Alt+E**. Confira o PDF paginado, ajuste o zoom e volte com Esc. O PDF usa papel A4 com margens de 20 mm. A janela usa uma cópia temporária do texto no momento do pedido. Depois de editar, abra-a de novo para atualizar.

Também é possível gerar DOCX, ODT, HTML e Markdown expandido, copiar com formatação e inserir texto de DOCX. A inserção perde estilos avançados. A página WebEngine, o PDF e os documentos de escritório usam mecanismos diferentes. Equações podem sair como texto, e fontes, tabelas e quebras podem variar. Ainda faltam cabeçalhos configuráveis, equações nativas do Word e validação visual entre formatos.

## Verificação

Execute `./bin/test -V` para compilar e testar sequencialmente. As suítes anteriores cobrem edição, gravação, integração com o desktop e rolagem. As novas suítes permitem repetir as verificações principais.

| Suíte | Cobertura |
|---|---|
| preview_tests | Filtrar fontes, renderizar matemática, preservar um título após edição, recuperar revisões, limitar os elementos de uma nota com 5.001 blocos, rolar nos dois sentidos, abrir e fechar a prova de PDF |
| content_tests | Inclusões recursivas, ciclos, escapes de diretório, CSV, imagens, área de transferência, exportações e leitura de DOCX |
| library_tests | Títulos em memória, reordenação, homônimos, buscas por escopo, alterações em disco e painel da biblioteca |
| review_tests | Classes, estilo, regras pessoais, corretor local, atalhos, marcação, desfazer, colagem e validação de autoria |

A conferência visual no modo offscreen ajuda a encontrar cortes de texto e controles sobrepostos. A sensação da rolagem no touchpad e o comportamento do portal de arquivos em uma sessão Wayland ainda exigem uso interativo.
