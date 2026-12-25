#!/bin/bash
set -eu

cd -- "$(dirname -- "$0")"

if [[ -x "$HOME/.local/bin/hyprcats" ]]; then
    "$HOME/.local/bin/hyprcats" off
fi

assets="$HOME/.local/share/hyprcats/characters"
config="${XDG_CONFIG_HOME:-$HOME/.config}/hyprcats/config.ini"

for src in characters/*; do
    dest="$assets/${src##*/}"
    install -d "$dest"
    install -m644 "$src"/character.ini "$src"/*.png "$dest/"
done

if [[ ! -e "$config" ]]; then
    install -Dm644 config.ini "$config"
fi

install -Dm755 hyprcats-bin "$HOME/.local/lib/hyprcats/hyprcats"
install -Dm755 hyprcats "$HOME/.local/bin/hyprcats"
echo 'Запуск командой ~/.local/bin/hyprcats on'
