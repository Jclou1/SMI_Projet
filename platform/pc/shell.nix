# Dev shell for the PC (SDL2) build: provides gcc, pkg-config and SDL2.
# Usage: nix-shell platform/pc/shell.nix  (or just `just pc-build`)
{ pkgs ? import <nixpkgs> {} }:
pkgs.mkShell {
  packages = with pkgs; [
    gcc
    pkg-config
    SDL2
  ];
}
