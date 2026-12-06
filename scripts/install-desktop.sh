#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
binary="$(realpath -m -- "${1:-$root/build/stellarbusqueda}")"
applications="${XDG_DATA_HOME:-$HOME/.local/share}/applications"

if [[ ! -x "$binary" ]]; then
    printf 'No se encuentra el ejecutable de Stellar Búsqueda: %s\n' "$binary" >&2
    exit 1
fi

# Exec usa comillas para conservar los espacios y no interpreta los porcentajes de la ruta.
command="${binary//\\/\\\\}"
command="${command//\"/\\\"}"
command="${command//\$/\\\$}"
command="${command//\`/\\\`}"
command="${command//%/%%}"
command="${command//\\/\\\\}"

mkdir -p -- "$applications"
desktop-file-install --dir="$applications" \
    --set-key=Exec --set-value="\"$command\"" \
    --set-key=Icon --set-value="$root/icons/stellarbusqueda.png" \
    "$root/StellarBusqueda.desktop"
printf 'Lanzador registrado en %s/StellarBusqueda.desktop\n' "$applications"
