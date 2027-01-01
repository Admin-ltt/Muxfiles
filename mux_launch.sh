#!/bin/sh
# HELP: Gerenciador de arquivos em duas colunas
# ICON: muxfiles
# GRID: MuxFiles
APP_DIR=$(cd "$(dirname "$0")" && pwd)
# 2612 removeu alguns scripts: carregar só o que existir
[ -f /opt/muos/script/var/func.sh ] && . /opt/muos/script/var/func.sh
command -v SETUP_APP >/dev/null 2>&1 && SETUP_APP muxfiles ""
cd "$APP_DIR" || exit 1
mkdir -p data
./muxfiles >data/log.txt 2>&1
