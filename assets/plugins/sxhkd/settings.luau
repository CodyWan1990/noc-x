local presets = require("./presets.luau")
local actions, labels = {"Custom command"}, {}
for _, preset in ipairs(presets) do
    table.insert(actions, preset[2])
    labels[preset[3]] = preset[2]
    local message = string.match(preset[3], " msg (.+)$")
    if message then labels["noc-x msg " .. message] = preset[2] end
end

local state, draft, message, search = nil, nil, "", ""
local busy, confirm, generation = false, false, 0
local compact = false
local apps, collapsed, unbound = nil, {}, false
local render

local function run(action, ...)
    if busy then return end
    local argv = {"python3", noctalia.pluginDir() .. "/key_editor.py", action, ...}
    busy, message = true, action == "capture" and "Press a shortcut or Escape to cancel." or "Working…"
    render()
    local function finished(result)
        busy = false
        local data = noctalia.json.decode(result.stdout or "")
        if not data or data.error then
            message = data and data.error or "Failed to run the shortcut editor."
        elseif data.apps then
            apps, message = data.apps, ""
        elseif data.chord or data.cancelled then
            if data.chord then draft.keys = data.chord end
            message = ""
        else
            state, draft, confirm = data, nil, false
            if action == "save" then unbound, search = false, "" end
            message = action == "list" and "" or (action == "reload" and "Reloaded sxhkd" or "Saved. Reload sxhkd to activate changes.")
        end
        generation += 1
        render()
    end
    if not noctalia.runAsync(argv, finished, 15000) then finished({}) end
end

local function button(text, fn, variant, enabled)
    return ui.button({text = text, enabled = not busy and enabled ~= false, variant = variant or "outline", onClick = fn})
end

local function row(items)
    return ui.row({align = "center", gap = 10}, items)
end

local function edit(binding)
    apps = nil
    draft = table.clone(binding)
    confirm, message = false, ""
    generation += 1
    render()
end

local function titleFor(b)
    local action = labels[b.command] or (b.title ~= "" and b.title)
    if b.label ~= "" then
        return b.label, b.member and (action or b.command) or nil
    end
    if b.comment and not b.category and not b.member and not b.directional then return b.comment end
    if action then return action end
    if b.comment then return b.comment, b.member and b.command or nil end
    local program = string.match(b.command, "^([%w_%.%-]+)%s")
    return program and "Run " .. program or "Custom command", b.command
end

local keyNames = {
    super = "Super", shift = "Shift", control = "Ctrl", ctrl = "Ctrl", alt = "Alt",
    Return = "Enter", Escape = "Esc", space = "Space", BackSpace = "Backspace",
    Left = "←", Right = "→", Up = "↑", Down = "↓",
    XF86AudioRaiseVolume = "Volume up", XF86AudioLowerVolume = "Volume down",
    XF86AudioMute = "Mute", XF86AudioMicMute = "Mic mute", XF86AudioPlay = "Play / Pause",
    XF86AudioNext = "Next track", XF86AudioPrev = "Previous track",
    XF86MonBrightnessUp = "Brightness up", XF86MonBrightnessDown = "Brightness down",
}

local function keyName(key)
    return keyNames[key] or (#key == 1 and string.upper(key) or key)
end

local function keyParts(keys)
    local parts = string.split(keys, "+")
    if #parts > 4 or string.find(keys, "[;:]") or string.find(keys, "{[^}]*%+") then
        return nil
    end
    for i, part in ipairs(parts) do
        local key = string.match(part, "^%s*(.-)%s*$")
        local flags, name = string.match(key, "^([~@]*)(.*)$")
        local choices = string.match(name, "^{(.-)}$")
        if choices then
            local alternatives = string.split(choices, ",")
            for j, option in ipairs(alternatives) do alternatives[j] = keyName(option) end
            name = table.concat(alternatives, "  ")
        else
            name = keyName(name)
        end
        if string.find(flags, "@") then name ..= " on release" end
        if string.find(flags, "~") then name = "~" .. name end
        parts[i] = name
    end
    return parts
end

local function keycaps(keys, parts)
    if not parts then
        return ui.label({text = keys, fontSize = 13, color = "on_surface_variant", maxLines = 2, maxWidth = 260})
    end
    local caps = {}
    for i, name in ipairs(parts) do
        if i > 1 then table.insert(caps, ui.label({text = "+", fontSize = 12, color = "on_surface_variant"})) end
        table.insert(caps, ui.column({paddingH = 9, paddingV = 5, minWidth = 28, align = "center",
            radius = 6, fill = "surface_container_highest", border = "outline_variant", borderWidth = 1}, {
            ui.label({text = name, fontSize = 13, fontWeight = "semibold", color = "on_surface", maxWidth = 150, maxLines = 2}),
        }))
    end
    return ui.row({align = "center", gap = 5}, caps)
end

local function shortcutRow(b, title, subtitle, parts, first)
    local details = {ui.label({text = title, fontSize = 15, fontWeight = "semibold", maxLines = 2})}
    if subtitle and subtitle ~= title then
        table.insert(details, ui.label({text = subtitle, fontSize = 13, color = "on_surface_variant", maxLines = 2}))
    end
    local fields = {ui.column({flexGrow = 1, gap = 5}, details)}
    if not unbound then
        table.insert(compact and details or fields, keycaps(b.keys, parts))
    end
    table.insert(fields, ui.button({text = unbound and "Assign" or "Edit", glyph = unbound and "plus" or "pencil",
        variant = "ghost", controlSize = "sm", enabled = not busy, tooltip = b.command, onClick = function() edit(b) end}))
    local children = {}
    if not first then table.insert(children, ui.separator({spacing = 0, color = "outline_variant/0.5"})) end
    table.insert(children, ui.row({align = "center", paddingV = 10, gap = 14}, fields))
    return ui.column({key = unbound and b.command or "line" .. b.line}, children)
end

local sectionIcons = {
    applications = "apps", windows = "layout-board", workspaces = "layout-grid", monitors = "device-desktop",
    session = "logout", ["noc-x"] = "command", audio = "volume", media = "player-play",
}

local function list(rows, buttons)
    local bindings, bound = {}, {}
    for _, group in ipairs(state.bindings) do
        if group.members then
            for i, member in ipairs(group.members) do
                table.insert(bindings, {line = group.line .. ":" .. (i - 1), section = group.section,
                    label = group.label, category = group.category, comment = group.comment, member = true,
                    keys = member.keys, command = member.command, title = member.title})
            end
        else
            table.insert(bindings, group)
        end
    end
    if unbound then
        for _, b in ipairs(bindings) do
            if labels[b.command] then bound[labels[b.command]] = true end
        end
        bindings = {}
        for _, p in ipairs(presets) do
            if not bound[p[2]] then
                table.insert(bindings, {line = -1, section = p[1], label = p[2], command = p[3], keys = p[4] or "",
                    directional = p[4] ~= nil})
            end
        end
    end
    local sections, order = {}, {}
    for _, b in ipairs(bindings) do
        local section = b.category or b.section
        local title, subtitle = titleFor(b)
        local parts = not unbound and keyParts(b.keys)
        local text = string.lower(table.concat({section, b.section, title, subtitle or "", b.keys, b.command,
            parts and table.concat(parts, " ") or ""}, " "))
        local matches = true
        for word in string.gmatch(string.lower(search), "%S+") do
            if not string.find(text, word, 1, true) then matches = false break end
        end
        if matches then
            if not sections[section] then
                sections[section] = {}
                table.insert(order, section)
            end
            local entries = sections[section]
            table.insert(entries, shortcutRow(b, title, subtitle, parts, #entries == 0))
        end
    end
    for _, section in ipairs(order) do
        local entries = sections[section]
        local closed = search == "" and collapsed[section]
        table.insert(rows, ui.row({gap = 9, paddingH = 6, paddingV = 7, align = "center",
            onClick = search == "" and function()
                collapsed[section] = not collapsed[section]
                render()
            end or nil}, {
            ui.glyph({name = sectionIcons[string.lower(section)] or "list-details", size = 18, color = "primary"}),
            ui.label({text = section, fontSize = 16, fontWeight = "bold", flexGrow = 1, maxLines = 2}),
            ui.label({text = #entries .. (#entries == 1 and " shortcut" or " shortcuts"),
                color = "on_surface_variant", fontSize = 13}),
            search == "" and ui.glyph({name = closed and "chevron-right" or "chevron-down", size = 16}) or nil,
        }))
        if not closed then
            table.insert(rows, ui.column({key = section, paddingH = 14, fill = "surface_container", radius = 12}, entries))
        end
    end
    if #rows == 0 then table.insert(rows, ui.label({text = "No matching shortcuts"})) end
    table.insert(buttons, button("Refresh", function() run("list") end))
    table.insert(buttons, button("Reload sxhkd", function() run("reload", state.path) end, "outline", state.running))
    table.insert(buttons, button("Add shortcut", function()
        edit({line = -1, section = "General", keys = "", command = "", label = ""})
    end, "primary"))
end

local function editor(rows, buttons)
    local function input(key, hint)
        return ui.input({key = key .. generation, value = draft[key], flexGrow = 1, placeholder = hint,
            onChange = function(v) draft[key] = v end})
    end
    local fields = {}
    table.insert(rows, ui.column({padding = 16, gap = 14, radius = 14, fill = "surface_container"}, fields))
    local function field(label, control, extra)
        local title = ui.label({text = label, color = "on_surface_variant"})
        if compact then
            table.insert(fields, ui.column({gap = 6}, {title, row({control, extra})}))
        else
            table.insert(fields, row({ui.column({minWidth = 86}, {title}), control, extra}))
        end
    end
    field("Action", ui.select({options = actions, width = 180, flexGrow = 1,
        selectedIndex = (table.find(actions, labels[draft.command] or "") or 1) - 1,
        onChange = function(v)
            local preset = presets[tonumber(v)]
            apps = nil
            if preset then
                draft.section, draft.label, draft.command = preset[1], preset[2], preset[3]
                draft.directional = preset[4] ~= nil
                if preset[4] then draft.keys = preset[4] end
            else
                draft.label, draft.command, draft.directional = "", "", false
            end
            generation += 1
            render()
        end}))
    field("Section", input("section", "General"))
    field("Title", input("label", "Describe what this shortcut does"))
    if draft.directional then
        field("Hotkey", input("keys", "super + {Left,Down,Up,Right}"))
    else
        field("Hotkey", input("keys", "super + Return"), button("Record keys", function()
            run("capture", "noc-x shortcut")
        end, "primary"))
    end
    field("Command", input("command", "Command or gtk-launch desktop-id"), button("Apps", function()
        if apps then apps = nil render() else run("apps") end
    end))
    if apps then
        local names = {"Select application"}
        for _, app in ipairs(apps) do table.insert(names, app.name) end
        field("Launch", ui.select({options = names, selectedIndex = 0, width = 180, flexGrow = 1, onChange = function(i)
            local app = apps[tonumber(i)]
            if app then
                draft.command, draft.label, draft.section = "gtk-launch " .. app.id, app.name, "Applications"
                apps = nil
                generation += 1
                render()
            end
        end}))
    end
    if draft.directional then
        local function direction(layout)
            return button(layout, function() run("direction", draft.keys, draft.command, layout) end)
        end
        table.insert(rows, row({direction("Arrow keys"), direction("Vim keys")}))
    end
    local line = tostring(draft.line)
    if draft.splitCount and draft.splitCount > 1 then
        table.insert(rows, button("Split group", function() run("split", state.path, state.revision, line) end))
    end
    if draft.line ~= -1 then
        table.insert(buttons, button(confirm and "Confirm removal" or "Remove", function()
            if confirm then run("remove", state.path, state.revision, line)
            else confirm = true render() end
        end, "destructive"))
    end
    table.insert(buttons, button("Cancel", function() draft, message = nil, "" render() end))
    table.insert(buttons, button("Save", function()
        run("save", state.path, state.revision, line, draft.section, draft.keys, draft.command, draft.label)
    end, "primary"))
end

render = function()
    local rows, buttons = {}, {}
    if draft then editor(rows, buttons)
    elseif state then list(rows, buttons)
    else table.insert(buttons, button("Refresh", function() run("list") end)) end
    local heading = draft and (draft.line == -1 and "New shortcut" or titleFor(draft)) or "Keyboard shortcuts"
    local content = {
        row({
            ui.glyph({name = "keyboard", size = 22, color = "primary"}),
            ui.label({text = heading, fontSize = 19, fontWeight = "bold", flexGrow = 1, maxLines = 2}),
            ui.row({align = "center", gap = 6, paddingH = 10, paddingV = 5, radius = 14, fill = "surface_container"}, {
                ui.glyph({name = "circle-filled", size = 8, color = state and state.running and "primary" or "on_surface_variant"}),
                ui.label({text = state and (state.running and "Running" or "Stopped") or "Loading",
                    fontSize = 13, color = "on_surface_variant"}),
            }),
        }),
    }
    if draft and state then
        table.insert(content, ui.label({text = state.path, fontSize = 13, color = "on_surface_variant", maxLines = 1}))
    end
    if not draft then
        local tabs = ui.segmented({options = {"Assigned", "Unassigned"}, selectedIndex = unbound and 1 or 0,
            onChange = function(i) unbound = tonumber(i) == 1 render() end})
        local filter = ui.input({key = "search", flexGrow = 1, value = search, placeholder = "Search actions, keys or commands",
            onChange = function(v) search = v render() end})
        if compact then
            table.insert(content, tabs)
            table.insert(content, row({filter}))
        else
            table.insert(content, row({tabs, filter}))
        end
    end
    table.insert(content, ui.scroll({key = draft and "editor" or (unbound and "unbound" or "list"),
        flexGrow = 1, gap = 8}, rows))
    if message ~= "" then table.insert(content, ui.label({text = message, maxLines = 2})) end
    table.insert(content, ui.row({gap = 8, justify = "end"}, buttons))
    panel.render(ui.column({flexGrow = 1, gap = 10}, content))
end

function onResize(width)
    compact = width < 560
    render()
end

function onOpen()
    if draft then render() else run("list") end
end
