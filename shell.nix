# Development shell for the Mixeer companion app.
#
#   nix-shell
#   cmake -B build -G Ninja && cmake --build build
#   ctest --test-dir build --output-on-failure
#   ./build/src/app/mixeer-companion
{ pkgs ? import (import ./nix/nixpkgs.nix) { } }:

pkgs.mkShell {
  name = "mixeer-companion";

  packages = with pkgs; [
    cmake
    ninja
    pkg-config
    clang-tools          # clangd, clang-format

    qt6.qtbase           # Core (CBOR), Gui, Test
    qt6.qtdeclarative    # QML / Qt Quick
    qt6.qtserialport
    qt6.qtwayland

    libpulseaudio        # audio backend (Linux)
    pulseaudio           # private test server + pactl for tests/tst_pulse
  ];

  # Lets the Qt app find its QML modules and platform plugins when run
  # straight from the build tree.
  shellHook = ''
    export QT_PLUGIN_PATH="${pkgs.qt6.qtbase}/${pkgs.qt6.qtbase.qtPluginPrefix}:${pkgs.qt6.qtwayland}/${pkgs.qt6.qtbase.qtPluginPrefix}''${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
    export QML_IMPORT_PATH="${pkgs.qt6.qtdeclarative}/${pkgs.qt6.qtbase.qtQmlPrefix}''${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}"
    export QML2_IMPORT_PATH="$QML_IMPORT_PATH"
  '';
}
