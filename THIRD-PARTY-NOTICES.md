# Avisos de dependências e licenças

Esta preparação destina-se à distribuição de **código-fonte e documentação**, não do ZIP portátil privado. Os binários de terceiros não fazem parte desta candidata. Os avisos originais devem acompanhar qualquer distribuição em que as respectivas dependências forem efetivamente incluídas.

| Componente | Versão verificada / licença | Cumprimento para distribuição |
|---|---|---|
| Genymobile/scrcpy | v1.24, Apache-2.0 | Preservar LICENSE, copyrights e avisos aplicáveis; identificar arquivos modificados; atribuir autoria original; não insinuar endosso. |
| FFmpeg Gyan full_build-shared | 5.0.1; GPLv3 na compilação efetivamente utilizada | A DLL avcodec contém as opções de compilação --enable-gpl e --enable-version3. O executável importa FFmpeg dinamicamente. A distribuição da combinação exige análise e conformidade GPLv3, incluindo o código-fonte correspondente, scripts, licenças e avisos dos componentes integrados. Não basta incluir só o texto da GPL. |
| SDL2 | 2.0.22, licença zlib | Conservar os avisos; não atribuir o trabalho original à adaptação; identificar alterações se houver. |
| libusb | 1.0.26, LGPL-2.1 ou posterior | Preservar os avisos, licença e acesso ao código correspondente, respeitar as obrigações relativas à substituição/religação quando aplicáveis. |
| ADB / Android SDK Platform Tools | Cliente privado 33.0.1-8253317, ADB 1.0.41 | Distinguir os componentes de código aberto do SDK distribuído pelo Google. A licença do SDK restringe redistribuição, salvo os direitos das licenças abertas aplicáveis a cada componente. Não incluir adb.exe nem AdbWin*.dll na release pública sem auditoria dos componentes. |
| Tesseract | Dependência opcional local; Apache-2.0 | Não é incluído; revisão separada para executável, bibliotecas e arquivos de idiomas se forem distribuídos. |
| LLVM-MinGW, Meson, Ninja, Gradle | Ferramentas de construção, instalação independente | Obter de fontes oficiais, checar licenças próprias e bibliotecas de runtime que efetivamente acompanhem uma release. |

**Evidência do binário privado:** o arquivo avcodec-59.dll contém a configuração com --enable-gpl, --enable-version3 e --enable-shared. A análise de imports do executável confirma SDL2.dll, avcodec-59.dll, avformat-59.dll, avutil-57.dll e msys-usb-1.0.dll. A fonte licenciado Apache-2.0 pode permanecer sob seus termos; qualquer combinação efetivamente distribuída com componente GPL deve respeitar os termos aplicáveis da combinação. Não se presume que ligação dinâmica elimine essa obrigação.

**Decisão:** o pacote privado já validado em conexão não deve virar release pública automaticamente. Preferir a publicação de fonte/documentação após validação e revisão. Para futura release binária, planejar rebuild com dependências atuais e comprovadamente adequadas (por exemplo, FFmpeg sem partes GPL se isso atender ao projeto), ou cumprir integralmente a GPL pertinente à compilação efetiva. Validar compatibilidade, vulnerabilidades e a cadeia de fornecimento novamente.

Referências:
- https://github.com/Genymobile/scrcpy/blob/v1.24/LICENSE
- https://www.apache.org/licenses/LICENSE-2.0
- https://ffmpeg.org/legal.html
- https://www.gnu.org/licenses/gpl-3.0.html (texto integral também acompanha o arquivo GPLv3 do pacote FFmpeg verificado)
- https://github.com/libsdl-org/SDL/tree/release-2.0.22
- https://github.com/libusb/libusb/blob/v1.0.26/COPYING
- https://developer.android.com/studio/terms (seções 3.4 e 3.5)
- https://developer.android.com/tools/releases/platform-tools
- https://github.com/tesseract-ocr/tesseract/blob/main/LICENSE
