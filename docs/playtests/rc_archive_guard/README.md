# Package.bat: stop before UAT when the previous output survives cleanup (t_b338d497)

Base `ef01505be635e2c5560b57ca3993f0028d1475a6`, `Tools/Package.bat` blob `a178e4f880437b236199da37d0daff3236ea68b0`
(sha256 `52e2d8045ebe6c99da0c5a9a4b081364ac82b1ade750518165b33e110b24cb1b`).

**Defect:** `if exist "%OUT%" rmdir /s /q "%OUT%"` was the only cleanup. If a file was locked or open, the old
`Saved\Packaged\<Config>` survived and RunUAT archived on top of it. The header promised a clean archive.

**Fix (wrapper only):** right after the existing rmdir, `if exist "%OUT%" goto :out_not_removed`. The label at the
end prints `ERROR: could not remove the previous <Config> output <OUT> - close anything using it and retry.
Nothing was packaged.` and returns `exit /b 3`. It's a `goto` rather than a `( ... )` block, so a root path that
contains `)` (e.g. `Program Files (x86)`) can't end the block early. Cleanup scope, UAT flags, config handling,
log names and the UAT exit-code passthrough are unchanged. On the guard path nothing is written to the log, so a
`Package-<Config>.log` from an earlier run is left as it was.

**Regression:** `Tools/tests/package_bat_clean_guard_model.py` (stdlib only, never runs cmd, RunUAT or a delete). It
interprets Package.bat's batch subset against an in-memory file set with stubbed rmdir/UAT outcomes and raises
on any unrecognised command line. 18 cases:
- surviving Development output with cleanup rc 5, 0 (nominal success) and 32;
- surviving Shipping output with a mixed-case argument;
- omitted argument (defaults to Development) with surviving output;
- absent output and successfully cleaned output, with UAT codes 0, 1 and 25 propagated;
- Shipping cleaned, and omitted-and-absent;
- Development vs Shipping isolation: the other configuration's folder never blocks, and only this configuration's
  OUT is ever targeted by rmdir or `-archivedirectory`;
- invalid `Debug`, `Test` and `"Shipping Development"`: exit 2, no rmdir, no UAT.

Root is `C:\Work Dir\Shield break` (contains spaces).

| Run (WSL, `nice -n 19 timeout 60 python3 -I -B Tools/tests/package_bat_clean_guard_model.py <bat>`) | exit | result | file |
|---|---|---|---|
| old blob `git show ef01505:Tools/Package.bat` (RED) | 1 | 13/18; all 5 surviving-output cases reach UAT and exit 0 | `red_ef01505.txt` |
| fixed `Tools/Package.bat` (GREEN) | 0 | 18/18 | `green_guard.txt` |
| fixed file minus only the `goto :out_not_removed` line (sensitivity) | 1 | 13/18, same 5 fail | `sensitivity_guard_removed.txt` |

**Limits:** this is a model of cmd semantics, not cmd.exe. Native verification still needs a gated Windows QA
run, and nothing here authorizes one. Exit 3 is distinct from usage (2) but not from every possible UAT code, so
read the printed ERROR line. The real wrapper, RunUAT, packaging and any real archive were not run or touched.
