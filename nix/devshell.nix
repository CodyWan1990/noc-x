{
  pkgs,
  noc-x,
}:
pkgs.mkShell {
  inputsFrom = [ noc-x ];

  nativeBuildInputs = with pkgs; [
    # Workflow & Hooks
    just
    lefthook

    # Build tools invoked directly by just recipes
    meson
    ninja
    pkg-config

    # Formatting (required by justfile)
    llvmPackages_23.clang-tools
    llvmPackages_23.libclang
    gnugrep
    gnused
    findutils
    nodejs
    python3

    # Debugging
    gdb
  ];

  shellHook = ''
    # Point to local assets so binaries find resources without installation
    export NOCTALIA_APP_ASSETS_DIR="$PWD/assets"
    export NOCTALIA_LIBRARY_ASSETS_DIR="$PWD/lib/assets"

    echo " Noc-X dev-shell | 'just --list' to see available tasks"
  '';
}
