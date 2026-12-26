# Exemplo 01 — Meu primeiro fluxo no bloco de notas

**Objetivo:** criar, salvar, reabrir e executar um fluxo simples. Usar somente um celular próprio ou autorizado e um aplicativo de notas com uma nota vazia, sem informações pessoais.

## Antes de começar

- Conecte o celular por USB ou Wi-Fi com autorização do Android.
- Abra uma nota vazia de teste. Mantenha a mesma orientação e posição da área de texto.
- Abra o painel **Fluxo** (ou pressione F8).

## Criar o fluxo

1. Selecione **Novo > Novo fluxo**.
2. Em **Mouse > Clique fixo**, dê o nome `campo_teste`, capture um ponto no campo de texto e pressione Espaço para marcar. Confirme a posição e clique em **OK**.
3. Em **Esperar > Inserir delay**, dê o nome `aguardar_campo`, escolha 1 segundo e confirme.
4. Em **Texto/tecla > Colar texto**, dê o nome `texto_teste` e digite a frase abaixo. Confirme em **OK**.

```text
Teste Scrcpy Matrix
```

| Ordem | Ação | Finalidade |
|---|---|---|
| 1 | Clique fixo | Selecionar o campo de texto |
| 2 | Delay de 1 segundo | Esperar a tela responder |
| 3 | Colar texto | Escrever a frase de teste |

## Salvar e reabrir

1. Clique em **Salvar como** e salve em uma pasta de estudo com o nome `01_bloco_de_notas.j5fluxo`.
2. Inicie um fluxo novo, depois escolha **Abrir > Abrir fluxo** e selecione o arquivo salvo.
3. Verifique se as três ações e seus valores continuam corretos. As coordenadas dependem do aparelho e da janela de captura: capture-as novamente se necessário.

## Executar e conferir

Com a nota ainda vazia e o campo na posição esperada, escolha **Executar > Executar desde o início**. O telefone deve receber somente a frase `Teste Scrcpy Matrix`. Se a tela mudar inesperadamente, use **Parar**.

### Critérios de aprovação

- [ ] As três ações foram inseridas na ordem indicada.
- [ ] O arquivo foi salvo e reaberto com as mesmas ações.
- [ ] A frase apareceu exatamente como esperado na nota.
- [ ] Nenhum campo ou aplicativo diferente recebeu a ação.

**Resultado:** a validação prática deve ser registrada após a execução pelo usuário. Não confundir este exemplo com um teste real já realizado. Não inclua capturas contendo dados pessoais nem compartilhe fluxos com credenciais.

Veja também o [manual completo](../MANUAL.md).
