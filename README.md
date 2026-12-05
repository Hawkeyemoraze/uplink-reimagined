# Uplink ReImagined (private)

A modernization fork of **Uplink** (Introversion Software, 2001), built on the
Uplink Developer CD source (v10.0).

>  See [`docs/reimagined/LICENSE_SUMMARY.md`](docs/reimagined/LICENSE_SUMMARY.md).

## Quick start (Windows 11)

```powershell
# Developer PowerShell for VS 2022/2026, with VCPKG_ROOT set
cmake --preset windows-x64
cmake --build --preset windows-release
.\build\windows-x64\bin\RelWithDebInfo\uplink.exe
```

Full instructions, including pushing to a private GitHub repo:
[`docs/reimagined/BUILDING.md`](docs/reimagined/BUILDING.md).

## Docs

| Doc | What |
|---|---|
| [`docs/reimagined/BUILDING.md`](docs/reimagined/BUILDING.md) | Build setup, dependencies, private-repo steps, what's verified |
| [`docs/reimagined/ARCHITECTURE.md`](docs/reimagined/ARCHITECTURE.md) | Engine map: subsystems, key files, feature → file map, conflict hotspots |
| [`docs/reimagined/WORK_ORDER.md`](docs/reimagined/WORK_ORDER.md) | Recommended feature order and which work can run in parallel |
| [`docs/reimagined/LICENSE_SUMMARY.md`](docs/reimagined/LICENSE_SUMMARY.md) | What the Developers License allows |
| [`docs/reimagined/devcd-changes.patch`](docs/reimagined/devcd-changes.patch) | Every change made to original Dev CD files |
| `docs/*.html` | Original Dev CD documentation |
| `other/` | Game bibles and the Revelation plot breakdown |
