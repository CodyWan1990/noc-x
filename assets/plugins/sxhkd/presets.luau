local home = noctalia.getenv("HOME")
local msg = home and noctalia.fileExists(home .. "/.local/bin/noc-x") and '"$HOME/.local/bin/noc-x" msg ' or "noc-x msg "
local presets = {
    {"Windows", "Close window", "bspc node -c"},
    {"Windows", "Focus windows by direction", "bspc node -f {west,south,north,east}", "super + {Left,Down,Up,Right}"},
    {"Windows", "Swap windows by direction", "bspc node -s {west,south,north,east}", "super + shift + {Left,Down,Up,Right}"},
    {"Windows", "Move window by direction", "bspc node -n {west,south,north,east} --follow", "super + shift + {Left,Down,Up,Right}"},
    {"Windows", "Focus last window", "bspc node -f last.window.!hidden"},
    {"Windows", "Focus next window", "bspc node -f next.local.window.!hidden"},
    {"Windows", "Focus previous window", "bspc node -f prev.local.window.!hidden"},
    {"Windows", "Toggle floating window", "bspc node -t '~floating'"},
    {"Windows", "Toggle fullscreen", "bspc node -t '~fullscreen'"},
    {"Windows", "Toggle monocle layout", "bspc desktop -l next"},
    {"Windows", "Balance window sizes", "bspc node -B"},
    {"Windows", "Resize window left", "bspc node -z right -10 0 || bspc node -z left -10 0"},
    {"Windows", "Resize window right", "bspc node -z right 10 0 || bspc node -z left 10 0"},
    {"Windows", "Resize window up", "bspc node -z top 0 -10 || bspc node -z bottom 0 -10"},
    {"Windows", "Resize window down", "bspc node -z top 0 10 || bspc node -z bottom 0 10"},
    {"Windows", "Cancel split preselection", "bspc node -p cancel"},
    {"Workspaces", "Switch to last workspace", "bspc desktop -f last"},
    {"Workspaces", "Switch to next workspace", "bspc desktop -f next.local"},
    {"Workspaces", "Switch to previous workspace", "bspc desktop -f prev.local"},
    {"Session", "Restart bspwm", "bspc wm -r"},
    {"Session", "Log out of bspwm", "bspc quit"},
    {"noc-x", "Open app launcher", msg .. "panel-toggle launcher"},
    {"noc-x", "Open Settings", msg .. "settings-toggle"},
    {"noc-x", "Show clipboard history", msg .. "panel-toggle clipboard"},
    {"noc-x", "Choose wallpaper", msg .. "panel-toggle wallpaper"},
    {"noc-x", "Open power menu", msg .. "panel-toggle session"},
    {"noc-x", "Switch windows", msg .. "window-switcher hold"},
    {"noc-x", "Choose theme", msg .. "settings-open appearance"},
    {"noc-x", "Open copied images", msg .. "panel-toggle clipboard images"},
    {"noc-x", "Capture region", msg .. "screenshot-region"},
    {"noc-x", "Capture focused window", msg .. "screenshot-window"},
    {"noc-x", "Capture monitor", msg .. "screenshot-fullscreen"},
    {"noc-x", "Annotate screen", msg .. "screenshot-annotate"},
    {"noc-x", "Edit keyboard shortcuts", msg .. "panel-toggle x11/sxhkd:settings"},
    {"noc-x", "Configure displays", msg .. "panel-toggle x11/displays:settings"},
    {"noc-x", "Lock session", msg .. "session lock"},
}

for _, pair in ipairs({{"west", "left"}, {"south", "down"}, {"north", "up"}, {"east", "right"}}) do
    local direction, label = unpack(pair)
    for _, action in ipairs({
        {"Windows", "Focus window ", "node -f "}, {"Windows", "Swap window ", "node -s "},
        {"Windows", "Move window ", "node -n "}, {"Windows", "Preselect split ", "node -p "},
        {"Monitors", "Focus monitor ", "monitor -f "}, {"Monitors", "Move window to monitor ", "node -m "},
        {"Monitors", "Move workspace to monitor ", "desktop -m "},
    }) do
        local follow = string.find(action[2], "Move") and " --follow" or ""
        table.insert(presets, {action[1], action[2] .. label, "bspc " .. action[3] .. direction .. follow})
    end
end
for n = 1, 9 do
    table.insert(presets, {"Workspaces", "Switch to workspace " .. n, "bspc desktop -f '^" .. n .. "'"})
    table.insert(presets, {"Workspaces", "Move window to workspace " .. n, "bspc node -d '^" .. n .. "'"})
end
return presets
