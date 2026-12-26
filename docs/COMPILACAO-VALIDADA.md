# Compilação cruzada verificada em 25/12/2026 (cliente Windows x64)

A árvore da candidata foi compilada no ambiente Linux de nuvem usando LLVM-MinGW (clang 23.1.8, pacote msvcrt Ubuntu 22.04 x64), Meson 1.13.1 e Ninja 1.13.2. Nenhuma alteração no notebook. Use uma cópia da árvore, não a versão estável.

## Artefatos usados para reproduzir
Os arquivos de ferramentas e dependências não estão incluídos nesta distribuição de código-fonte.
- LLVM-MinGW 20261215: https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215
  - llvm-mingw-20261215-msvcrt-ubuntu-22.04-x86_64.tar.xz
  - SHA256 3977993456c53a4347f444c103d84db2dc05a83e358c3a30816601ed1ad6a9a7
- SDL2 2.0.22 (tar de desenvolvimento MinGW), SHA256 0e91e35973366aa1e6f81ee368924d9b4f93f9da4d2f2a89ec80b06eadcf23d1.
- FFmpeg Gyan 5.0.1 full_build-shared (7z), SHA256 ded28435b6f04b74f5ef5a6a13761233bce9e8e9f8ecb0eabe936fd36a778b0c. **A licença incluída é GPLv3; uso só para validação desta base legada.**
- libusb 1.0.26 binaries (7z), SHA256 9c242696342dbde9cdc47239391f71833939bf9f7aa2bbb28cdaabe890465ec5.
- Extrator 7-Zip 26.06 Linux x64, SHA256 2b539cf067b2ad48e1baa5093dbaa8818b73542d1222a0ffde9dc5f2922ea62e.

As dependências SDL2/FFmpeg/libusb vêm dos URLs e hashes registrados pelos scripts oficiais de v1.24 (pasta app/prebuilt-deps). 7z é necessário para o formato do FFmpeg. Não se distribui nenhum desses arquivos de terceiros no ZIP fonte.

## Preparação (Linux)
1. Obtenha as versões acima, confirme cada SHA-256 e extraia as ferramentas em uma pasta de trabalho. Instale Meson/Ninja em ambiente virtual local (não no sistema):
   ```bash
   python3 -m venv .venv-build
   .venv-build/bin/pip install meson==1.13.1 ninja==1.13.2
   export PATH="/caminho/llvm-mingw-20261215-msvcrt-ubuntu-22.04-x86_64/bin:$PWD/.venv-build/bin:$PATH"
   ```
2. Na árvore de trabalho, prepare os três pacotes com as receitas oficiais v1.24:
   ```bash
   bash app/prebuilt-deps/prepare-sdl.sh
   bash app/prebuilt-deps/prepare-ffmpeg-win64.sh
   bash app/prebuilt-deps/prepare-libusb.sh
   ```
   Na execução em nuvem, extraímos os arquivos verificados manualmente nas mesmas pastas esperadas, com 7-Zip, sem instalar dependências globais.
3. Para LLVM/LLD, a partir da pasta `lib/` do arquivo FFmpeg completo, copie `libavcodec.dll.a`, `libavformat.dll.a` e `libavutil.dll.a` para o `bin/` de FFmpeg preparado, respectivamente com nomes `libavcodec-59.dll.a`, `libavformat-59.dll.a`, `libavutil-57.dll.a`. Copie também `libSDL2.dll.a` de `SDL2-2.0.22/x86_64-w64-mingw32/lib/` para seu diretório bin.
4. Gere a biblioteca de importação para o nome correto de libusb (evita referência a uma DLL inexistente):
   ```bash
   usb=app/prebuilt-deps/data/libusb-1.0.26/MinGW-x64
   { echo 'LIBRARY msys-usb-1.0.dll'; echo 'EXPORTS';
     llvm-readobj --coff-exports "$usb/msys-usb-1.0.dll" |
       awk '/Name: libusb_/ {print "  "$2}'; } > libusb-candidate.def
   llvm-dlltool -m i386:x86-64 -D msys-usb-1.0.dll \
     -d libusb-candidate.def -l "$usb/libmsys-usb-1.0.dll.a"
   ```
5. Compile o cliente, sem recompilar o servidor para Android:
   ```bash
   meson setup build-review --cross-file cross_win64.txt --buildtype release \
     --strip -Dcompile_server=false -Dportable=true
   ninja -C build-review -j4
   llvm-objdump -p build-review/app/scrcpy.exe
   sha256sum build-review/app/scrcpy.exe
   ```
   Resultado observado: 54 etapas, link realizado com sucesso, PE32+ x64. Três avisos de variáveis não utilizadas no editor antigo. O hash do executável produzido consta em VALIDACAO.md. Builds em outros ambientes podem produzir hashes diferentes.
6. Execute os autotestes em Windows, numa cópia isolada, com as dependências corretas e o servidor oficial v1.24. O material de distribuição de binários ainda precisa de auditoria de licenças e testes. Não reempacote os binários antigos para publicação.
