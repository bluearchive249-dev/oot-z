# Ganondorf Workshop (private: never copy into the public repo or a release)

Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without
the author's written consent. See AI-POLICY.md.

The author's own editing suite: one Windows .exe (`GanondorfWorkshop.exe`, in the game folder) that serves a page on
127.0.0.1:47231 and opens it in the browser. Tabs: Board (features: needs work / to test / planned / ideas / works /
shelved, saved to `workshop_board.json` in the game folder), Tuning (edits `ganondorf_tuning.json` in place, comments
kept; Live mode saves each change and the game picks it up; backups in `workshop_backups/`), Journey (every release's
notes), Game log.

Rebuild after a release (new keys' built-in values and the newest notes):
    python3 -I extract.py                       # web/defaults.json from the source's GdfTune/GdfTuneAt/Tune calls
    gh api --paginate repos/bluearchive249-dev/ganondorf-invasion-public/releases?per_page=100 ... > web/releases.json
    GOOS=windows GOARCH=amd64 go build -ldflags "-s -w -H=windowsgui" -o GanondorfWorkshop.exe .
