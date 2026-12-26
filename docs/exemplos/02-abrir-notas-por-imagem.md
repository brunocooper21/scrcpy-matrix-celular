# Exemplo 02 — Abrir o bloco de notas por busca de imagem

Demonstração realizada pelo usuário em 26/12/2026, em celular próprio autorizado. Um único passo de busca de imagem localizou o ícone do Samsung Notes e abriu o aplicativo. O fluxo foi salvo como arquivo .j5fluxo, removido da lista do editor e reaberto pelo mesmo arquivo.

Cada retângulo vermelho indica um controle a selecionar ou um resultado a conferir. Os prints foram recortados para destacar somente o necessário e omitir a barra de tarefas, notificações e pastas pessoais. O ícone Samsung Notes é mostrado exclusivamente para explicar o teste de interoperabilidade; não é parte da marca ou distribuição do projeto.

**Antes de começar:** conecte um aparelho autorizado e deixe o ícone do bloco de notas visível. Abra o painel Fluxo. Faça os testes apenas em um ambiente de demonstração. Em outros aparelhos, recapture o ícone e a área: a aparência e a resolução podem variar.

## Procedimento ilustrado


### Selecionar a ação

**01.** Abra o menu Imagem/OCR.
![Abra o menu Imagem/OCR.](imagens/notas/01-menu.png)

**02.** Escolha Buscar imagem.
![Escolha Buscar imagem.](imagens/notas/02-buscar-imagem.png)


### Capturar a imagem

**03.** Clique em Recortar IMG 1.
![Clique em Recortar IMG 1.](imagens/notas/03-recortar.png)

**04.** Arraste sobre o ícone do aplicativo para capturar somente a imagem que identifica o Notes.
![Arraste sobre o ícone do aplicativo para capturar somente a imagem que identifica o Notes.](imagens/notas/04-icone.png)


### Configurar a busca e o clique

**05.** Nomeie Abrir bloco de notas; espera máxima 10000 ms, tolerância 10; Clicar e Centralizado; se encontrar, Próxima etapa; se não encontrar, Parar fluxo.
![Nomeie Abrir bloco de notas; espera máxima 10000 ms, tolerância 10; Clicar e Centralizado; se encontrar, Próxima etapa; se não encontrar, Parar fluxo.](imagens/notas/05-configurar.png)


### Limitar a área de procura

**06.** Clique em Definir área no celular para restringir a região de busca.
![Clique em Definir área no celular para restringir a região de busca.](imagens/notas/06-definir-area.png)

**07.** Arraste a região que contém o ícone. Esta é a área de busca, diferente do recorte do ícone.
![Arraste a região que contém o ícone. Esta é a área de busca, diferente do recorte do ícone.](imagens/notas/07-area.png)


### Testar e confirmar

**08.** Clique em Testar 1. O indicador Encontrado confirma a correspondência; Área indica a região definida. Não é ainda uma execução do fluxo.
![Clique em Testar 1. O indicador Encontrado confirma a correspondência; Área indica a região definida. Não é ainda uma execução do fluxo.](imagens/notas/08-testar.png)

**09.** Clique em OK para adicionar a ação ao fluxo.
![Clique em OK para adicionar a ação ao fluxo.](imagens/notas/09-confirmar.png)


### Salvar o fluxo

**10.** Confira a linha Buscar imagem e clique em Salvar como.
![Confira a linha Buscar imagem e clique em Salvar como.](imagens/notas/10-salvar-como.png)

**11.** Digite Abrir bloco de notas e clique em Salvar. O formato é .j5fluxo.
![Digite Abrir bloco de notas e clique em Salvar. O formato é .j5fluxo.](imagens/notas/11-salvar-arquivo.png)


### Executar e verificar

**12.** Abra Executar e selecione Executar desde o início, com o celular na tela inicial.
![Abra Executar e selecione Executar desde o início, com o celular na tela inicial.](imagens/notas/12-executar.png)

**13.** O aplicativo abriu na tela Todas as notas, sem anotações. Esta é a evidência do resultado; não é um botão a clicar.
![O aplicativo abriu na tela Todas as notas, sem anotações. Esta é a evidência do resultado; não é um botão a clicar.](imagens/notas/13-resultado.png)

**14.** O editor indicou Fluxo concluído.
![O editor indicou Fluxo concluído.](imagens/notas/14-concluido.png)


### Remover da lista e recuperar

**15.** Depois de salvar, remova a etapa da lista para testar a recuperação. Não apague o arquivo no disco.
![Depois de salvar, remova a etapa da lista para testar a recuperação. Não apague o arquivo no disco.](imagens/notas/15-limpar-editor.png)

**16.** Clique em Abrir e escolha Abrir fluxo.
![Clique em Abrir e escolha Abrir fluxo.](imagens/notas/16-abrir-fluxo.png)

**17.** Selecione Abrir bloco de notas.j5fluxo e clique em Abrir.
![Selecione Abrir bloco de notas.j5fluxo e clique em Abrir.](imagens/notas/17-selecionar-arquivo.png)

**18.** Confira o mesmo nome e a ação Buscar imagem restaurada.
![Confira o mesmo nome e a ação Buscar imagem restaurada.](imagens/notas/18-fluxo-reaberto.png)

**19.** O estado Fluxo aberto confirma a reabertura. A execução ocorreu antes da reabertura.
![O estado Fluxo aberto confirma a reabertura. A execução ocorreu antes da reabertura.](imagens/notas/19-aberto.png)

## Resultado e limites da validação

- [x] Recorte do ícone e definição da área de busca.
- [x] Teste local da imagem: Encontrado.
- [x] Execução no aparelho: abertura de Samsung Notes e estado Fluxo concluído.
- [x] Salvamento, limpeza da lista e reabertura do arquivo com a ação restaurada.
- [ ] Digitação automática de texto: não fez parte desta demonstração, por decisão do usuário. Consulte o [Exemplo 01](01-bloco-de-notas.md) para praticar quando desejar.
- [ ] Nova execução após reabrir: opcional, não comprovada pelos prints.

**Se não encontrar:** a configuração Parar fluxo encerra a execução após a espera máxima (10 segundos neste exemplo). A implementação e o autoteste offline verificam esse comportamento; não foi provocado um erro real no celular. Não configure uma etapa de digitação após uma busca opcional sem validar a tela de destino. Um ícone semelhante pode ser confundido com o alvo: selecione uma imagem distintiva, restrinja a área e teste antes de executar.

O exercício não exige aplicativos de terceiros além de um bloco de notas já disponível no aparelho. Não envia mensagens reais. Consulte o [manual do editor](../MANUAL.md).
