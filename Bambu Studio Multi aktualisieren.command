#!/bin/bash
# Doppelklick im Finder: holt den neuesten Stand von BambuStudioMulti, baut die App und installiert sie.
cd "$(dirname "$0")" || exit 1
./scripts/mac-installieren.sh "$@"
status=$?
echo
if [ $status -eq 0 ]; then
  APP="Bambu Studio Multi"
  [ "$(git branch --show-current)" = "moderne-oberflaeche" ] && APP="Bambu Studio Multi Neu"
  echo "Fertig. $APP wird gestartet."
  open "$HOME/Applications/$APP.app"
else
  echo "Das Update ist fehlgeschlagen (Code $status). Das Protokoll liegt als build-*.log im Ordner $(pwd)."
fi
echo
read -n 1 -s -r -p "Taste drücken zum Schließen …"
echo
