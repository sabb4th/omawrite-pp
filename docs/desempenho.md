# Desempenho da escrita e da prévia

Em 31/12/2026, a espera para iniciar a análise foi a maior parte do tempo entre digitar e publicar uma revisão. Na nota longa, essa espera caiu de 118,49 para 67,42 ms na mediana. O trabalho de análise caiu de 7,06 para 0,39 ms. Os tempos de publicação terminam quando o modelo Qt disponibiliza a revisão. A pintura da página no WebEngine ainda precisa de medição.

## Comparação local

Cada célula contém a **mediana / percentil 95 em milissegundos** de 30 edições isoladas. A coluna de tecla mede até o retorno de QTest. O quadro é o primeiro sinal de troca de quadro do Qt observado após a entrada. A análise inclui contagem, classificação, expansão e geração de HTML. A publicação parte do instante da tecla e inclui a espera e a análise. Os intervalos se sobrepõem.

| Nota | Versão | Tecla | Quadro do Qt | Análise | Publicação |
|---|---|---:|---:|---:|---:|
| Curta | Antes | 0,63 / 1,09 | 6,13 / 6,34 | 0,037 / 0,064 | 125,03 / 125,47 |
| Curta | Depois | 0,66 / 0,96 | 6,21 / 6,56 | 0,035 / 0,063 | 63,96 / 66,46 |
| Longa | Antes | 7,05 / 8,01 | 7,05 / 8,01 | 7,06 / 7,93 | 126,07 / 138,69 |
| Longa | Depois | 6,48 / 7,65 | 6,53 / 7,69 | 0,39 / 0,51 | 68,03 / 72,41 |
| Mista | Antes | 2,46 / 2,73 | 6,41 / 6,91 | 4,87 / 5,36 | 125,01 / 126,04 |
| Mista | Depois | 2,30 / 2,65 | 6,20 / 6,48 | 0,31 / 0,34 | 67,41 / 71,46 |

A primeira abertura mede uma única ativação da prévia com o texto já no editor. Depois das 30 edições isoladas, o teste digita mais 30 letras com uma espera de 40 ms após cada uma. O número de publicações durante a sequência varia com o escalonamento. A contagem de revisões substituídas considera também a publicação final.

| Nota | Primeira abertura, antes → depois (ms) | Publicações durante a sequência | Revisões substituídas |
|---|---:|---:|---:|
| Curta, 5 parágrafos | 0,51 → 0,51 | 0 → 1 | 29 → 28 |
| Longa, 5.001 parágrafos | 16,36 → 13,34 | 0 → 5 | 29 → 24 |
| Mista, 300 seções com título, tabela, código C e parágrafo | 8,36 → 7,43 | 0 → 5 | 29 → 25 |

As [180 amostras individuais](desempenho.csv) registram o estado local imediatamente antes e depois da otimização, com o mesmo instrumento. Os valores do CSV estão arredondados a milésimos de milissegundo. A comparação usa uma execução por versão, Qt 6.12.1 em modo Release, Omarchy 4.6.3, um núcleo, prioridade baixa, janela de 1.080 × 720, plataforma offscreen e renderização por software. As edições ocorrem no parágrafo central. Alterar a estrutura de uma tabela ou de um bloco de código ainda requer análise completa. A nota mista não contém imagens nem arquivos incluídos.

Uma segunda execução da versão otimizada registrou medianas de publicação de 63,93 ms, 68,44 ms e 67,86 ms, respectivamente. Durante as sequências, houve 5, 4 e 5 publicações. Essa variação é um motivo para não tratar a frequência de atualização como garantia.

## Como repetir

Na raiz do projeto, escolha um núcleo disponível. Para gravar as amostras por revisão, use o segundo comando.

```sh
taskset -c 7 ./bin/bench
OMAWRITE_BENCH_TRACE=1 taskset -c 7 ./bin/bench 2>&1 | tee /tmp/omawrite-bench.log
```

O [programa de medição](../tests/writing_bench.cpp) usa o editor QML e o modelo de prévia reais, em um perfil temporário. O modo padrão mede também a preparação do pacote de alterações. Para incluir o navegador em uma sessão gráfica com WebEngine, execute o comando abaixo.

```sh
OMAWRITE_BENCH_WEB=1 OMAWRITE_BENCH_PLATFORM=wayland OMAWRITE_BENCH_TRACE=1 ./bin/bench
```

Nesse modo, `ack` mede da tecla até a resposta do navegador e `after_ack_frame` até um quadro Qt posterior à resposta. Ambos usam o relógio monotônico do Qt/C++. A duração `browser_apply` usa `performance.now()` dentro da página e cobre a aplicação síncrona, incluindo leituras de geometria. A pintura final e o carregamento posterior de fontes ou imagens podem ocorrer depois. O ambiente da comparação bloqueou a inicialização do Chromium.

## O que mudou

- A análise local da arquitetura do iA Writer, em `rea-output/deep-architecture.md`, seções 2.1 e 2.2 do espaço de trabalho, orientou a divisão entre edição UTF-16, processamento por revisão e atualização de blocos da página. O Omawrite++ continua independente dos arquivos do iA Writer.
- O [CodeMirror](https://github.com/codemirror/language/blob/main/src/language.ts#L386-L404) ajusta os fragmentos anteriores após edições. O [Lezer Markdown](https://github.com/lezer-parser/markdown/blob/main/src/markdown.ts#L685-L690) verifica o contexto antes de reutilizar blocos. Aqui a contagem considera as linhas atingidas. Para um parágrafo ou título simples e isolado, o programa confirma se o HTML antigo coincide com o bloco e só então renderiza o novo trecho e desloca as posições seguintes. Mudanças de contexto, referências no trecho e dependências externas mantêm a análise completa. A classificação ainda percorre as linhas para respeitar cercas de código.
- O [VS Code](https://github.com/microsoft/vscode/blob/main/extensions/markdown-language-features/src/preview/preview.ts#L250-L265) agrupa pedidos de atualização. Com a prévia aberta, o Omawrite++ aguarda 65 ms de pausa e tenta iniciar uma análise após 220 ms de digitação contínua. Há um único trabalho por vez e só a revisão atual pode ser publicada. O prazo limita o adiamento do pedido. O processamento e a entrega podem levar mais tempo. Com a prévia fechada, a espera continua em 120 ms.
- O [teste de geometria](../tests/preview_tests.cpp) executa o JavaScript da página com elementos simulados. Ao substituir um único bloco montado, as leituras de altura caíram de 5, 1.200 e 90 para uma nos três cenários, respectivamente. O último caso usa uma janela virtual. As alterações de altura deslocam as posições seguintes e preservam a âncora da rolagem. Redimensionar a janela, carregar imagens ou mudar a tipografia continua disparando medições mais amplas.

Os [testes de edição](../tests/editing_tests.cpp) comparam o resultado incremental com uma nova análise completa, inclusive em 300 edições geradas com semente fixa. Os [testes do editor](../tests/writing_tests.cpp) verificam o texto enviado ao processamento após digitar, colar, desfazer, refazer e aplicar negrito.
