#!/bin/bash
set -eu

cd -- "$(dirname -- "$0")"

if [[ -x "$HOME/.local/bin/hyprcats" ]]; then
    "$HOME/.local/bin/hyprcats" off
fi

install -Dm755 hyprcats-bin "$HOME/.local/lib/hyprcats/app"
install -Dm755 hyprcats "$HOME/.local/bin/hyprcats"
echo 'Запуск командой ~/.local/bin/hyprcats on'
