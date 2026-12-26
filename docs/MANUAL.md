# Manual do scrcpy Matrix - Celular

**Conexão USB e Wi-Fi • Editor de fluxos • Banco de dados • Agenda • Recuperação**

Edição de referência: **conexão validada em 26/12/2026**, cliente Windows x64 baseado no scrcpy 1.24. Projeto independente, gratuito, não oficial. Não é uma versão atual do scrcpy original.

> Use exclusivamente em aparelhos próprios ou em ambientes administrados com autorização expressa. Este manual usa exemplos educacionais sem dados pessoais. O espelhamento e o editor podem enviar toques, teclas e texto reais ao aparelho: pratique fora de aplicativos sensíveis, em uma tela de teste.

## 1. Preparar a execução

O pacote privado tem um cliente, bibliotecas necessárias e o servidor Android correspondente. Não extraia apenas o executável. Extraia o ZIP completo em uma pasta nova e preserve a versão anterior.

| Arquivo | Função |
|---|---|
| `scrcpy.exe` | Entrada direta do programa, espelhamento e editor Matrix. |
| `ABRIR-MATRIX.cmd` | Menu alternativo: conexão, configuração de Wi-Fi, tutorial, dependências e testes. |
| `adb.exe` e DLLs | Comunicação autorizada com Android e exibição de vídeo. |
| `scrcpy-server` | Componente Android da mesma versão do cliente; não troque pelo servidor de outra versão. |
| `socrates_fluxos.py` | Auxiliar opcional para cópias locais de fluxos; Python 3. |
| `TESTE-OFFLINE.cmd` | Autotestes locais; para ao encontrar falha. |

Pré-requisitos: Windows x64, um aparelho Android compatível com a base 1.24, cabo USB de dados e drivers adequados. Para OCR, Tesseract instalado com idiomas português e inglês. Não é necessário root. A conexão foi testada pelo usuário em Galaxy M52; outros modelos e versões do Android precisam de teste individual.

**Identificação da versão:** a conexão validada tem SHA-256 do cliente iniciando por `683a5fdc920c80ae`. Confira o manifesto SHA256SUMS.txt da sua cópia. Não baixe executáveis de origem desconhecida.

## 2. Primeira conexão: USB

1. No Android, abra **Configurações > Sobre o telefone**. Em muitos aparelhos Samsung, entre em **Informações do software**.
2. Toque sete vezes no número da compilação (o caminho pode variar por fabricante). Confirme o desbloqueio no próprio aparelho, se solicitado.
3. Abra **Opções do desenvolvedor > Depuração USB** e ligue a opção.
4. Conecte somente o celular que deseja operar usando um cabo de dados. Desbloqueie a tela.
5. Quando o Android perguntar se permite depuração USB, confirme somente se reconhecer e confiar no computador. A caixa **Sempre permitir deste computador** é opcional. Ela memoriza a confiança; não habilita Wi-Fi.
6. Clique diretamente no ícone **scrcpy.exe**. O programa procura um único celular USB autorizado e confere sua identidade. Ele não seleciona um modelo fixo.
7. Ao aparecer a mensagem de conexão confirmada, escolha como deseja continuar.

```text
+--------------------------------------------------+
|                  SCRCPY MATRIX                   |
| [OK] Conectado via cabo USB                       |
|      Autorização do Android confirmada.           |
|                                                  |
| [S] Configurar Wi-Fi (consultar IP)                |
| [N] Iniciar somente via cabo USB                  |
+--------------------------------------------------+
```

*Esquema do aviso, não uma captura da interface.*

Escolha **N** para espelhar por cabo. O programa não consulta o IP Wi-Fi nem ativa a depuração TCP nessa escolha. Se houver mais de um dispositivo USB ou se a autorização for recusada, não haverá seleção automática de outro aparelho.

## 3. Configurar Wi-Fi e reconectar

Conecte notebook e celular à mesma rede privada e confiável. Não use Wi-Fi público, hotspot de desconhecidos ou porta exposta à Internet. A depuração ADB TCP legada não oferece criptografia do tráfego.

1. Com o cabo conectado e autorizado, escolha **S** na pergunta de coleta. O programa consulta o IP WLAN privado do celular e verifica a identidade.
2. Confira o endereço exibido. Ele deve pertencer à rede privada que você conhece.
3. O segundo menu pergunta se deseja **Confirmar Wi-Fi e guardar neste PC**. Confirme S somente se quiser habilitar o modo legado ADB TCP/5555 e salvar o perfil local. N mantém o cabo, sem ativar TCP.
4. Após estabelecer a conexão, a identidade do aparelho é revalidada. Só então a janela de espelhamento é aberta.
5. Para testar a desconexão do cabo, verifique o painel de status e retire o cabo depois que o Wi-Fi estiver confirmado.

**Reconexão:** clicando no ícone, o USB tem prioridade. Sem USB, o programa usa somente o perfil Wi-Fi salvo com identidade confirmada. Para escolher Wi-Fi mesmo com cabo, use o menu alternativo `ABRIR-MATRIX.cmd`, opção 2. A opção 3 reconfigura Wi-Fi por cabo; a opção 7 desativa Wi-Fi ADB e pede confirmação. Um celular novo por USB pode ser utilizado sem substituir o perfil salvo, a menos que você autorize a reconfiguração.

O perfil guarda IP e serial somente em `%LOCALAPPDATA%\ScrcpyMatrix\celular-wifi-v1.local`. Não compartilhe esse arquivo. Se o IP mudar, refaça a configuração por USB. Desative a depuração Wi-Fi ao terminar; desligar o espelhamento não equivale a desativar o serviço TCP.

## 4. Conhecer a janela e o editor

A janela é maximizada. Na lateral direita ficam os botões **Voltar**, **Recentes** e **Fluxo**. Clique em Fluxo ou pressione **F8** para abrir o editor à esquerda. **Alt esquerdo + F** alterna tela cheia. Fechar o painel não é o mesmo que fechar todo o scrcpy.

```text
+---------------------------+--------------------+------+
| EDITOR DE FLUXOS           |   VÍDEO DO CELULAR  |Voltar|
| Executar Gravar Parar      |                    |Recen.|
| Agenda Sócrates            |                    |Fluxo |
| Mouse Texto Esperar        |                    |      |
| Imagem/OCR Celular         |                    |      |
| Novo Abrir Salvar          |                    |      |
| #  Ação    Valor    Nome   |                    |      |
| 1  Delay   1000 ms  Espera|                    |      |
| 2  Clique  X,Y      Ponto |                    |      |
| Editar Subir Descer Excluir|                    |      |
+---------------------------+--------------------+------+
```

*Esquema do painel; a largura e os controles podem variar conforme a janela.*

- **Reproduzir e gravar:** Executar inicia ações; Gravar registra posições e intervalos; Parar encerra; Agenda programa arquivos; Sócrates integra cópias locais.
- **Adicionar uma ação:** Mouse, Texto/tecla, Esperar, Imagem/OCR e Celular.
- **Documentos:** Novo, Abrir, Salvar, Salvar como, Adicionar bloco, Adicionar fluxo e Banco de dados.
- **Lista:** # identifica a ordem; Ação indica o tipo; Valor resume a configuração; Nome ajuda a localizar destinos.
- **Edição:** Editar, Subir, Descer, Excluir e Reordenar por arraste.

Ao adicionar **Celular > Voltar** ou Recentes no editor, você insere uma ação na lista: nenhum comando é enviado naquele momento. Os botões diretos da lateral, por outro lado, operam o Android imediatamente.

## 5. Criar e testar o primeiro fluxo

Objetivo educacional: inserir um texto fictício em um campo de teste. Use um aplicativo de notas com uma nota vazia e sem dados pessoais. Não use banco, conta de e-mail, compras ou conversas reais.

1. Abra o editor F8. Clique em **Novo > Novo fluxo**.
2. Escolha **Mouse > Clique fixo**. Dê o nome `campo_teste`. Clique em Capturar ponto e posicione o mouse sobre a área vazia do editor de notas espelhado. Pressione Espaço para marcar; confirme as coordenadas em verde. Clique **OK**.
3. Selecione a ação. Abra **Esperar > Inserir delay**. Nome `aguardar_campo`; quantidade 1, unidade Segundos. Confirme OK.
4. Adicione **Texto/tecla > Colar texto**. Nome `texto_ficticio`; escreva `Teste Matrix 001`. OK.
5. Clique **Salvar como**, escolha uma pasta própria de estudo e nomeie `01_texto_teste.j5fluxo`.
6. Verifique visualmente que as três ações estão na ordem correta e que o campo está na mesma posição.
7. Clique Executar > Executar desde o início. A execução começa imediatamente. Observe a linha azul e, quando precisar, use Parar.
8. Confira se foi inserido apenas o texto fictício. Se um ponto estiver incorreto, pare, edite e reteste.

| Ordem | Tipo de ação | Objetivo |
|---|---|---|
| 01 | Clique fixo | Focar o campo de teste. |
| 02 | Delay 1 s | Dar tempo para a tela responder. |
| 03 | Colar texto | Inserir a frase fictícia no campo ativo. |

**OK** confirma a configuração; não significa que a ação foi executada com sucesso. A captura de ponto não envia toque, mas a execução do fluxo envia. Não existe botão geral Simular.

## 6. Ações Mouse, texto e celular

| Menu Mouse | Como usar |
|---|---|
| Clique fixo | Nomeie a ação, capture um ponto no vídeo e confirme. Prefira coordenada exata. |
| Clique relativo à posição do mouse | Escolha origem: posição do mouse, posição pelo nome ou última imagem. Digite deslocamentos X/Y, ou marque Ignorar coordenadas. |
| Mover mouse para localização | Capture o ponto e confirme; move o ponteiro do fluxo, sem tocar. |
| Mover mouse de A para B | Capturar local A/B move sem toque. Pressionar A/B marca o arrasto real durante a execução. Ambos os pontos devem usar o mesmo modo. Configure duração. |
| Rolar para cima ou para baixo | Capture a localização de rolagem; escolha direção e quantidade de passos. |

As coordenadas são em pixels do vídeo do celular, não da área de trabalho. X positivo vai para a direita; Y positivo vai para baixo. Com deslocamento X=0, Y=-20, o ponto está vinte pixels acima da origem. Sem uma posição válida, a ação relativa para sem tocar. Para cancelar uma captura use Esc.

| Menu Texto/tecla | Como usar |
|---|---|
| Pressionar tecla | Capture uma tecla. |
| Combinar teclas | Capture a combinação desejada, até oito teclas. |
| Inserir texto | Digita gradualmente, com intervalo por letra (ms); nem todo caractere é aceito pelo Android. |
| Colar texto | Usa a área de transferência do Android, inclusive para conteúdo Unicode. Campo de destino deve estar ativo. |

O menu **Celular** inclui Voltar e Recentes. São comandos reais quando o fluxo executa. Não grave senhas, tokens, códigos de recuperação ou dados pessoais em texto; os arquivos de fluxo não são cofres criptografados.

## 7. Buscar imagem: reconhecer antes de tocar

A busca usa o quadro espelhado atual, não uma imagem da área de trabalho.

1. Posicione o celular na tela de teste com o elemento que deseja reconhecer.
2. Abra **Imagem/OCR > Buscar imagem**, nomeie a ação (ex.: `icone_teste`).
3. Pressione **Recortar IMG 1** e arraste sobre a imagem no vídeo. Se desejar, configure IMG 2 e IMG 3 como alternativas.
4. Use **Definir área no celular** e selecione uma região pequena em que o elemento pode aparecer. Use Tela toda apenas se for realmente necessário.
5. Ajuste a tolerância. Comece com a tolerância inicial 5 e aumente apenas se o recorte precisar de variação. Teste em telas sem o elemento para evitar falsos positivos.
6. Use **Testar 1**, 2 ou 3 para medir cada referência. O teste não toca no aparelho. A indicação de área aparece após definir e testar uma área.
7. Configure Espera máxima em ms, Ação ao encontrar (Nenhuma ação, Clicar ou Mover mouse), alinhamento e Antes de clicar (ms) se necessário.
8. Escolha Se encontrar e Se não encontrar. Prefira Parar fluxo diante de uma condição esperada que não aparece.
9. Confirme OK e salve o documento.

Quando várias referências aparecem no mesmo quadro, IMG 1 tem prioridade sobre IMG 2, depois IMG 3. Só a primeira correspondência dispara a ação. Ao não encontrar a referência, aplica-se o limite de espera e o destino configurado. Observações permitem documentar por que o recorte existe; não alteram a execução.

Para verificar uma referência sem interagir com a tela, use Ação ao encontrar > Nenhuma ação e Testar. Esc ou o botão Área esconde o contorno. Se um recorte ficar inadequado, clique em sua miniatura e Remover imagem.

## 8. OCR e cliques por referência

OCR significa reconhecimento óptico de caracteres. O programa usa Tesseract local com português e inglês; não precisa enviar a imagem a um serviço de OCR online.

1. Em uma tela fictícia que exiba, por exemplo, `Pronto`, abra **Imagem/OCR > Reconhecer texto (OCR)**.
2. Digite o texto esperado no campo Texto (ex.: Pronto) e defina uma área pequena.
3. Configure Espera máxima. Use **Testar** para ver Encontrado ou Não encontrado, sem toque.
4. Escolha Ação ao encontrar: Nenhuma ação, Clicar no texto ou Mover mouse.
5. Ao configurar Clicar no texto, o programa só toca quando encontra uma ocorrência completa e única. Se houver ambiguidade, não toque; revise a área.
6. Configure Se encontrar e Se não encontrar e confirme.

**Mover mouse + clique relativo:** encontre o texto com Mover mouse e adicione abaixo Mouse > Clique relativo à posição do mouse; escolha a posição do mouse e configure o deslocamento. Ex.: X=0, Y=-20. Teste com referências fictícias. Se não existir posição válida, a ação para.

**Diagnóstico:** se OCR não encontrar letras, revise o contraste, a resolução, os idiomas e a área. Se Tesseract estiver ausente, use Dependências no menu alternativo, que oferece instalação apenas após sua confirmação. Não desative antivírus ou proteções.

## 9. Condições, espera, saltos e loops

| Comando | Efeito |
|---|---|
| Esperar > Inserir delay | Pausa fixa na unidade escolhida: ms, segundos ou minutos. |
| Se encontrar | Próxima etapa, parar, ou saltar para uma ação/bloco nomeado. |
| Se não encontrar | Define o comportamento ao esgotar a espera de imagem/OCR; por padrão para de forma segura. |
| Esperar > Vá para | Salta para uma ação pelo nome ou outro fluxo salvo, sem executar etapas intermediárias. |
| Esperar > Inserir loop | Repete um intervalo nomeado, entre as etapas de início e fim. |

O destino é uma caixa editável: escolha na lista, cole o nome exato ou digite o número da linha. Dê nomes únicos às ações; o programa recusa destinos ambíguos. Um salto pode entrar no início de um bloco; use o próprio bloco selecionado na lista, não um número de ação por engano.

Loop: crie primeiro as ações do trecho. Escolha Inserir loop, informe um nome, total de repetições (1–999, incluindo a primeira), começar e terminar na etapa. Quando acabar, selecione Parar fluxo, Ir para a próxima ação ou Ir para outro fluxo salvo. A interface marca início e fim do loop. Dê dois cliques em um marcador para editar a configuração.

```text
Início
  1. Delay
  2. Buscar imagem (sem toque)
     - encontrou: seguir
     - não encontrou: parar
  repetir trecho até o total definido
Fim: parar
```

*Este exemplo é uma estrutura didática, não um arquivo executável.*

Não monte ciclos de salto sem saída. O editor rejeita movimentos que invalidem a faixa de um loop e interrompe ciclos só de saltos incondicionais. Teste sempre com poucas repetições.

## 10. Editar, copiar, gravar e salvar

Selecione a linha da ação e clique Editar, ou dê dois cliques para entrar na configuração. OK confirma; Cancelar descarta. Novas ações entram abaixo da seleção ou no final se não houver seleção. Use Subir, Descer, ou marque Reordenar por arraste para mudar a ordem.

| Atalho | Função com foco na lista |
|---|---|
| Ctrl+S | Salvar; na primeira vez, escolher arquivo. |
| Ctrl+C / Ctrl+V | Copiar e colar ações ou blocos selecionados. |
| Shift+clique | Selecionar intervalo. |
| Ctrl+clique | Selecionar ou desmarcar linhas individuais. |
| Delete | Excluir seleção; em caixas de texto apaga texto. |
| Ctrl+Z | Desfazer última edição no documento atual. |
| Enter | Confirmar a ação; permanece disponível para gravar tecla e escrever Observações. |

Selecione a linha de um bloco para copiar todas as ações, inclusive recolhidas. A cópia inclui detalhes e recortes. Verifique destinos de saltos e loops; copie o intervalo inteiro. Em documentos de resoluções diferentes, revise os pontos. Não se desfaça de originais ao testar uma versão nova.

**Gravar:** registra posições e intervalos para ajudar a construir o fluxo; não inventa a lógica. Não grave em telas sensíveis. Ao terminar, use Parar e revise cada ação criada.

**Salvar** atualiza o arquivo aberto; **Salvar como** exige um novo nome e preserva o original. O caminho sugerido na primeira gravação é a pasta Fluxos ao lado do executável. Escolha uma pasta própria e mantenha cópias datadas. Ctrl+Z não desfaz ações que já tocaram no Android. Não há importação de macros .mrf.

## 11. Blocos e coleções

- **Novo > Novo fluxo:** documento simples salvo como `.j5fluxo`.
- **Novo > Novo bloco de fluxos:** coleção que agrupa múltiplos fluxos; salve como `.j5bloco`.
- Abra com **Abrir > Abrir fluxo** ou Abrir bloco de fluxos.
- Em uma coleção, use Adicionar fluxo para copiar um fluxo salvo, sem alterar o original. Escolha inserir dentro ou depois de um bloco.
- Use Adicionar bloco > Importar bloco salvo para acrescentar uma coleção. Ctrl+Z desfaz a importação.
- Use Criar bloco de ligação para incluir uma etapa de transição explícita entre dois blocos. O editor não inventa a transição de tela.
- Dê dois cliques no cabeçalho para recolher/expandir. O menu de contexto oferece renomear, copiar e Salvar bloco como fluxo.
- Em bloco recolhido, colar uma ação no cabeçalho insere depois do bloco; expandido, insere dentro.
- Para reordenar blocos, ative Reordenar por arraste e solte acima/abaixo do outro bloco do mesmo nível.

Todos os fluxos de uma coleção devem usar a mesma resolução. Cada bloco tem posições e destinos próprios. O documento executa os blocos em sequência, salvo condição que pare ou transfira a outro arquivo. A função Salvar bloco como fluxo recusa dependências externas que tornariam o resultado incompleto: preserve a coleção, ou exporte um bloco folha isolado. Não renomeie extensões manualmente.

## 12. Banco de dados e agenda

**Biblioteca de fluxos:**

1. Abra **Banco de dados > Escolher ou reconectar pasta**. Escolha uma pasta fora do programa; a subpasta de dados pode ainda ter o nome histórico Banco Scrcpy J5. Esse nome não limita o modelo.
2. Guarde o documento atual, importe um arquivo salvo ou guarde o comando selecionado. Cada item cria uma nova cópia datada.
3. Adicione ao documento corrente um fluxo, bloco ou comando do banco. O item original permanece intacto.
4. Copie a pasta inteira do banco para seu backup. Não mova ou edite separadamente os JSONs e imagens esperando que o binário do fluxo seja atualizado.

A biblioteca contém pastas Fluxos, Blocos, Comandos, Imagens e lógica dos fluxos. Os recortes podem ficar em BMP e a representação lógica em JSON. Arquivos que apontam para outro fluxo conservam dependências externas; confira os caminhos.

**Agenda:** abra Agenda, escolha hora HH:MM e, opcionalmente, data (DD/MM/AAAA). Adicione um arquivo `.j5fluxo` ou `.j5bloco`, confira a lista e clique Armar. Um item roda por vez. Só horário significa a próxima ocorrência do horário; não há repetição automática. Mantenha notebook acordado, painel aberto e telefone conectado. Para interromper, use Parar no painel ou Pausar/desarmar na Agenda. Fechar apenas a janela da agenda não encerra a rodada. Uma falha desarma a agenda. Não agende fluxos não revisados.

## 13. Execução, teste e recuperação

**Antes de executar:**

- Confira aparelho, resolução, orientação e tela inicial conforme o fluxo.
- Revise nomes, pontos, recortes, condições e caminhos externos.
- Teste as buscas individualmente e salve uma cópia.
- Comece com um fluxo pequeno, sem outro automatizador aberto.
- Execute desde o início ou da etapa selecionada em diante; resultados das etapas anteriores não são reaproveitados.
- Acompanhe a linha azul (em execução), vermelha (falha) e roxa (seleção). Em caso de inesperado, clique Parar. Feche o espelhamento se precisar encerrar a sessão.

| Problema | O que verificar |
|---|---|
| Não encontra USB | Cabo de dados, porta USB, tela desbloqueada, depuração ativa, driver e autorização no próprio Android. |
| Unauthorized | Autorize este computador na tela do celular; nunca contorne a autorização. |
| Mais de um USB | Desconecte os demais aparelhos ou escolha a conexão explicitamente. |
| Wi-Fi não conecta | Mesma rede privada, IP atual, modo Wi-Fi previamente ativado e perfil/serial correspondente; reconfigure pelo USB. |
| Não encontra imagem/texto | Área, recorte, tolerância, janela/resolução, texto único e Tesseract. |
| Fluxo falhou no meio | Leia a linha vermelha, pare, confira a tela e revise uma cópia. |
| Arquivo antigo não abre | Preserve o arquivo, use a edição compatível e confira a resolução/dependências. |

**Autotestes:** em PowerShell dentro da pasta do programa (não enviam comandos ADB):

```powershell
.\scrcpy.exe --version
.\scrcpy.exe --testar-wifi
.\scrcpy.exe --testar-editor
.\scrcpy.exe --testar-ocr-local
.\scrcpy.exe --testar-botoes
```

Registro desta edição: USB e Wi-Fi aprovados no Galaxy M52. Os 123 testes fictícios passaram. Em Windows isolado, editor, Wi-Fi, OCR e botões passaram após corrigir um dado do autoteste do editor, sem alterar validações do programa. Teste real posterior do titular: busca de imagem para abrir Samsung Notes, salvar e reabrir um fluxo de uma ação. Veja o Exemplo 02 ilustrado; digitação e nova execução após reabrir não foram testadas.

## 14. Integração local e dados

A opção **Sócrates** do painel pode ativar a publicação de cópias locais para auxiliares. É opcional; o programa não abre chats, não usa uma fila de comandos remotos e não concede permissão de acesso ao assistente.

1. Escolha o agente local e Conectar (local), depois Enviar cópia do fluxo atual.
2. As cópias ficam dentro da pasta de integração, junto ao estado e eventos. Somente compartilhe a pasta se desejar que um assistente autorizado a leia.
3. Se receber uma correção, abra com **Abrir cópia corrigida** do agente correspondente e revise. A cópia não é executada automaticamente nem substitui o original.
4. Capturas temporárias de diagnóstico ficam desligadas por padrão. Se ativar, elas podem mostrar conteúdo do telefone; não use em aplicativos sensíveis.

O auxiliar Python 3 apenas trabalha com arquivos de cópia. Ele não chama ADB nem a rede. Não é necessário para espelhamento ou edição normal. Preserve o código-fonte e os arquivos pessoais separados. 

## 15. Como a adaptação foi construída e como contribuir

O programa deriva do **Genymobile/scrcpy v1.24**, licença Apache-2.0. O cliente usa ADB para comunicação, componentes FFmpeg para decodificação, SDL2 para a janela e libusb para funções USB. O servidor Android upstream permanece correspondente à versão 1.24.

| Parte da fonte | O que estudar |
|---|---|
| app/src/main.c | Entrada e seleção do dispositivo; execução por clique direto. |
| app/src/flow_wifi_setup.inc | Assistente, consentimento Wi-Fi, correspondência do serial, perfil local. |
| app/src/adb/adb.c | Enumeração e seleção dos transportes Android, incluindo estados não autorizados. |
| app/src/flow.c e flow_*.inc | Editor Win32, ações, condições, loops, arquivos, OCR e agenda. |
| app/src/screen.c e screen_matrix.inc | Janela, tema e botões. |
| tests/ | Testes de seleção/identidade/intercâmbio com dados fictícios. |

A fonte completa contém a base modificada. O patch inicial é `docs/fonte-matrix-v1.24.patch` e a revisão de conexão e apresentação é `docs/generic-android-20261226.patch`. O arquivo de compilação descreve a ferramenta MinGW/Meson/Ninja e as dependências históricas. Não aplique novamente os patches sobre a árvore já modificada.

Testes de estudo na árvore de fonte (Linux, Python 3 e compilador C), sem celular:

```bash
python tests/test_selector.py
python tests/test_wifi_setup.py
python tests/test_interchange.py
```

Exercícios: a) explique por que selecionar automaticamente Wi-Fi quando há USB não autorizado seria perigoso; b) altere apenas o texto de um aviso em uma cópia; c) compile e compare o resultado sem iniciar ADB; d) crie a nota fictícia da seção 5 e salve uma versão de revisão, anotando o que ocorreu.

## 16. Créditos, licença e uso responsável

Projeto independente e não afiliado à Genymobile ou aos mantenedores do scrcpy. Créditos ao projeto original Genymobile/scrcpy, a Romain Vimont e seus contribuidores, e aos projetos de dependências. Preservar avisos de copyright, licença Apache-2.0 e indicar alterações. Marcas e logotipos de terceiros não são transferidos por licença aberta; não se apresente como edição oficial.

O aplicativo é disponibilizado conforme as licenças aplicáveis, sem garantias expressas ou implícitas e dentro dos limites legais. Pode haver erros, incompatibilidades e perda de dados por execução de comandos incorretos. Aplique somente a dispositivos e operações autorizados, revise cada fluxo, mantenha backups e interrompa a execução diante de comportamento inesperado. Nenhuma cláusula elimina direitos obrigatórios do usuário ou responsabilidades que a lei não permite excluir.

A distribuição pública dos binários requer verificação específica das dependências incluídas: a compilação histórica FFmpeg possui licença GPLv3, SDL2 e libusb têm termos próprios e o pacote ADB está sujeito aos termos e licenças correspondentes. Não redistribua o ZIP privado automaticamente. O código-fonte, documentação, avisos e instruções de compilação podem ser preparados separadamente para revisão e publicação autorizada. Não inclua perfis Wi-Fi, seriais, fluxos pessoais, capturas ou senhas.

**Referências oficiais:**
- scrcpy v1.24: https://github.com/Genymobile/scrcpy/tree/v1.24
- Apache 2.0: https://www.apache.org/licenses/LICENSE-2.0
- FFmpeg: https://ffmpeg.org/legal.html
- Android Platform Tools: https://developer.android.com/tools/releases/platform-tools
- SDK Android: https://developer.android.com/studio/terms
- SDL: https://github.com/libsdl-org/SDL/tree/release-2.0.22
- libusb: https://github.com/libusb/libusb/tree/v1.0.26
- Tesseract: https://github.com/tesseract-ocr/tesseract

**Revisão:** 26/12/2026. Consulte os avisos de terceiros e a validação publicada antes de utilizar uma nova versão.
