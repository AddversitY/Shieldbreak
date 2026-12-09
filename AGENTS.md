# Shieldbreak development

**Start with `docs/HANDOFF.md`** (current state, open work, Vincent's standing rules), then read
`docs/COORDINATION.md` before changing the project. Preserve other sessions' work and
check Git status and remote changes before starting. `main` is the shared integration branch.

## User direction (2026-10-26)

- Shieldbreak is a multiplayer **4v4** arena FPS.
- The main menu should be clean, sleek, simple and concise, informed by current AAA titles.
- Play shows Multiplayer, Host Match, Practice and Back. Maps and game types belong in the
  separate Multiplayer browser, not on the Play screen.
- At the end of each completed change, update `docs/COORDINATION.md`, run appropriate checks,
  commit and push to GitHub so Claude can pick development back up. The user has authorized
  these GitHub updates; do not leave completed changes only on this PC.
- Describe actual test results and unresolved work accurately. Do not claim online matchmaking,
  internet reachability, dedicated hosting or eight-human testing without verification.

## Development constraints

- Unreal Engine 5.8.4: `C:\Users\addve\Epic Games\UE_5.8` on the desktop (DESKTOP-888HMR5), checkout
  `C:\Users\addve\Documents\ChatGPT\Shieldbreak`. Build with `-MaxParallelActions=2`; run expensive builds/game
  tests sequentially. (The old laptop at `C:\Users\vince\...` is retired.)
- Binary assets use Git LFS. Never replace downloaded assets with LFS pointers.
- `Tools/SelfTest.bat` runs gameplay checks; `Tools/TestArenaNetwork.ps1` checks real local
  server/client joins. Keep explicit match URLs working alongside the startup menu.
- Git commits can use the connected account's private address when local identity is absent:
  `AddversitY <341202389+AddversitY@users.noreply.github.com>`.

- For roster, session-capacity or match-control changes, run `Tools/Test4v4Network.ps1` after
  building. Match-wide commands are authorized on the server for the local host only.