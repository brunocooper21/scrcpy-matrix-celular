# Checklist antes da publicação

## Concluído
- Identidade original de aparelho removida; conexão normal sem whitelist de modelo.
- Teste USB e Wi-Fi em M52 aprovado pelo titular; ZIP privado preservado.
- Manual Markdown e PDF preparados. Tutorial real ilustrado, 19 figuras derivadas de 25 capturas, e referência dos botões adicionados. Imagens originais privadas.
- Autoteste do editor corrigido e aprovado no Windows isolado; Wi-Fi, OCR e botões também aprovados.
- Licença Apache-2.0 upstream preservada; NOTICE, histórico de alterações, arquivos modificados e avisos de terceiros preparados.
- Aviso de uso autorizado, privacidade e responsabilidade com ressalva legal brasileira.
- Inspeção da compilação FFmpeg efetiva confirma GPLv3; **não publicar o ZIP binário privado como release pública**.

## Pendente
- Confirmar o destino e a visibilidade da publicação do código-fonte. O teste real do editor foi concluído no escopo selecionado pelo titular: abertura do bloco de notas por busca de imagem, salvamento e reabertura.
- Revisar risco das dependências legadas e opções de atualização. Confirmar que não foram incluídos arquivos de licença incertos.
- Revisar o código-fonte e avisos finais. Se distribuir binários, cumprir todos os requisitos de licenças da combinação e disponibilização de fontes correspondentes; verificar ADB, runtimes e licenças de terceiros.
- Confirmar o repositório GitHub correto e a visibilidade desejada antes do envio. A pesquisa de repositórios do conector não retornou um destino acessível no momento.

No código-fonte revisado, o Gradle Wrapper JAR, bytecode Python, binários portáteis, capturas, fluxos e dados pessoais não devem ser incluídos. O ícone upstream permanece como recurso da fonte; preservam-se os créditos, sem afirmar endosso ou direitos sobre marcas. Para uma marca própria de distribuição, preferir arte própria e revisão de marcas.

Este registro é uma revisão técnica/documental, não parecer jurídico.
