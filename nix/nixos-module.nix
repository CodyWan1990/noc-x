{
  config,
  lib,
  ...
}:
let
  cfg = config.programs.noc-x;
in
{
  options.programs.noc-x = {
    enable = lib.mkEnableOption "Noc-X, an X11 shell for bspwm";

    package = lib.mkOption {
      type = lib.types.nullOr lib.types.package;
      default = null;
      description = "The Noc-X package to install.";
    };

    systemd = {
      enable = lib.mkEnableOption "a systemd user service for Noc-X";

      target = lib.mkOption {
        type = lib.types.str;
        default = "graphical-session.target";
        example = "bspwm-session.target";
        description = "The systemd user target for the Noc-X service.";
      };
    };

    recommendedServices.enable = lib.mkEnableOption ''
      NixOS services used by Noc-X integrations, including NetworkManager,
      Bluetooth, UPower, and a power profile service.
    '';
  };

  config = lib.mkIf cfg.enable (
    lib.mkMerge [
      {
        hardware.graphics.enable = lib.mkDefault true;

        environment.systemPackages = lib.optional (cfg.package != null) cfg.package;

        systemd.user.services.noc-x = lib.mkIf cfg.systemd.enable {
          description = "Noc-X desktop shell for X11";
          documentation = [ "https://github.com/CodyWan1990/noc-x" ];
          partOf = [ cfg.systemd.target ];
          before = [ cfg.systemd.target ];
          wantedBy = [ cfg.systemd.target ];
          restartTriggers = [ cfg.package ];

          environment.PATH = lib.mkForce null;

          serviceConfig = {
            Type = "notify";
            ExecStart = lib.getExe cfg.package;
            Restart = "on-failure";
          };
        };

        assertions = [
          {
            assertion = !cfg.systemd.enable || cfg.package != null;
            message = "programs.noc-x.package cannot be null when programs.noc-x.systemd.enable is true";
          }
        ];
      }

      (lib.mkIf cfg.recommendedServices.enable {
        networking.networkmanager.enable = lib.mkDefault true;
        hardware.bluetooth.enable = lib.mkDefault true;
        services.upower.enable = lib.mkDefault true;
        services.power-profiles-daemon.enable = lib.mkIf (!config.services.tuned.enable) (
          lib.mkDefault true
        );
      })
    ]
  );
}
