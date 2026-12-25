# caricato da .bashrc: apre ogni terminale kitty con una scena del buco nero.
# "fastfetch" senza opzioni mostra una scena a caso; "fastfetch 0..2" quella scelta; con altre opzioni e' quello normale.
if [[ $- == *i* && $TERM == xterm-kitty && -x ~/.local/bin/blackhole-term ]]; then
  _blackhole() {
    BH_SCENE=$1 BH_INFO="$(command fastfetch -c ~/.config/fastfetch/blackhole.jsonc --pipe true 2>/dev/null)" ~/.local/bin/blackhole-term
  }
  fastfetch() {
    if [[ $# == 0 ]]; then _blackhole $((RANDOM % 3)); elif [[ $# == 1 && $1 == [0-2] ]]; then _blackhole "$1"; else command fastfetch "$@"; fi
  }
  if [[ -z ${BH_SHOWN:-} ]]; then
    export BH_SHOWN=1
    _blackhole "${BH_SCENE:-$((RANDOM % 3))}"
    unset BH_SCENE BH_HANDOFF
  fi
fi
