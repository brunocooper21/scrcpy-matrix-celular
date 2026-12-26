# Licenças, procedência e segurança

| Componente | Procedência | Tratamento |
|---|---|---|
| scrcpy v1.24 | https://github.com/Genymobile/scrcpy/tree/v1.24 | Apache-2.0. LICENSE e avisos originais preservados; alterações identificadas. |
| FFmpeg | https://ffmpeg.org/legal.html | O FFmpeg pode ser LGPL ou GPL, conforme a configuração. A receita histórica win64 usa a compilação Gyan full_build-shared 5.0.1, cujo arquivo LICENSE contém GPLv3 (verificado no arquivo oficial). Não redistribuir as DLLs ou o executável vinculado sem verificar a configuração, compatibilidade das licenças, avisos e fontes correspondentes. |
| SDL2 | https://github.com/libsdl-org/SDL/tree/release-2.0.22 | Licença zlib. Preservar avisos ao distribuir. |
| libusb | https://github.com/libusb/libusb/tree/v1.0.26 | LGPL-2.1 ou posterior conforme arquivos do projeto. Revisar obrigações ao distribuir DLLs. |
| ADB/Platform Tools | https://developer.android.com/tools/releases/platform-tools ; https://developer.android.com/studio/terms | Obter de fonte oficial; distinguir componentes de código aberto dos termos do SDK. Não redistribuir o pacote do SDK sem comprovar os direitos aplicáveis. |
| Tesseract | https://github.com/tesseract-ocr/tesseract | OCR local opcional: projeto Apache-2.0, dependências próprias. Não incluído. |

A distribuição proposta é inicialmente de código-fonte, sem os binários do pacote de terceiros. Base de 2022: dependências antigas podem conter falhas conhecidas. Esta revisão não é uma certificação de segurança. O app não requer rede além da conexão ADB escolhida pelo usuário; não habilita depuração nem autoriza um telefone por conta própria. Os fluxos e diagnósticos persistem localmente sem criptografia. Verificar rotas de armazenamento e evitar dados sensíveis. Nunca abrir um fluxo desconhecido. O usuário precisa confirmar os testes em seu dispositivo antes de liberar publicamente o binário.
