# Referência dos botões e controles do Matrix Celular

A edição é baseada no scrcpy 1.24. Esta referência descreve a interface do editor, os menus de ações e os controles da busca de imagem. Alguns controles só ficam disponíveis conforme o tipo de fluxo, a ação selecionada ou a conexão. Para aprender praticando, consulte o [Exemplo 02 ilustrado](exemplos/02-abrir-notas-por-imagem.md).

## 1. Janela e controle de execução

| Botão | O que faz | Quando usar |
|---|---|---|
| Voltar (barra lateral) | Envia imediatamente o comando Voltar ao celular. | Para voltar da tela atual. |
| Recentes (barra lateral) | Abre a visão de aplicativos recentes no Android. | Para alternar aplicativos. |
| Fluxo (barra lateral) ou F8 | Abre ou fecha o painel do editor. | Para criar ou revisar ações. |
| Executar | Mostra os modos de execução. | Somente após conferir o celular e o fluxo. |
| Executar desde o início | Começa pela primeira ação. | Teste integral do documento. |
| Executar da etapa selecionada em diante | Começa na ação selecionada. | Teste de uma parte, desde que a tela e referências necessárias já estejam preparadas. |
| Gravar | Registra posições e intervalos para formar ações. | Para capturar uma sequência simples em tela de teste. Revise cada ação gravada. |
| Parar | Interrompe a execução ou a gravação. | Se ocorrer erro, tela inesperada ou fim da gravação. |
| Agenda | Abre a programação de fluxos salvos. | Para definir horário e, se desejar, data. Use Armar depois de conferir os itens; Pausar/desarmar interrompe a agenda. |
| Sócrates | Abre integrações locais de assistência. | Para enviar cópia do fluxo, não o original, e revisar a cópia corrigida. |
| Fechar painel | Oculta o editor, mantendo o espelhamento. | Para liberar a visualização do celular. |

O editor não deve ser confundido com os controles diretos do Android. Inserir uma ação Celular > Voltar apenas configura a lista; o botão direto da barra lateral atua imediatamente.

## 2. Criar, salvar, abrir e organizar documentos

| Botão ou item | Função |
|---|---|
| Novo > Novo fluxo | Cria documento simples de ações (.j5fluxo). |
| Novo > Novo bloco de fluxos | Cria coleção de blocos (.j5bloco). |
| Abrir > Abrir fluxo | Carrega um documento de fluxo salvo. |
| Abrir > Abrir bloco de fluxos | Carrega uma coleção salva. |
| Salvar | Atualiza o arquivo atual; se ainda não tiver nome, pede o arquivo. |
| Salvar como | Cria uma nova cópia com outro nome ou caminho. |
| Adicionar bloco > Inserir fluxo salvo | Incorpora ações de um fluxo salvo na coleção. |
| Adicionar bloco > Importar bloco salvo | Incorpora uma coleção mantendo o original. |
| Adicionar bloco > Criar bloco de ligação | Cria uma etapa agrupadora de transição entre blocos; o usuário define as ações. |
| Recolher / Expandir bloco | Oculta ou exibe as ações do bloco sem apagá-las. |
| Adicionar fluxo | Insere uma cópia de um fluxo salvo no documento atual, dentro ou depois do bloco quando aplicável. |
| Banco de dados | Acessa a biblioteca local de documentos, comandos e imagens. |
| Editar | Abre as configurações da ação selecionada. |
| Subir / Descer | Move a seleção uma posição, respeitando blocos e limites de loops. |
| Excluir | Remove a seleção da lista atual. Não é o mesmo que excluir o arquivo salvo no disco. |
| Reordenar por arraste | Permite arrastar ações ou blocos válidos para outra posição na lista. |
| OK | Confirma a configuração da ação. |
| Cancelar | Descarta a edição pendente sem executar uma ação nova. |

A coluna **#** é a ordem; **Ação** informa o tipo; **Valor** resume os parâmetros; **Nome** identifica a etapa em destinos, buscas e revisões. A faixa inferior mostra quantidade de ações e estado, como Fluxo salvo, Fluxo concluído e Fluxo aberto.

No menu contextual de blocos, **Renomear bloco** altera seu rótulo; **Salvar bloco como fluxo** exporta um bloco que pode ser isolado sem dependências inválidas. **Copiar** e **Colar** duplicam a seleção. Ctrl+Z desfaz edição do documento, mas não desfaz toques já realizados.

## 3. Menus de criação de ações

| Menu | Item | Descrição |
|---|---|---|
| Mouse | Clique fixo | Capta coordenada no vídeo e programa um toque. |
| Mouse | Clique relativo à posição do mouse | Usa uma posição previamente encontrada e deslocamento opcional em pixels. |
| Mouse | Mover mouse para localização | Guarda/move a referência de posição, sem tocar. |
| Mouse | Mover mouse de A para B | Configura movimento de dois pontos ou arrasto quando ambos são marcados com Pressionar. |
| Mouse | Rolar para cima ou para baixo | Define posição, direção e quantidade de passos. |
| Texto/tecla | Pressionar tecla | Configura uma tecla suportada pelo Android. |
| Texto/tecla | Combinar teclas | Configura até oito teclas em combinação. |
| Texto/tecla | Inserir texto | Digita com intervalo por letra; depende do suporte do teclado e caracteres. |
| Texto/tecla | Colar texto | Cola texto inteiro no campo ativo do celular, inclusive Unicode compatível. |
| Esperar | Inserir delay | Aguarda uma quantidade de milissegundos, segundos ou minutos. |
| Esperar | Inserir loop | Repete um intervalo de ações com número definido de passagens. |
| Esperar | Vá para | Salta para uma etapa nomeada ou transfere a um fluxo salvo. |
| Imagem/OCR | Buscar imagem | Procura um recorte no vídeo e pode clicar, mover a referência ou só reconhecer. |
| Imagem/OCR | Reconhecer texto (OCR) | Procura texto com Tesseract local; pode reconhecer, clicar no texto único ou mover a referência. |
| Celular | Voltar | Adiciona o comando de voltar como etapa. |
| Celular | Recentes | Adiciona o comando de aplicativos recentes como etapa. |

## 4. Todos os controles da busca por imagem

![Configuração da imagem com controles destacados](exemplos/imagens/notas/05-configurar.png)

| Controle | O que faz | Configuração usada no exemplo |
|---|---|---|
| Nome | Identifica a etapa. Use nomes distintos. | Abrir bloco de notas |
| Recortar IMG 1, 2 e 3 | Captura até três referências alternativas da tela espelhada. | Somente IMG 1 |
| Testar 1, 2 e 3 | Verifica a referência correspondente, sem tocar no Android. | Testar 1 |
| Encontrado / Não encontrado | Apresenta o resultado do teste, não é um botão. | Encontrado |
| Definir área no celular | Restringe a busca ao retângulo arrastado. | Região do ícone |
| Tela toda | Remove a restrição da área e permite buscar no quadro inteiro. | Não utilizado |
| ✓ Área | Indica área de busca definida; permite mostrar ou ocultar seu contorno. | Área definida |
| Espera máxima (ms) | Tempo máximo para procurar o elemento. 1000 ms equivalem a 1 segundo. | 10000 ms (10 s) |
| Tolerância | Margem de variação visual que a busca aceita. Aumentar excessivamente pode gerar falsos positivos. | 10 |
| Ação ao encontrar | Nenhuma ação (só verifica); Clicar; Mover mouse (registra referência sem toque). | Clicar |
| Centralizado / Canto sup. esquerdo | Define o ponto relativo ao recorte encontrado. | Centralizado |
| Se encontrar | Continua, para ou segue para o destino selecionado. | Próxima etapa |
| Se não encontrar | Decide o que fazer quando a busca atingir o limite sem sucesso. | Parar fluxo |
| Deslocamento do clique | Exato ou sorteio de pequena variação em pixels; prefira Exato ao aprender. | Exato |
| Imagem 1, 2 e 3 | Miniaturas dos recortes; permitem consultar e remover a imagem pelo menu contextual. | Imagem 1 preenchida |
| Antes de clicar (ms) | Espera adicional entre a correspondência e o toque escolhido. | 0 |
| Observações | Referência textual do autor, sem efeito na execução. | Em branco |
| OK / Cancelar | Confirma ou descarta a edição. | OK |

Se a imagem não estiver presente e o destino for Parar fluxo, o programa interrompe as etapas seguintes após a espera. Esse comportamento foi verificado pelo autoteste offline. A captura real do exemplo confirma apenas a correspondência positiva.

## 5. Controles adicionais por tipo de ação

| Controle | Uso |
|---|---|
| Capturar ponto / Capturar local A e B | Marca coordenadas do vídeo; Espaço conclui a captura. |
| Pressionar A / Pressionar B | Marca início e fim de arrasto; ambos precisam usar o modo Pressionar. |
| Posição do mouse / pelo nome / Última imagem | Seleciona a referência para um clique relativo; sem referência válida, a ação para. |
| Ignorar coordenadas | Usa a referência sem deslocamentos adicionais. |
| ΔX / ΔY | Ajusta o deslocamento: X direita/esquerda, Y baixo/cima. |
| Duração (ms) | Define o tempo de movimento ou arrasto. |
| Direção / Quantidade de passos | Configura a rolagem. |
| Capturar novamente | Captura de novo a tecla ou combinação escolhida. |
| Texto / Intervalo por letra (ms) | Define a frase e a velocidade de Inserir texto; Colar texto usa o campo ativo. |
| Quantidade / Unidade / setas ↑ ↓ | Ajusta o tempo do delay; selecione ms, segundos ou minutos. |
| Total de repetições / Começar / Terminar | Define o intervalo do loop e o total de passagens incluindo a primeira. |
| Quando acabar | Decide se o loop para, segue para a próxima ação ou abre outro fluxo. |
| Destino / Escolher outro fluxo | Define o alvo de Vá para ou do loop quando o fim aponta a outro arquivo. |
| Testar (OCR) / Texto / Área | Testa reconhecimento em uma região específica. Não executa toque. |
| Clicar no texto (OCR) | Em execução, toca uma ocorrência completa e única; confira se o texto é inequívoco. |

## 6. Banco, Agenda e integração local

| Menu | Controle | Função |
|---|---|---|
| Banco de dados | Escolher ou reconectar pasta | Seleciona o banco local. |
| Banco de dados | Abrir pasta do banco | Mostra a pasta de armazenamento. |
| Banco de dados | Guardar fluxo atual / bloco atual | Salva uma nova cópia do documento ativo no banco. |
| Banco de dados | Guardar fluxo / bloco de um arquivo | Importa uma cópia de um documento existente. |
| Banco de dados | Guardar comando selecionado | Conserva uma ação selecionada para reutilização. |
| Banco de dados | Adicionar fluxo / bloco / comando do banco | Acrescenta cópia ao documento atual sem alterar o item de origem. |
| Agenda | Adicionar arquivo, hora, data, Armar | Programa execução de um fluxo revisado, uma vez; só a hora indica a próxima ocorrência. |
| Agenda | Pausar/desarmar | Impede novas execuções da agenda. |
| Sócrates | Conectar (local) / Desconectar | Ativa ou desativa o canal local do agente selecionado. |
| Sócrates | Enviar cópia do fluxo atual | Prepara uma cópia para revisão, preservando o original. |
| Sócrates | Abrir cópia corrigida | Abre a revisão para conferência; não executa automaticamente. |
| Sócrates | Capturas de diagnóstico (temporárias) | Opção local de diagnóstico. Mantenha desligada quando houver conteúdo pessoal. |

Consulte o [manual completo](MANUAL.md) para conexões, atalhos, recuperação, compilação e licenças. Os recursos não praticados na migração ou no teste em aparelho real não devem ser considerados validados por este exemplo.
