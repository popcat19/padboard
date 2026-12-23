# Purpose: Provide Wayland development files, native checks and a JVM on NixOS.
{
  pkgs ? import <nixpkgs> { },
}:
pkgs.mkShell {
  nativeBuildInputs = with pkgs; [
    pkg-config
    wayland-scanner
    python3
    jdk21
    shellcheck
    shfmt
    clang-tools
    black
  ];
  buildInputs = with pkgs; [
    wayland
    wayland-protocols
    libxkbcommon
    cairo
  ];
}
