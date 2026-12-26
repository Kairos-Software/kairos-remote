#!/usr/bin/env bash
# Kairos Remote - compila libvpx 1.17.0 (solo VP8, tiempo real) como biblioteca estática
# para Windows 7 SP1+ con MSVC v143 y CRT estático. Ejecutar desde Git Bash:
#   bash Herramientas/compilar-libvpx.sh x64 [v143|v141_xp]     (o x86)
# v141_xp genera binarios para Windows Vista; v143, para Windows 7 en adelante.
# Requiere: VS 2022 Build Tools, NASM y make (Herramientas/instalar-nasm-make.ps1).
# Resultado: Motor/build/deps/libvpx/<toolset>-<arq>/{include/vpx,lib/vpx.lib}
set -euo pipefail

ARQ="${1:-x64}"
TOOLSET="${2:-v143}"
case "$TOOLSET" in
  v143) WINNT=0x0601 ;;
  v141_xp) WINNT=0x0600 ;;
  *) echo "Toolset no valido: $TOOLSET (usar v143 o v141_xp)"; exit 2 ;;
esac
VERSION=1.17.0
URL="https://github.com/webmproject/libvpx/archive/refs/tags/v${VERSION}.tar.gz"
SHA256=1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a

case "$ARQ" in
  x64) TARGET=x86_64-win64-vs17; PLATFORM=x64 ;;
  x86) TARGET=x86-win32-vs17;    PLATFORM=Win32 ;;
  *) echo "Arquitectura no válida: $ARQ (usar x64 o x86)"; exit 2 ;;
esac

RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
# Los makefiles de libvpx no admiten espacios en las rutas: se compila fuera del proyecto.
# Formato C:/...: lo entienden Git Bash y el make nativo de Windows (no entiende /c/...).
DEPS="$(cygpath -m "$LOCALAPPDATA")/KairosRemote/obra"
case "$DEPS" in *" "*) echo "La carpeta de trabajo no puede tener espacios: $DEPS"; exit 1 ;; esac
FUENTE="$DEPS/libvpx-$VERSION"
OBRA="$DEPS/libvpx-obra-$TOOLSET-$ARQ"
DESTINO="$RAIZ/Motor/build/deps/libvpx/$TOOLSET-$ARQ"

VS="/d/BuildTools/VS2022"
export PATH="/c/Program Files/NASM:$LOCALAPPDATA/Microsoft/WinGet/Links:$VS/MSBuild/Current/Bin/amd64:$PATH"
for h in nasm make MSBuild.exe; do command -v "$h" >/dev/null || { echo "Falta $h"; exit 1; }; done

mkdir -p "$DEPS"
if [ ! -d "$FUENTE" ]; then
  ARCHIVO="$DEPS/libvpx-$VERSION.tar.gz"
  [ -f "$ARCHIVO" ] || curl -fsSL -o "$ARCHIVO" "$URL"
  echo "$SHA256  $ARCHIVO" | sha256sum -c - || { rm -f "$ARCHIVO"; echo "Hash incorrecto"; exit 1; }
  tar -xzf "$ARCHIVO" -C "$DEPS"
fi

rm -rf "$OBRA" && mkdir -p "$OBRA" && cd "$OBRA"
"../libvpx-$VERSION/configure" --target="$TARGET" --as=nasm --enable-static-msvcrt \
  --disable-vp9 --enable-vp8 --enable-realtime-only --disable-examples --disable-tools \
  --disable-docs --disable-unit-tests --disable-webm-io --disable-libyuv

# El make nativo de Windows pasa el generador de proyectos por cmd.exe, que corta la línea
# a 8191 caracteres: la lista de ~280 fuentes quedaba truncada y faltaban vpx_dsp, vpx_mem,
# vpx_scale y el ensamblador. Se pide a make el comando sin ejecutarlo (-n) y lo corre bash.
make -n --no-print-directory target=libs vpx.vcxproj > kairos_gen.sh
bash kairos_gen.sh > kairos_gen.log 2>&1
for fuente in vpx/src/vpx_codec.c vpx_mem/vpx_mem.c vpx_dsp/variance.c vpx_scale/generic/yv12config.c; do
  grep -q "${fuente//\//\\\\}" vpx.vcxproj || { echo "vpx.vcxproj incompleto: falta $fuente"; exit 1; }
done
grep -q '\.asm"' vpx.vcxproj || { echo "vpx.vcxproj sin fuentes de ensamblador"; exit 1; }

# Mínimo Windows 7 también dentro de libvpx (cl.exe lee la variable CL).
export CL="-D_WIN32_WINNT=$WINNT -DWINVER=$WINNT"
MSBuild.exe vpx.vcxproj -m -nologo -v:minimal -p:Configuration=Release -p:Platform="$PLATFORM" -p:PlatformToolset="$TOOLSET"

LIB="$OBRA/$PLATFORM/Release/vpxmt.lib"
[ "$PLATFORM" = Win32 ] && LIB="$OBRA/Win32/Release/vpxmt.lib"
[ -f "$LIB" ] || LIB="$(find "$OBRA" -name 'vpxmt.lib' -path '*Release*' | head -1)"
[ -n "$LIB" ] && [ -f "$LIB" ] || { echo "No se generó vpxmt.lib"; exit 1; }
rm -rf "$DESTINO" && mkdir -p "$DESTINO/include/vpx" "$DESTINO/lib"
cp "$FUENTE"/vpx/*.h "$DESTINO/include/vpx/"
cp "$LIB" "$DESTINO/lib/vpx.lib"
cp "$FUENTE/LICENSE" "$FUENTE/PATENTS" "$DESTINO/"
echo "libvpx $VERSION ($TOOLSET $ARQ) instalada en $DESTINO"
