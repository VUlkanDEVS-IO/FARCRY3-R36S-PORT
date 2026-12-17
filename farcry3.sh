#!/bin/sh
# Far Cry 3 - ArkOS / R36S launcher
# Layout: /roms/ports/farcry3.sh + /roms/ports/farcry3/

set -eu

PORT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
FC3_DIR="$PORT_DIR/farcry3"
RUNTIME="$FC3_DIR/runtime/farcry3"
GAME_DIR="$FC3_DIR/game"
CONFIG="$FC3_DIR/config/r36s.ini"
LOG_DIR="/tmp/farcry3"
LOG_FILE="$LOG_DIR/launcher.log"


print_darkzzz_banner() {
    printf '\033[1;36m'
    cat <<'DARKZZZ'
             .-=========-.
          .-'  .-'''-.    '-.
        .'    / .-. .-.\     '.
       /     |  (o|o)  |      \
      |      |   /\   |       |
      |      |  '──'  |       |
       \      '.____.'       /
        '.                 .'
          '-.___________.-'
               |||||
          _____|||||_____
             DARKZzz
               PORTS
DARKZZZ
    printf '\033[0m'
}

print_darkzzz_banner

mkdir -p "$LOG_DIR"
: > "$LOG_FILE"

log() { printf '%s\n' "$*" | tee -a "$LOG_FILE"; }
fail() {
    log "ERRO: $*"
    log "Log: $LOG_FILE"
    if command -v odroidgoa_utils.sh >/dev/null 2>&1; then
        odroidgoa_utils.sh "Far Cry 3" "$*"
    fi
    exit 1
}

log "Far Cry 3 / ArkOS"
log "Port: $PORT_DIR"
log "Runtime: $RUNTIME"

[ -d "$FC3_DIR" ] || fail "Pasta farcry3 ausente."
[ -x "$RUNTIME" ] || fail "Runtime ARM64 ainda não instalado em farcry3/runtime/farcry3."
[ -d "$GAME_DIR" ] || fail "Pasta de dados ausente: farcry3/game."
[ -s "$GAME_DIR/default.xex" ] || fail "Coloque seu default.xex legítimo em farcry3/game/default.xex."
[ -r "$CONFIG" ] || fail "Configuração ausente: $CONFIG."
[ -e /dev/dri/card0 ] || fail "GPU DRM /dev/dri/card0 não encontrada."

# ArkOS uses a direct KMS/DRM display. SDL3 is selected explicitly.
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-kmsdrm}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa}"
export SDL_GAMECONTROLLER_USE_BUTTON_LABELS=0
export LIBGL_DRI3_DISABLE=1

# Keep the runtime and its diagnostics inside the port directory / tmp.
export FC3_HOME="$FC3_DIR"
export FC3_GAME_DIR="$GAME_DIR"
export FC3_CONFIG="$CONFIG"
export FC3_LOG="$LOG_FILE"

log "GLIBC: $(getconf GNU_LIBC_VERSION 2>/dev/null || echo unknown)"
log "SDL video: $SDL_VIDEODRIVER"
log "Inicializando runtime..."
cd "$FC3_DIR"

# Runtime CLI contract: --game-dir, --config and --log.
exec "$RUNTIME" --game-dir "$GAME_DIR" --config "$CONFIG" --log "$LOG_FILE"
