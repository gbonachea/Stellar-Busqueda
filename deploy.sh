#!/bin/bash
# Empaqueta Stellar Búsqueda con Qt6 para Wayland y X11.
# Uso: ./deploy.sh

set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
APP="$ROOT/build/stellarbusqueda"
DEST="${STELLAR_DIST_DIR:-$ROOT/dist/StellarBusqueda}"

if [ ! -x "$APP" ]; then
    echo "No se encuentra el ejecutable compilado: $APP" >&2
    exit 1
fi

APP_DEPS="$(ldd "$APP")"
resolved_libraries() {
    sed -nE 's/^[[:space:]]*([^[:space:]]+) => (\/.*) \(0x[[:xdigit:]]+\)$/\1 \2/p'
}
QT_CORE="$(resolved_libraries <<< "$APP_DEPS" | sed -n 's/^libQt6Core\.so\.6 //p')"
if [ -z "$QT_CORE" ]; then
    echo "No se encontró la biblioteca Qt6 que usa el ejecutable." >&2
    exit 1
fi

QT_LIB_DIR="$(dirname "$QT_CORE")"
if [ -d "$QT_LIB_DIR/../plugins/platforms" ]; then
    DEFAULT_PLUGINS="$QT_LIB_DIR/../plugins"
else
    DEFAULT_PLUGINS="$QT_LIB_DIR/qt6/plugins"
fi
PLUGINS_DIR="${QT6_PLUGINS_DIR:-$DEFAULT_PLUGINS}"
WAYLAND_PLUGIN="$PLUGINS_DIR/platforms/libqwayland.so"
X11_PLUGIN="$PLUGINS_DIR/platforms/libqxcb.so"
XDG_SHELL="$PLUGINS_DIR/wayland-shell-integration/libxdg-shell.so"
if [ ! -f "$WAYLAND_PLUGIN" ] || [ ! -f "$X11_PLUGIN" ] || [ ! -f "$XDG_SHELL" ]; then
    echo "Faltan plugins Qt6 de Wayland o X11 en $PLUGINS_DIR (en Ubuntu: qt6-wayland y qt6-qpa-plugins)." >&2
    exit 1
fi

plugins=("$WAYLAND_PLUGIN" "$X11_PLUGIN" "$XDG_SHELL")
shopt -s nullglob
for plugin in "$PLUGINS_DIR"/wayland-decoration-client/*.so \
              "$PLUGINS_DIR"/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so \
              "$PLUGINS_DIR"/xcbglintegrations/*.so \
              "$PLUGINS_DIR"/imageformats/*.so \
              "$PLUGINS_DIR"/iconengines/*.so; do
    if [ -f "$plugin" ]; then plugins+=("$plugin"); fi
done

dependencies="$APP_DEPS"
for plugin in "${plugins[@]}"; do
    dependencies+=$'\n'"$(ldd "$plugin")"
done
if grep -q '=> not found' <<< "$dependencies"; then
    grep '=> not found' <<< "$dependencies" >&2
    exit 1
fi

mkdir -p "$DEST/lib"
while read -r soname file; do
    case "$soname" in
        libc.so*|libstdc++*|libm.so*|libpthread*|libdl*|librt*|ld-linux*|libgcc_s*) continue ;;
    esac
    install -m 755 "$file" "$DEST/lib/$soname"
done < <(resolved_libraries <<< "$dependencies" | sort -u)

for plugin in "${plugins[@]}"; do
    install -Dm 755 "$plugin" "$DEST/plugins-qt6/${plugin#"$PLUGINS_DIR"/}"
done
install -m 755 "$APP" "$DEST/stellarbusqueda"

cat > "$DEST/qt.conf" <<'EOF'
[Paths]
Plugins=plugins-qt6
EOF

# Lanzador
cat > "$DEST/run.sh" << 'EOF'
#!/bin/bash
DIR="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH="$DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$DIR/stellarbusqueda" "$@"
EOF
chmod +x "$DEST/run.sh"

echo "✅ Empaquetado en: $DEST"
echo "   Ejecuta: $DEST/run.sh"
echo "   Tamaño: $(du -sh -- "$DEST" | cut -f1)"
