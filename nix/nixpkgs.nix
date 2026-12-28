# Pinned nixpkgs, so local shells and CI use the same toolchain versions.
#
# To update: pick a commit (e.g. the newest of nixos-unstable), then
#   nix-prefetch-url --unpack https://github.com/NixOS/nixpkgs/archive/<rev>.tar.gz
# and put both values here.
let
  rev = "23bf3288d87fd6d46b0f2ef6e7050b770839f5d6"; # nixos-unstable, 2026-12-16
in
builtins.fetchTarball {
  url = "https://github.com/NixOS/nixpkgs/archive/${rev}.tar.gz";
  sha256 = "0cggrqwjrvj94v1wdg914z9qcs055ikcm8wygdiv11gxyrvbh59p";
}
