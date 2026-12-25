# caricato da .bashrc: apre ogni terminale kitty con una scena a tema con lo sfondo.
# "fastfetch" mostra una scena a caso; "fastfetch 1..4" quella scelta; "fastfetch 2 3" sfondo 2, scena 3; con altre opzioni e' quello normale.
if [[ $- == *i* && $TERM == xterm-kitty && -x ~/.local/bin/blackhole-term ]]; then
  if [[ -n ${BH_HALF:-} ]]; then unset BH_HALF LIBGL_ALWAYS_SOFTWARE __EGL_VENDOR_LIBRARY_FILENAMES; fi   # solo per la finestra, non per i programmi lanciati da qui
  _blackhole() {
    local t; t=${2:-$(cat "${XDG_RUNTIME_DIR:-/tmp}/blackhole-theme" 2>/dev/null)}
    BH_THEME=${t:-0} BH_SCENE=$1 BH_INFO="$(command fastfetch -c ~/.config/fastfetch/blackhole.jsonc --pipe true 2>/dev/null)" ~/.local/bin/blackhole-term
  }
  fastfetch() {
    if [[ $# == 0 ]]; then _blackhole $((RANDOM % 4)); elif [[ $# == 1 && $1 == [1-4] ]]; then _blackhole $(($1 - 1)); elif [[ $# == 2 && $1$2 == [1-4][1-4] ]]; then _blackhole $(($2 - 1)) $(($1 - 1)); else command fastfetch "$@"; fi
  }
  if [[ -z ${BH_SHOWN:-} ]]; then
    export BH_SHOWN=1
    _blackhole "${BH_SCENE:-$((RANDOM % 4))}" "${BH_THEME:-}"
    unset BH_SCENE BH_THEME BH_HANDOFF
  fi
fi
