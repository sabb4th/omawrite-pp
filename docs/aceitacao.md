# Comportamento esperado

O ponto de partida é o commit `f4e8f013ce8146ef0688573aef0f6ea3f272ad9b` de omacom/omawrite. Os testes usam textos sintéticos, a janela QML e arquivos temporários. O aplicativo não depende de um AppImage, de relatórios de pesquisa ou de arquivos descompilados.

## Fase 0 · Base

- Compilar em um diretório vazio de build. Executar os testes originais antes das mudanças. O teste do seletor precisa de um barramento privado e só é ignorado quando falta o executável `dbus-daemon`.
- Abrir e salvar um arquivo com acentos, emoji e espaços inseparáveis. Conferir os bytes, desfazer alterações e verificar o aviso de modificação externa.
- Instalar em um prefixo temporário e conferir os nomes do executável, do ícone e do arquivo desktop. A configuração e a recuperação de rascunhos da instalação anterior devem permanecer separadas.
- Usar apenas uma tarefa de compilação e uma de teste por vez.

## Fase 1 · Escrita

| Entrada | Resultado verificável |
|---|---|
| Título, lista, tarefa, citação e parágrafo comum | O texto de todos começa na mesma coordenada horizontal com espaço suficiente. Clicar antes do primeiro marcador posiciona o cursor ali. |
| Bloco de código cercado, regra horizontal e lista indentada | O recuo e a sintaxe literal continuam visíveis. |
| Trocar o perfil, o zoom e a largura da janela | A coluna se ajusta e o texto salvo permanece idêntico. A primeira ação Desfazer continua disponível para o conteúdo. |
| Ajustar a entrelinha de 140% para 170%, digitar e mudar para 120% | O primeiro ajuste é imediato. O segundo vale a partir da próxima abertura. Desfazer e refazer continuam operando na edição de texto. |
| Ctrl+Shift+D sobre duas frases no mesmo parágrafo | Um toque destaca a frase, outro destaca o parágrafo e o terceiro restaura a página. Uma seleção ou busca suspende o esmaecimento. |
| Ctrl+Shift+T no começo, no meio e no final de uma nota | A linha ativa permanece a até um pixel do centro vertical depois de digitar, redimensionar e entrar em tela cheia. |
| Digitar e aguardar o salvamento automático | As duas barras somem sem deslocar a página. O mouse, Alt e F10 as revelam. Uma falha de gravação fica visível. |
| Troca de tema, texto com acentos combinados e emoji | A janela segue as cores atuais. Um grafema conta como um caractere. |

O teste `writing_tests` abre os recursos compilados no aplicativo. A suíte `omawrite_tests` exercita a base de edição e lê os componentes QML no diretório de fontes. A validação visual precisa incluir tema claro, escuro, painel tipográfico e janela estreita.

## Fase 2 · Testes de regressão

O teste de título envia as teclas diretamente para a janela do Qt. A primeira medição ocorre antes de processar a fila de eventos, para que uma correção tardia de layout não esconda deslocamentos.

| Entrada | Resultado verificável |
|---|---|
| Digitar `# ` e 17 caracteres | A origem do título permanece na coluna. O cursor coincide com a posição de cada tecla e a opacidade das barras permanece em zero. |
| Selecionar de trás para frente a parte depois de 🙂 em `🙂 café ☕ `, aplicar negrito e desfazer | Os espaços ficam fora dos delimitadores. Texto, direção e limites UTF-16 da seleção voltam em um passo. |
| Digitar `(` e apagar, depois colar `()` e apagar o primeiro caractere | O par automático desaparece. O par colado mantém o caractere de fechamento. |
| Compor `ã` em uma tabela | O texto não muda durante a pré-edição. O caractere aparece após a confirmação. Tab avança e Enter abre a próxima linha. |
| Reordenar uma tabela com barras escapadas e código | As barras de conteúdo permanecem dentro da célula e a linha de alinhamento fica junto ao cabeçalho. |
| Editar enquanto a análise de uma versão anterior ainda está na fila | Só a revisão mais recente publica blocos, marcações e contagens. |
| Editar continuamente e iniciar composição antes do prazo de salvamento | A tentativa é adiada até a composição terminar. Cancelar o agendamento cancela também a nova tentativa. |

A suíte de integração testa o prazo real de cinco segundos. Os testes unitários do controlador usam intervalos menores para cobrir o teto de edição contínua e a repetição durante a composição.

## Cenários de integração das fases 3 a 8

Use esta tabela para revisão manual. Consulte a [cobertura automatizada e as limitações](fase-3.md) para distinguir os casos exercitados das metas de paridade.

| Fase | Entrada e saída desejada |
|---|---|
| 3 · Prévia | Rolar uma nota com 5.000 blocos e imagens. A prévia acompanha a mesma seção até o fim, sem retroceder. |
| 4 · Inclusões | Incluir B em A e A em B. Mostrar o ciclo localmente e preservar o restante da página. |
| 5 · Biblioteca | Criar duas notas homônimas em pastas diferentes. A busca distingue os caminhos e o vínculo reabre a nota certa. |
| 6 · Comandos | Alterar um atalho e acionar o comando sem reiniciar. Um conflito deve ser sinalizado. |
| 7 · Revisão | Alternar uma regra de estilo própria. As marcações mudam sem reescrever o documento. |
| 8 · Exportação | Gerar HTML, PDF e DOCX de uma nota com tabela, imagem e fórmula. Conferir leitura, ordem e conteúdo. |
