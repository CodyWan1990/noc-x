#include "theme/builtin_palettes.h"

#include "theme/fixed_palette.h"

#include <array>
#include <string_view>

namespace noctalia::theme {

  namespace {

    constexpr FixedPaletteMode makeMode(const std::array<std::string_view, 38>& c) {
      return FixedPaletteMode{
          .palette =
              {hex(c[0]), hex(c[1]), hex(c[2]), hex(c[3]), hex(c[4]), hex(c[5]), hex(c[6]), hex(c[7]), hex(c[8]),
               hex(c[9]), hex(c[10]), hex(c[11]), hex(c[12]), hex(c[13]), hex(c[14]), hex(c[15])},
          .terminal = {
              .normal =
                  {hex(c[16]), hex(c[17]), hex(c[18]), hex(c[19]), hex(c[20]), hex(c[21]), hex(c[22]), hex(c[23])},
              .bright =
                  {hex(c[24]), hex(c[25]), hex(c[26]), hex(c[27]), hex(c[28]), hex(c[29]), hex(c[30]), hex(c[31])},
              .foreground = hex(c[32]),
              .background = hex(c[33]),
              .selectionFg = hex(c[34]),
              .selectionBg = hex(c[35]),
              .cursorText = hex(c[36]),
              .cursor = hex(c[37]),
          },
      };
    }

    constexpr std::array<BuiltinPalette, 11> kPalettes = {{
        {"Almost NES",
         makeMode({
             "#FF4646", "#090909", "#C8C8C8", "#101010", "#989898", "#090909", "#FF7070", "#120000",
             "#101010", "#EAEAEA", "#262626", "#B8B8B8", "#606060", "#000000", "#D0D0D0", "#101010",
             "#383838", "#FF4646", "#C8C8C8", "#E2E2E2", "#979797", "#FF7373", "#B0B0B0", "#EAEAEA",
             "#808080", "#FF6464", "#DADADA", "#F3F3F3", "#A5A5A5", "#FF9292", "#BFBFBF", "#FFFFFF",
             "#EAEAEA", "#101010", "#FFFFFF", "#9E1010", "#090909", "#FF4646",
         }),
         makeMode({
             "#B00000", "#FFFFFF", "#383838", "#FFFFFF", "#525252", "#FFFFFF", "#900000", "#FFFFFF",
             "#E4E4E4", "#141414", "#D0D0D0", "#484848", "#858585", "#000000", "#262626", "#FFFFFF",
             "#1C1C1C", "#B00000", "#494949", "#303030", "#606060", "#A53232", "#555555", "#626262",
             "#000000", "#910000", "#333333", "#202020", "#505050", "#861C1C", "#404040", "#141414",
             "#141414", "#E4E4E4", "#FFFFFF", "#B00000", "#FFFFFF", "#B00000",
         })},
        {"Ayu",
         makeMode({
             "#E6B450", "#0B0E14", "#AAD94C", "#0B0E14", "#39BAE6", "#0B0E14", "#D95757", "#0B0E14",
             "#0B0E14", "#D1D1C7", "#1e222a", "#8E959E", "#565B66", "#000000", "#39BAE6", "#0B0E14",
             "#11151c", "#ea6c73", "#7fd962", "#f9af4f", "#53bdfa", "#cda1fa", "#90e1c6", "#c7c7c7",
             "#686868", "#f07178", "#aad94c", "#ffb454", "#59c2ff", "#d2a6ff", "#95e6cb", "#ffffff",
             "#bfbdb6", "#0b0e14", "#0b0e14", "#409fff", "#0b0e14", "#e6b450",
         }),
         makeMode({
             "#FF8F40", "#F8F9FA", "#86B300", "#F8F9FA", "#55B4D4", "#F8F9FA", "#E65050", "#F8F9FA",
             "#F8F9FA", "#42474C", "#E4E6E9", "#6E757C", "#8A9199", "#F8F9FA", "#55B4D4", "#F8F9FA",
             "#000000", "#ea6c6d", "#6cbf43", "#eca944", "#3199e1", "#9e75c7", "#46ba94", "#bababa",
             "#686868", "#f07171", "#86b300", "#f2ae49", "#399ee6", "#a37acc", "#4cbf99", "#d1d1d1",
             "#42474C", "#f8f9fa", "#f8f9fa", "#035bd6", "#f8f9fa", "#ffaa33",
         })},
        {"Catppuccin",
         makeMode({
             "#cba6f7", "#11111b", "#fab387", "#11111b", "#94e2d5", "#11111b", "#f38ba8", "#11111b",
             "#1e1e2e", "#cdd6f4", "#313244", "#a3b4eb", "#4c4f69", "#11111b", "#94e2d5", "#11111b",
             "#45475a", "#f38ba8", "#a6e3a1", "#f9e2af", "#89b4fa", "#f5c2e7", "#94e2d5", "#a6adc8",
             "#585b70", "#f37799", "#89d88b", "#ebd391", "#74a8fc", "#f2aede", "#6bd7ca", "#bac2de",
             "#cdd6f4", "#1e1e2e", "#cdd6f4", "#585b70", "#1e1e2e", "#f5e0dc",
         }),
         makeMode({
             "#8839ef", "#eff1f5", "#fe640b", "#eff1f5", "#40a02b", "#eff1f5", "#d20f39", "#dce0e8",
             "#eff1f5", "#4c4f69", "#ccd0da", "#6c6f85", "#a5adcb", "#dce0e8", "#40a02b", "#eff1f5",
             "#bcc0cc", "#d20f39", "#40a02b", "#df8e1d", "#1e66f5", "#ea76cb", "#179299", "#5c5f77",
             "#acb0be", "#d20f39", "#40a02b", "#df8e1d", "#1e66f5", "#ea76cb", "#179299", "#6c6f85",
             "#4c4f69", "#eff1f5", "#eff1f5", "#dc8a78", "#eff1f5", "#dc8a78",
         })},
        {"Dracula",
         makeMode({
             "#bd93f9", "#282A36", "#ff79c6", "#4e1d32", "#8be9fd", "#003543", "#FF5555", "#282A36",
             "#282A36", "#F8F8F2", "#44475A", "#d6d8e0", "#5a5e77", "#282A36", "#8be9fd", "#003543",
             "#21222c", "#ff5555", "#50fa7b", "#f1fa8c", "#bd93f9", "#ff79c6", "#8be9fd", "#f8f8f2",
             "#6272a4", "#ff6e6e", "#69ff94", "#ffffa5", "#d6acff", "#ff92df", "#a4ffff", "#ffffff",
             "#f8f8f2", "#282a36", "#ffffff", "#44475a", "#282a36", "#f8f8f2",
         }),
         makeMode({
             "#8332f4", "#ffffff", "#ff1399", "#ffffff", "#0398b9", "#ffffff", "#FF5555", "#282A36",
             "#f8f8f2", "#282a36", "#e6e6ea", "#44475a", "#cacad3", "#d6d8e0", "#0398b9", "#ffffff",
             "#f8f8f2", "#ff5555", "#50fa7b", "#f1fa8c", "#bd93f9", "#ff79c6", "#8be9fd", "#282a36",
             "#6272a4", "#ff6e6e", "#69ff94", "#ffffa5", "#d6acff", "#ff92df", "#a4ffff", "#000000",
             "#282a36", "#ffffff", "#ffffff", "#6272a4", "#ffffff", "#282a36",
         })},
        {"Eldritch",
         makeMode({
             "#37f499", "#171928", "#04d1f9", "#171928", "#a48cf2", "#171928", "#f16c75", "#171928",
             "#212337", "#ebfafa", "#292e42", "#ABB4DA", "#3b4261", "#414868", "#a48cf2", "#171928",
             "#21222c", "#f9515d", "#37f499", "#e9f941", "#9071f4", "#f265b5", "#04d1f9", "#ebfafa",
             "#7081d0", "#f16c75", "#69F8B3", "#f1fc79", "#a48cf2", "#FD92CE", "#66e4fd", "#ffffff",
             "#ebfafa", "#212337", "#ebfafa", "#bf4f8e", "#37f499", "#f8f8f2",
         }),
         makeMode({
             "#fb5bb6", "#1e2029", "#0ad6ff", "#1e2029", "#8a69f7", "#1e2029", "#fb5b66", "#1e2029",
             "#f0f3f4", "#1e2029", "#d5d9db", "#1e2029", "#c9cbcd", "#e2e6e8", "#8a69f7", "#1e2029",
             "#d5d9db", "#a03040", "#1a9960", "#b3a010", "#2a3590", "#8a2070", "#007a99", "#1e2029",
             "#c9cbcd", "#fb5b66", "#38ff9F", "#fff952", "#5b73dc", "#fb5bb6", "#0ad6ff", "#1e2029",
             "#1e2029", "#f0f3f4", "#1e2029", "#8a69f7", "#1e2029", "#38ff9F",
         })},
        {"Gruvbox",
         makeMode({
             "#b8bb26", "#282828", "#fabd2F", "#282828", "#83a598", "#282828", "#fb4934", "#282828",
             "#282828", "#fbf1c7", "#3c3836", "#ebdbb2", "#57514e", "#282828", "#83a598", "#282828",
             "#282828", "#cc241d", "#98971a", "#d79921", "#458588", "#b16286", "#689d6a", "#a89984",
             "#928374", "#fb4934", "#b8bb26", "#fabd2F", "#83a598", "#d3869b", "#8ec07c", "#ebdbb2",
             "#ebdbb2", "#282828", "#ebdbb2", "#665c54", "#282828", "#ebdbb2",
         }),
         makeMode({
             "#98971a", "#fbf1c7", "#d79921", "#fbf1c7", "#458588", "#fbf1c7", "#cc241d", "#fbf1c7",
             "#fbf1c7", "#3c3836", "#ebdbb2", "#7c6f64", "#bdae93", "#d5c4a1", "#458588", "#fbf1c7",
             "#fbf1c7", "#cc241d", "#98971a", "#d79921", "#458588", "#b16286", "#689d6a", "#7c6f64",
             "#928374", "#9d0006", "#79740e", "#b57614", "#076678", "#8f3f71", "#427b58", "#3c3836",
             "#3c3836", "#fbf1c7", "#fbf1c7", "#3c3836", "#625e5c", "#3c3836",
         })},
        {"Kanagawa",
         makeMode({
             "#76946a", "#1f1f28", "#c0a36e", "#1f1f28", "#7e9cd8", "#1f1f28", "#c34043", "#1f1f28",
             "#1f1f28", "#c8c093", "#2a2a37", "#717c7c", "#363646", "#1f1f28", "#7e9cd8", "#1f1f28",
             "#090618", "#c34043", "#76946a", "#c0a36e", "#7e9cd8", "#957fb8", "#6a9589", "#c8c093",
             "#727169", "#e82424", "#98bb6c", "#e6c384", "#7fb4ca", "#938aa9", "#7aa89F", "#dcd7ba",
             "#dcd7ba", "#1f1f28", "#c8c093", "#2d4f67", "#1f1f28", "#c8c093",
         }),
         makeMode({
             "#6f894e", "#f2ecbc", "#77713F", "#f2ecbc", "#4d699b", "#f2ecbc", "#c84053", "#f2ecbc",
             "#f2ecbc", "#545464", "#e5ddb0", "#8a8980", "#cfc49c", "#f2ecbc", "#4d699b", "#f2ecbc",
             "#1F1F28", "#c84053", "#6f894e", "#77713F", "#4d699b", "#b35b79", "#597b75", "#545464",
             "#8a8980", "#d7474b", "#6e915F", "#836f4a", "#6693bf", "#624c83", "#5e857a", "#43436c",
             "#545464", "#f2ecbc", "#f2ecbc", "#c9cbd1", "#f2ecbc", "#43436c",
         })},
        {"Noctalia",
         makeMode({
             "#f7e9a8", "#302c1e", "#b3b8ed", "#252740", "#a0ddc0", "#1d3029", "#ed8296", "#3b2029",
             "#15162e", "#ece9f4", "#20213d", "#a5a7c6", "#3e4166", "#0b0c1b", "#a0ddc0", "#1d3029",
             "#292b49", "#e78b9d", "#a5d19c", "#f3e09d", "#a3b6eb", "#c3a4dd", "#96d2cc", "#dbd9e8",
             "#8589ac", "#f3a0b0", "#b8e1b1", "#faebb4", "#b9c8f5", "#d5b8ec", "#ade3dc", "#f5f1fa",
             "#ece9f4", "#15162e", "#f5f1fa", "#42476c", "#15162e", "#f7e9a8",
         }),
         makeMode({
             "#5058b1", "#f0eff7", "#555e88", "#f0eff7", "#3b4168", "#fff0bd", "#a53c59", "#f0eff7",
             "#dcddea", "#292b45", "#cfd2e4", "#414765", "#a4aac9", "#333652", "#3b4168", "#fff0bd",
             "#292b45", "#a53c59", "#39683a", "#755a1d", "#4c59a3", "#805085", "#286966", "#4c5272",
             "#555d82", "#992c4b", "#28592d", "#695016", "#414d94", "#70437a", "#1e5b58", "#20223a",
             "#292b45", "#dcddea", "#292b45", "#c3c8e5", "#f0eff7", "#5058b1",
         })},
        {"Nord",
         makeMode({
             "#8fbcbb", "#2e3440", "#88c0d0", "#2e3440", "#5e81ac", "#2e3440", "#bf616a", "#2e3440",
             "#2e3440", "#eceff4", "#3b4252", "#d8dee9", "#505a70", "#2e3440", "#5e81ac", "#2e3440",
             "#3b4252", "#bf616a", "#a3be8c", "#ebcb8b", "#81a1c1", "#b48ead", "#88c0d0", "#e5e9f0",
             "#596377", "#bf616a", "#a3be8c", "#ebcb8b", "#81a1c1", "#b48ead", "#8fbcbb", "#eceff4",
             "#d8dee9", "#2e3440", "#4c566a", "#eceff4", "#282828", "#eceff4",
         }),
         makeMode({
             "#5e81ac", "#eceff4", "#64adc2", "#eceff4", "#6fa9a8", "#eceff4", "#bf616a", "#eceff4",
             "#eceff4", "#2e3440", "#e5e9f0", "#4c566a", "#c5cedd", "#d8dee9", "#6fa9a8", "#eceff4",
             "#3b4252", "#bf616a", "#96b17F", "#c5a565", "#81a1c1", "#b48ead", "#7bb3c3", "#a5abb6",
             "#4c566a", "#bf616a", "#96b17F", "#c5a565", "#81a1c1", "#b48ead", "#82afae", "#eceff4",
             "#414858", "#eceff4", "#4c556a", "#d8dee9", "#3b4252", "#7bb3c3",
         })},
        {"Rosé Pine",
         makeMode({
             "#ebbcba", "#191724", "#9ccfd8", "#191724", "#31748F", "#e0def4", "#eb6f92", "#191724",
             "#191724", "#e0def4", "#26233a", "#908caa", "#403d52", "#191724", "#524f67", "#e0def4",
             "#26233a", "#eb6f92", "#31748F", "#f6c177", "#9ccfd8", "#c4a7e7", "#ebbcba", "#e0def4",
             "#6e6a86", "#eb6f92", "#31748F", "#f6c177", "#9ccfd8", "#c4a7e7", "#ebbcba", "#e0def4",
             "#e0def4", "#191724", "#e0def4", "#403d52", "#191724", "#e0def4",
         }),
         makeMode({
             "#d7827e", "#faf4ed", "#56949F", "#faf4ed", "#286983", "#faf4ed", "#b4637a", "#faf4ed",
             "#fffaf3", "#575279", "#f2e9e1", "#797593", "#dfdad9", "#faf4ed", "#cecacd", "#575279",
             "#f2e9e1", "#b4637a", "#286983", "#ea9d34", "#56949F", "#907aa9", "#d7827e", "#575279",
             "#9893a5", "#b4637a", "#286983", "#ea9d34", "#56949F", "#907aa9", "#d7827e", "#575279",
             "#575279", "#faf4ed", "#575279", "#dfdad9", "#faf4ed", "#575279",
         })},
        {"Tokyo-Night",
         makeMode({
             "#7aa2f7", "#16161e", "#bb9af7", "#16161e", "#9ece6a", "#16161e", "#f7768e", "#16161e",
             "#1a1b26", "#c0caf5", "#24283b", "#9aa5ce", "#353D57", "#15161e", "#9ece6a", "#16161e",
             "#15161e", "#f7768e", "#9ece6a", "#e0af68", "#7aa2f7", "#bb9af7", "#7dcfff", "#a9b1d6",
             "#414868", "#f7768e", "#9ece6a", "#e0af68", "#7aa2f7", "#bb9af7", "#7dcfff", "#c0caf5",
             "#c0caf5", "#1a1b26", "#c0caf5", "#283457", "#1a1b26", "#c0caf5",
         }),
         makeMode({
             "#2e7de9", "#e1e2e7", "#9854f1", "#e1e2e7", "#587539", "#e1e2e7", "#f52a65", "#e1e2e7",
             "#e1e2e7", "#3760bf", "#d0d5e3", "#6172b0", "#b4b5b9", "#a8aecb", "#587539", "#e1e2e7",
             "#e9e9ed", "#f52a65", "#587539", "#8c6c3e", "#2e7de9", "#9854f1", "#007197", "#6172b0",
             "#a1a6c5", "#f52a65", "#587539", "#8c6c3e", "#2e7de9", "#9854f1", "#007197", "#3760bf",
             "#3760bf", "#e1e2e7", "#3760bf", "#99a7df", "#e1e2e7", "#3760bf",
         })},
    }};

  } // namespace

  std::span<const BuiltinPalette> builtinPalettes() { return kPalettes; }

  const BuiltinPalette* findBuiltinPalette(std::string_view name) {
    for (const auto& palette : kPalettes) {
      if (palette.name == name) {
        return &palette;
      }
    }
    return nullptr;
  }

  GeneratedPalette expandBuiltinPalette(const BuiltinPalette& palette) {
    auto generated = expandFixedPalettes(palette.dark.palette, palette.light.palette);
    applyTerminalPalette(generated.dark, palette.dark.terminal);
    applyTerminalPalette(generated.light, palette.light.terminal);
    return generated;
  }

} // namespace noctalia::theme
