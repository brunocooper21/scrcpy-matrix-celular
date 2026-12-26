# Matrix Celular

Adaptação independente e gratuita do [Genymobile/scrcpy v1.24](https://github.com/Genymobile/scrcpy/tree/v1.24), com editor de fluxos local e interface Matrix. **Projeto não oficial experimental** para aparelhos próprios ou autorizados.

## Documentação

- [Manual de conexão e edição de fluxos](docs/MANUAL.md)
- [Exemplo 01: criar, salvar, reabrir e executar um fluxo no bloco de notas](docs/exemplos/01-bloco-de-notas.md)
- [Exemplo 02: abrir o bloco de notas por imagem (teste real ilustrado)](docs/exemplos/02-abrir-notas-por-imagem.md) · [PDF](docs/exemplos/Exemplo_02_Abrir_Bloco_de_Notas_Ilustrado.pdf)
- [Referência detalhada dos botões e menus](docs/REFERENCIA-BOTOES.md)
- [Compilação e dependências](docs/COMPILACAO-VALIDADA.md)
- [Estado de validação](docs/VALIDACAO.md)
- [Histórico](CHANGELOG.md)
- [Avisos de dependências e licenças](THIRD-PARTY-NOTICES.md)
- [Uso responsável, privacidade e responsabilidade](USO-RESPONSAVEL.md)
- [Licença Apache 2.0](LICENSE) · [Créditos e avisos](NOTICE)
- [README original upstream](README-UPSTREAM.md)

## Conexão

A edição privada testada em 26/12/2026 conectou por USB e Wi-Fi ao Galaxy M52. O ícone scrcpy.exe prioriza USB com autorização Android. A opção S solicita consulta de IP para Wi-Fi em rede privada, com segunda confirmação antes de ativar TCP/5555. N continua USB. Sem cabo, usa apenas o perfil Wi-Fi salvo e revalida sua identidade. Outros dispositivos compatíveis com a base legada devem ser testados.

## Editor

F8 ou Fluxo abre o painel. Crie fluxos e coleções de ações, edite, salve cópias e teste em telas fictícias. O aplicativo pode enviar toques reais. Consulte o [manual](docs/MANUAL.md). A aprovação da conexão **não equivale** à aprovação de todos os recursos do editor.

## Código-fonte

Esta preparação contém código-fonte e documentação, sem o pacote executável privado e sem dependências binárias distribuídas. A fonte base está fixada no commit upstream ef13d394fd83a2c534d86f2dbc188f4324a6ee34. Consulte as instruções de compilação; o Gradle Wrapper JAR oficial deve ser recuperado do upstream quando necessário, não de fontes desconhecidas. Não aplique os patches novamente sobre a árvore já modificada.

A base 1.24 é antiga. A release pública de binários fica condicionada à validação prática do editor, verificação de dependências e licenças e aprovação do mantenedor. Não há garantia de compatibilidade ou segurança absoluta.
