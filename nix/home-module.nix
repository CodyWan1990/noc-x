{
  config,
  pkgs,
  lib,
  ...
}:
let
  cfg = config.programs.noc-x;
  jsonFormat = pkgs.formats.json { };
  tomlFormat = pkgs.formats.toml { };

  finalPackage =
    if cfg.package == null || cfg.extraPackages == [ ] then
      cfg.package
    else
      pkgs.symlinkJoin {
        name = "${cfg.package.name}-wrapped";
        paths = [ cfg.package ];
        nativeBuildInputs = [ pkgs.makeWrapper ];
        postBuild = ''
          wrapProgram $out/bin/noc-x \
            --prefix PATH : ${lib.makeBinPath cfg.extraPackages}
        '';
        meta = cfg.package.meta;
      };

  generateConfig =
    format: name: value:
    if lib.isString value then
      pkgs.writeText name value
    else if builtins.isPath value || lib.isStorePath value then
      value
    else
      format.generate name value;

  generateToml = generateConfig tomlFormat;
  generateJson = generateConfig jsonFormat;
in
{
  imports = [
    (lib.mkRenamedOptionModule
      [ "programs" "noc-x" "validateConfig" ]
      [ "programs" "noc-x" "checkConfig" ]
    )
  ];

  options.programs.noc-x = {
    enable = lib.mkEnableOption "Noc-X, an X11 shell for bspwm";

    systemd.enable = lib.mkEnableOption "a systemd user service for Noc-X";

    package = lib.mkOption {
      type = lib.types.nullOr lib.types.package;
      default = null;
      description = "The Noc-X package to use.";
    };

    extraPackages = lib.mkOption {
      type = lib.types.listOf lib.types.package;
      default = [ ];
      example = lib.literalExpression "[ pkgs.xrandr pkgs.sxhkd ]";
      description = ''
        Packages added to Noc-X's PATH, for example commands used by plugins.
        The module wraps the selected package without rebuilding Noc-X.
        Requires programs.noc-x.package to be non-null.
      '';
    };

    checkConfig = lib.mkOption {
      type = lib.types.bool;
      default = true;
      description = "Validate the configuration file at build time.";
    };

    settings = lib.mkOption {
      type =
        with lib.types;
        oneOf [
          tomlFormat.type
          str
          path
        ];
      default = { };
      description = ''
        Supply the defaults for `$XDG_CONFIG_HOME/noc-x/config.toml` as a Nix
        attribute set, a TOML string, or a path to a TOML file.

        See <https://github.com/CodyWan1990/noc-x/blob/main/example.toml> for more information and examples.

        Changes made in Settings take precedence at runtime.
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

    customPalettes = lib.mkOption {
      type =
        with lib.types;
        attrsOf (oneOf [
          jsonFormat.type
          str
          path
        ]);
      default = { };
      description = ''
        Custom color palettes written to `$XDG_CONFIG_HOME/noc-x/palettes/`.

        See <https://github.com/CodyWan1990/noc-x/blob/main/docs/user/theming/palette.mdx#palette-json>.
      '';
    };
  };

  config = lib.mkIf cfg.enable {
    systemd.user.services.noc-x = lib.mkIf cfg.systemd.enable {
      Unit = {
        Description = "Noc-X desktop shell for X11";
        Documentation = "https://github.com/CodyWan1990/noc-x";
        PartOf = [ "graphical-session.target" ];
        Before = [ "graphical-session.target" ];
        X-Restart-Triggers =
          lib.optional (cfg.settings != { }) "${config.xdg.configFile."noc-x/config.toml".source}"
          ++ lib.mapAttrsToList (
            name: _: "${config.xdg.configFile."noc-x/palettes/${name}.json".source}"
          ) cfg.customPalettes;
      };

      Service = {
        Type = "notify";
        ExecStart = lib.getExe finalPackage;
        Restart = "on-failure";
      };

      Install.WantedBy = [ "graphical-session.target" ];
    };

    home.packages = lib.optional (finalPackage != null) finalPackage;

    xdg = {
      configFile = lib.mkMerge [
        (lib.mkIf (cfg.settings != { }) {
          "noc-x/config.toml".source =
            let
              rawConfig = generateToml "config.toml" cfg.settings;
            in
            if cfg.checkConfig && cfg.package != null then
              pkgs.runCommand "noc-x-config.toml" { } ''
                ${lib.getExe finalPackage} config validate ${rawConfig}
                cp ${rawConfig} $out
              ''
            else
              rawConfig;
        })
        (lib.mapAttrs' (
          name: palette:
          lib.nameValuePair "noc-x/palettes/${name}.json" {
            source = generateJson "${name}-palette.json" palette;
          }
        ) cfg.customPalettes)
      ];
    };

    assertions = [
      {
        assertion = cfg.extraPackages == [ ] || cfg.package != null;
        message = "programs.noc-x.package cannot be null when programs.noc-x.extraPackages is non-empty";
      }
      {
        assertion = !cfg.systemd.enable || cfg.package != null;
        message = "programs.noc-x.package cannot be null when programs.noc-x.systemd.enable is true";
      }
    ];
  };

  _class = "homeManager";
}
