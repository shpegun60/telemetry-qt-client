# Qt Creator setup

Install Qt 6.12 desktop, its matching compiler, CMake and Ninja with Qt Online
Installer. The client needs Qt Graphs and Qt Sql as well as Qt Quick. On Windows,
the Qt 6.12.0 MinGW binaries used here were built with MinGW 15.1.0 64-bit.

1. Open the client's root `CMakeLists.txt` in Qt Creator.
2. Select the standard **Desktop Qt 6.12.0** kit and **Debug**.
3. Configure, then run the `telemetry-qt-client` target.

The project-local `CMakeLists.txt.shared` proposes a short build directory,
`build/qt612-Debug` or `build/qt612-Release`. A macro can appear unexpanded in
the initial setup form; the selected build configuration resolves its name.
The kit supplies all tool paths. No Telemetry-specific kit, global `PATH`
change, copied library checkout or root presets file is needed.

Check **Preferences > Kits** if configuration chooses an old compiler: the Qt
version and compiler must match. A kit's display name alone does not establish
this. If the installation is incomplete, use Qt Maintenance Tool to install
the required components. [Qt's setup documentation](https://doc.qt.io/qtcreator/creator-configuring.html)
describes detection and registration.

## Optional repair of an installer-managed MinGW kit

Skip this section if the standard kit already selects the correct compiler.
One Qt 6.12.0 installer registration encountered during validation selected
MinGW 13.1 for binaries built with 15.1, even with 15.1 installed. The normal
automatically managed kit cannot be edited like a manual kit. Repair its
existing compiler/debugger references with Qt's official `sdktool`; retain its
ID and automatic management. Do not rename a 13.1 compiler entry to 15.1.

The following PowerShell example is specific to the Qt Online Installer's
**Qt 6.12.0 / MinGW 15.1** package IDs. Use the Qt installation directory on
your machine. It does not create a custom kit or edit project files.

First inspect the registration, while making no changes:

```powershell
$qtRoot = Read-Host 'Qt installation directory'
$sdktool = Join-Path $qtRoot 'Tools/sdktool/bin/sdktool.exe'
$sdkSettings = Join-Path $qtRoot 'Tools/sdktool/share/qtcreator'
$kitId = 'qt.qt6.6120.win64_mingw_kit'
$kitMatches = @(& $sdktool find profiles "QString:$kitId")
if ($LASTEXITCODE -ne 0 -or $kitMatches.Count -ne 1 -or
    $kitMatches[0] -notmatch '^Profile\.\d+/PE\.Profile\.Id$') {
    throw 'Expected exactly one installer-managed Qt 6.12 kit; inspect sdktool settings.'
}
$profile = $kitMatches[0] -replace '/PE.Profile.Id$', ''
& $sdktool get profiles "$profile/PE.Profile.Id" "$profile/PE.Profile.Data"
& $sdktool find toolchains 'QString:ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw1510.gcc'
& $sdktool find toolchains 'QString:ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw1510.g++'
& $sdktool find debuggers 'QString:Debugger.qt.tools.win64_mingw1510'
```

Proceed only if both 15.1 compiler entries and its debugger exist, and their
paths in **Preferences > Kits > Compilers/Debuggers** point to the installed
15.1 tools. Otherwise install those tools first. Close Qt Creator before the
next commands, so it cannot save its old settings over the repair.

Back up the complete installer settings outside the checkout, then replace
only the three discovered kit leaves. `addKeys` refuses existing keys, so the
corresponding `rmKeys` is necessary. Stop if either operation fails.

```powershell
$backup = Join-Path $env:USERPROFILE ('Qt-sdktool-backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
Copy-Item -LiteralPath $sdkSettings -Destination $backup -Recurse -ErrorAction Stop
$cKey = "$profile/PE.Profile.Data/PE.Profile.ToolChainsV3/C"
$cxxKey = "$profile/PE.Profile.Data/PE.Profile.ToolChainsV3/Cxx"
$debuggerKey = "$profile/PE.Profile.Data/Debugger.Information"
& $sdktool rmKeys profiles $cKey $cxxKey $debuggerKey
if ($LASTEXITCODE -ne 0) { throw "Kit repair stopped; backup: $backup" }
& $sdktool addKeys profiles `
    $cKey 'QString:ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw1510.gcc' `
    $cxxKey 'QString:ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw1510.g++' `
    $debuggerKey 'QString:Debugger.qt.tools.win64_mingw1510'
if ($LASTEXITCODE -ne 0) { throw "Kit repair incomplete; restore the settings backup: $backup" }
& $sdktool get profiles "$profile/PE.Profile.Id" "$profile/PE.Profile.Data"
```

Restart Qt Creator and verify the same standard kit now selects MinGW 15.1 for
C, C++ and debugging. If a build directory already contains a cache made with
the wrong compiler, choose a fresh short directory before configuring again.
An installer reinstall/update can rewrite its managed settings, so recheck
the kit if this happens. Keep this machine repair out of version control.

See the official [SDK Tool reference](https://doc.qt.io/qtcreator/creator-sdk-tool.html)
for `find`, `get`, `rmKeys`, `addKeys` and the `--sdkpath` option. For an installation
with a different settings layout, follow that reference instead of assuming
the example's Qt Online Installer paths.
