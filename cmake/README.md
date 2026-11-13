# CMake support

Open the root `CMakeLists.txt` in Qt Creator and choose the standard installed
**Desktop Qt 6.12.0** kit. The kit supplies Qt, the compiler and build tools;
the shared project settings propose `build/qt612-Debug` or `build/qt612-Release`.
No custom kit or presets file is required. See [Qt Creator setup](QtCreator.md)
if the installer registered a compiler that does not match this Qt build.

## Optional command-line presets

`CMakePresets.example.json` is a template for a command-line environment that
already has CMake, Ninja, the matching C++ compiler and Qt configured. It does
not discover a Qt Creator kit or configure the machine's tool paths.

If there is no root `CMakeUserPresets.json`, create one from the template:

```powershell
Copy-Item cmake/CMakePresets.example.json CMakeUserPresets.json
cmake --preset debug
cmake --build --preset debug
```

If Qt is not discoverable, pass its installation prefix with
`-DCMAKE_PREFIX_PATH=<Qt installation prefix>` on the configure command. The
compiler and Ninja must still be available in that command's environment.

The template provides `debug`, `release` and `verify`. `verify` enables checks;
`ctest --preset verify` runs the registered subset, while `tests/run_all.py`
runs the full suite. User presets are local and ignored by Git. Merge with an
existing user presets file rather than replacing it.

Do not copy the template for the default Qt Creator workflow: Creator imports
visible presets before kit selection and creates separate preset kits. Those
presets need their own complete toolchain environment; they do not inherit the
Qt desktop kit selected later. Keep the ordinary Creator workflow kit-based.
