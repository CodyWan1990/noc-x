{
  config,
  pkgs,
  lib,
  ...
}:
let
  inherit (lib.modules) mkIf;
  inherit (lib.options) mkEnableOption mkOption;
  inherit (lib.attrsets) mapAttrs mapAttrs' attrValues;
  inherit (lib.lists) optional;

  cfg = config.programs.noc-x;
  toml = pkgs.formats.toml { };
  json = pkgs.formats.json { };

  configToml =
    let
      rawConfig = toml.generate "config.toml" cfg.settings;
    in
    if cfg.package != null && cfg.validateConfig then
      pkgs.runCommand "noc-x-config" { } ''
        ${lib.getExe cfg.package} config validate ${rawConfig}
        cp ${rawConfig} $out
      ''
    else
      rawConfig;

  paletteFiles = mapAttrs (
    name: palette: json.generate "${name}-palette.json" palette
  ) cfg.customPalettes;
in
{
  options.programs.noc-x = {
    enable = mkEnableOption "Noc-X, an X11 shell for bspwm";

    systemd = {
      enable = mkEnableOption "a systemd user service for Noc-X";

      target = mkOption {
        type = lib.types.str;
        default = "graphical-session.target";
        example = "bspwm-session.target";
        description = "The systemd target for the Noc-X service.";
      };
    };

    package = mkOption {
      type = lib.types.nullOr lib.types.package;
      default = null;
      description = "The Noc-X package to use.";
    };

    validateConfig = mkOption {
      type = lib.types.bool;
      default = true;
      description = "Validate the configuration file at build time.";
    };

    settings = mkOption {
      type = toml.type;
      default = { };
      description = ''
        Configuration written to {file}`$XDG_CONFIG_HOME/noc-x/config.toml`.
        See <https://github.com/CodyWan1990/noc-x/blob/main/example.toml> for more information and examples.
      '';
      example = lib.literalExpression ''
        shell = {
          font_family = "JetBrainsMono Nerd Font";
          settings_show_advanced = true;
        };

        theme = {
          mode = "dark";
          source = "builtin";
          builtin = "Almost NES";
        };
      '';
    };

    customPalettes = mkOption {
      type = json.type;
      default = { };
      description = ''
        Custom color palettes written to {file}`$XDG_CONFIG_HOME/noc-x/palettes/<name>.json`.
        See <https://github.com/CodyWan1990/noc-x/blob/main/docs/user/theming/palette.mdx#palette-json> for more information.
      '';
      example = lib.literalExpression ''
        cherry-blossom = {
          dark = {
            mPrimary = "#F2C1D4";
            mOnPrimary = "#2A1B21";
            mSecondary = "#FFD6E2";
            ...
          };
        };
      '';
    };
  };

  config = mkIf cfg.enable {
    packages = optional (cfg.package != null) cfg.package;

    systemd.services.noc-x = mkIf (cfg.systemd.enable) {
      description = "Noc-X desktop shell for X11";
      documentation = [ "https://github.com/CodyWan1990/noc-x" ];
      partOf = [ cfg.systemd.target ];
      before = [ cfg.systemd.target ];
      wantedBy = [ cfg.systemd.target ];
      # without this the service will have the default
      # Environment="PATH=coreutils:…", clobbering the PATH that the DE
      # imported into the user manager.
      enableDefaultPath = false;
      restartTriggers = [
        cfg.package
      ]
      ++ optional (cfg.settings != { }) configToml
      ++ attrValues paletteFiles;
      serviceConfig = {
        Type = "notify";
        ExecStart = lib.getExe cfg.package;
        Restart = "on-failure";
      };
    };

    xdg.config.files = lib.mkMerge [
      (mkIf (cfg.settings != { }) {
        "noc-x/config.toml".source = configToml;
      })
      (mapAttrs' (
        name: source: lib.nameValuePair "noc-x/palettes/${name}.json" { inherit source; }
      ) paletteFiles)
    ];

    assertions = [
      {
        assertion = !cfg.systemd.enable || cfg.package != null;
        message = "programs.noc-x.package cannot be null when programs.noc-x.systemd.enable is true";
      }
    ];
  };

  _class = "hjem";
}
