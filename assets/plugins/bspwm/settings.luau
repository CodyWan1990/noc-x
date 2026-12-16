local state, tab, message, busy, generation = nil, 1, "", false, 0
local draft, targets, collapsed = {}, {}, {}
local deskEdit, ruleEdit, confirm, compact, render

local function run(action, value)
    if busy then return end
    busy, message = true, action == "list" and "Reading bspwm…" or "Saving…"
    render()
    local function finished(result)
        busy = false
        local data = noctalia.json.decode(result.stdout or "")
        if not data or data.error then
            message = data and data.error or "Cannot read bspwm. Check that bspc is installed."
        else
            if action == "list" or action == "apply" then draft = table.clone(data.values) end
            if action == "list" or action == "place" or action == "forget" then targets = {} end
            state, deskEdit, ruleEdit, confirm = data, nil, nil, nil
            generation += 1
            message = data.warning ~= "" and data.warning or (action == "list" and "" or "Saved")
        end
        render()
    end
    local argv = {"python3", noctalia.pluginDir() .. "/bspwm_config.py", action, noctalia.pluginDataDir()}
    if value then table.insert(argv, noctalia.json.encode(value)) end
    if not noctalia.runAsync(argv, finished, 20000) then finished({}) end
end

local function button(text, fn, variant, enabled, glyph)
    return ui.button({key = text, text = text, glyph = glyph, variant = variant or "outline", controlSize = "sm",
        enabled = not busy and enabled ~= false, onClick = fn})
end

local function selectValue(options, value, fn, labels)
    return ui.select({options = labels or options, selectedIndex = (table.find(options, value) or 1) - 1,
        width = compact and 158 or 188, enabled = not busy,
        onChange = function(i) fn(options[tonumber(i) + 1]) render() end})
end

local function row(items)
    return ui.row({align = "center", gap = 10}, items)
end

local function label(text)
    return ui.label({text = text, flexGrow = 1, maxLines = 2})
end

local function hint(text)
    return ui.label({text = text, fontSize = 13, color = "on_surface_variant", maxLines = 3})
end

local function section(rows, title, glyph, extra, fold)
    local fields = {}
    local function toggle()
        collapsed[title] = not collapsed[title]
        render()
    end
    table.insert(rows, ui.column({key = title, gap = 12, padding = 14, radius = 14, fill = "surface_container"}, fields))
    table.insert(fields, ui.row({align = "center", gap = 10, onClick = fold and toggle or nil}, {
        ui.glyph({name = glyph, size = 19, color = "primary"}),
        ui.label({text = title, fontSize = 16, fontWeight = "bold", flexGrow = 1, maxLines = 2}),
        fold and ui.glyph({name = collapsed[title] and "chevron-right" or "chevron-down", size = 17}) or extra,
    }))
    return fields
end

local pointerActions = {"Move", "Resize edge", "Resize corner", "Focus", "None"}
local optionGroups = {
    {"Tiling", "layout-board", {
        {"window_gap", "Window gap (px)"}, {"border_width", "Border width (px)"}, {"split_ratio", "Split ratio"},
        {"automatic_scheme", "Automatic split", {"Longest side", "Alternate", "Spiral"}},
        {"initial_polarity", "Initial polarity", {"First child", "Second child"}},
        {"removal_adjustment", "Adjust splits when a window closes"},
        {"borderless_singleton", "Hide border for a single tiled window"},
        {"presel_feedback", "Show split previews"}, {"center_pseudo_tiled", "Center pseudo-tiled windows"},
    }},
    {"Focus and display", "device-desktop", {
        {"focus_follows_pointer", "Focus follows pointer"}, {"pointer_follows_focus", "Move pointer to focused window"},
        {"pointer_follows_monitor", "Move pointer to focused monitor"},
        {"directional_focus_tightness", "Directional focus", {"Strict", "Loose"}},
        {"click_to_focus", "Click to focus", {"Left", "Middle", "Right", "Any button", "Disabled"}},
        {"swallow_first_click", "Use first click only to focus"}, {"prevent_blanking", "Prevent screen blanking"},
    }},
    {"Screen padding", "layout-grid", {
        {"top_padding", "Top (px)"}, {"right_padding", "Right (px)"},
        {"bottom_padding", "Bottom (px)"}, {"left_padding", "Left (px)"},
    }},
    {"Monocle mode", "maximize", {
        {"single_monocle", "Monocle for a single window"}, {"gapless_monocle", "Remove gaps in monocle"},
        {"borderless_monocle", "Remove borders in monocle"},
        {"top_monocle_padding", "Top padding (px)"}, {"right_monocle_padding", "Right padding (px)"},
        {"bottom_monocle_padding", "Bottom padding (px)"}, {"left_monocle_padding", "Left padding (px)"},
    }},
    {"Mouse controls", "mouse", {
        {"pointer_modifier", "Drag modifier", {"Shift", "Ctrl", "Lock", "Mod1 (Alt)", "Mod2", "Mod3", "Mod4 (Super)", "Mod5"}},
        {"pointer_action1", "Modifier + left button", pointerActions},
        {"pointer_action2", "Modifier + middle button", pointerActions},
        {"pointer_action3", "Modifier + right button", pointerActions},
        {"pointer_motion_interval", "Motion interval (ms)"}, {"mapping_events_count", "Mapping events (−1 for all)"},
    }},
    {"Window behavior", "apps", {
        {"honor_size_hints", "Respect application size hints", {"Never", "Always"}},
        {"ignore_ewmh_focus", "Ignore app focus requests"},
        {"ignore_ewmh_fullscreen", "Block fullscreen requests", {"None", "Entering", "Leaving", "Both"}},
        {"ignore_ewmh_struts", "Ignore space reserved by panels"},
    }},
    {"Monitors", "device-desktop", {
        {"remove_disabled_monitors", "Remove disabled monitors"},
        {"remove_unplugged_monitors", "Remove disconnected monitors"},
        {"merge_overlapping_monitors", "Merge overlapping monitors"},
    }},
    {"Border and preview colors", "palette", {
        {"focused_border_color", "Focused window"}, {"active_border_color", "Active on another monitor"},
        {"normal_border_color", "Unfocused window"}, {"presel_feedback_color", "Split preview"},
    }, "Use #RRGGBB. The bspwm color template can override these colors."},
}
for i, group in ipairs(optionGroups) do collapsed[group[1]] = i > 2 end

local function options(rows, buttons)
    for _, group in ipairs(optionGroups) do
        local title, glyph, fields, note = unpack(group)
        local items = section(rows, title, glyph, nil, true)
        if collapsed[title] then continue end
        if note then table.insert(items, hint(note)) end
        for _, field in ipairs(fields) do
            local key, text, names = unpack(field)
            if state.values[key] == nil then continue end
            local control
            if names then
                if key == "honor_size_hints" and (state.values[key] == "tiled" or state.values[key] == "floating") then
                    names = {"Never", "Always", "Floating only", "Tiled only"}
                end
                control = selectValue(state.choices[key], draft[key], function(v) draft[key] = v end, names)
            elseif type(state.values[key]) == "boolean" then
                control = ui.toggle({checked = draft[key], enabled = not busy,
                    onChange = function(v) draft[key] = v == "true" render() end})
            else
                if string.match(key, "_color$") then
                    control = ui.box({width = 22, height = 22, radius = 6, fill = state.values[key]})
                end
                local input = ui.input({key = key .. generation, width = 120, value = tostring(draft[key]),
                    enabled = not busy, onChange = function(v) draft[key] = tonumber(v) or v end})
                control = control and row({control, input}) or input
            end
            table.insert(items, row({label(text), control}))
        end
    end
    table.insert(buttons, button("Apply options", function()
        local changes = {}
        for key, v in pairs(draft) do if v ~= state.values[key] then changes[key] = v end end
        if next(changes) then run("apply", changes) end
    end, "primary"))
end

local function cancel()
    deskEdit, ruleEdit, confirm, message = nil, nil, nil, ""
    render()
end

local function workspaceEditor(rows, buttons)
    local desk = deskEdit
    local fields = section(rows, desk.id and "Edit workspace" or "New workspace", "layout-grid")
    table.insert(fields, row({ui.glyph({name = "device-desktop", size = 16}), label(desk.output)}))
    table.insert(fields, ui.input({key = "name" .. generation, placeholder = "Name or number", focus = true,
        value = desk.name, onChange = function(v) desk.name = v end}))
    if desk.id then
        if not desk.empty then table.insert(fields, hint("Move all windows elsewhere to remove this workspace."))
        elseif desk.last then table.insert(fields, hint("Each monitor needs at least one workspace.")) end
        table.insert(buttons, button(confirm and "Confirm removal" or "Remove", function()
            if confirm then run("edit", {id = desk.id, workspace = desk.workspace})
            else confirm = true render() end
        end, "destructive", desk.empty and not desk.last))
    end
    table.insert(buttons, button("Cancel", cancel))
    table.insert(buttons, button(desk.id and "Rename" or "Add workspace", function()
        if not desk.id then run("add", {workspace = desk.name, output = desk.output})
        elseif desk.name == desk.workspace then cancel()
        else run("edit", {id = desk.id, workspace = desk.workspace, name = desk.name}) end
    end, "primary"))
end

local function workspaces(rows, buttons)
    if deskEdit then return workspaceEditor(rows, buttons) end
    for _, output in ipairs(state.outputs) do
        local desks = {}
        for _, desk in ipairs(state.desktops) do
            if desk.output == output then table.insert(desks, desk) end
        end
        local title = output .. "  ·  " .. #desks .. (#desks == 1 and " workspace" or " workspaces")
        local fields = section(rows, title, "device-desktop", button("Add workspace", function()
            deskEdit = {output = output, name = ""}
            render()
        end, "outline", true, "plus"))
        for i, desk in ipairs(desks) do
            local id = tostring(desk.id)
            local detail = desk.windows == 0 and "Empty" or desk.windows .. (desk.windows == 1 and " window" or " windows")
            if desk.visible then detail = "Visible  ·  " .. detail end
            local items = {
                ui.column({minWidth = 34, align = "center", paddingV = 7, radius = 9,
                    fill = desk.visible and "primary" or "surface_container_highest"}, {
                    ui.label({text = tostring(i), fontWeight = "bold", color = desk.visible and "on_primary" or "on_surface"}),
                }),
                ui.column({flexGrow = 1, gap = 3}, {
                    ui.label({text = tonumber(desk.workspace) and "Workspace " .. desk.workspace or desk.workspace,
                        fontSize = 15, fontWeight = "semibold", maxLines = 2}),
                    hint(detail),
                }),
            }
            local move
            if #state.outputs > 1 then
                move = selectValue(state.outputs, targets[id] or desk.output, function(v) targets[id] = v end)
                if not compact then table.insert(items, move) end
            end
            table.insert(items, button("Edit", function()
                deskEdit = table.clone(desk)
                deskEdit.name, deskEdit.last = desk.workspace, #desks == 1
                render()
            end, "ghost", true, "pencil"))
            table.insert(fields, ui.separator({spacing = 0, color = "outline_variant/0.5"}))
            table.insert(fields, ui.row({key = id, align = "center", gap = 12}, items))
            if move and compact then table.insert(fields, row({label("Move to"), move})) end
        end
    end
    if state.saved then
        table.insert(buttons, button("Forget placement", function() run("forget") end))
    end
    if #state.outputs == 1 then return end
    table.insert(buttons, button("Save placement", function()
        local changes = {}
        for _, desk in ipairs(state.desktops) do
            table.insert(changes, {workspace = desk.workspace, output = targets[tostring(desk.id)] or desk.output})
        end
        run("place", changes)
    end, "primary"))
end

local flags = {
    {"center", "Center"}, {"follow", "Follow to workspace"}, {"focus", "Focus"}, {"sticky", "Sticky"},
    {"border", "Show border"}, {"manage", "Manage window"}, {"private", "Private"}, {"locked", "Locked"},
    {"marked", "Marked"}, {"hidden", "Hidden"},
}
local states = {"", "tiled", "pseudo_tiled", "floating", "fullscreen"}
local stateNames = {"Default", "Tiled", "Pseudo-tiled", "Floating", "Fullscreen"}
local layers = {"", "below", "normal", "above"}
local layerNames = {"Default", "Below", "Normal", "Above"}

local function ruleEditor(rows, buttons)
    local rule, old = ruleEdit.new, ruleEdit.old
    local match = section(rows, old and "Edit window rule" or "New window rule", "apps")
    if #state.apps > 0 then
        local apps = {"Open windows"}
        for _, app in ipairs(state.apps) do table.insert(apps, app) end
        table.insert(match, row({label("Use an open app"), selectValue(apps, apps[1], function(v)
            if v ~= apps[1] then rule.class = v generation += 1 end
        end)}))
    end
    for _, field in ipairs({{"class", "Window class", "Example: Firefox"}, {"instance", "Instance", "Any instance"}}) do
        local key, title, placeholder = unpack(field)
        table.insert(match, row({ui.column({minWidth = 115}, {ui.label({text = title})}),
            ui.input({key = key .. generation, value = rule[key] or "", placeholder = placeholder, flexGrow = 1,
                onChange = function(v) rule[key] = v ~= "" and v or nil end})}))
    end
    table.insert(match, hint("Match WM_CLASS exactly. Use * for any class or leave the instance blank for all instances."))
    local actions = section(rows, "Placement and appearance", "layout-board")
    local function choice(key, title, values, names)
        if rule[key] and not table.find(values, rule[key]) then
            table.insert(values, rule[key])
            table.insert(names, rule[key] .. " (unavailable)")
        end
        table.insert(actions, row({label(title), selectValue(values, rule[key] or "", function(v)
            rule[key] = v ~= "" and v or nil
            if v ~= "" and key == "desktop" then rule.monitor = nil end
            if v ~= "" and key == "monitor" then rule.desktop = nil end
        end, names)}))
    end
    local desks, outputs = {""}, {""}
    for _, desk in ipairs(state.desktops) do table.insert(desks, desk.workspace) end
    for _, output in ipairs(state.outputs) do table.insert(outputs, output) end
    local deskNames, outputNames = table.clone(desks), table.clone(outputs)
    deskNames[1], outputNames[1] = "Default", "Default"
    choice("desktop", "Workspace", desks, deskNames)
    choice("monitor", "Monitor", outputs, outputNames)
    choice("state", "Window state", states, stateNames)
    choice("layer", "Layer", layers, layerNames)
    local behavior = section(rows, "Window behavior", "adjustments")
    for _, flag in ipairs(flags) do
        local key = flag[1]
        table.insert(behavior, row({label(flag[2]), ui.segmented({options = {"Default", "On", "Off"},
            selectedIndex = rule[key] == "on" and 1 or rule[key] == "off" and 2 or 0,
            onChange = function(v)
                rule[key] = tonumber(v) == 1 and "on" or tonumber(v) == 2 and "off" or nil
                render()
            end})}))
    end
    if old then
        table.insert(buttons, button(confirm and "Confirm removal" or "Remove", function()
            if confirm then run("rule", {old = old}) else confirm = true render() end
        end, "destructive"))
    end
    table.insert(buttons, button("Cancel", cancel))
    table.insert(buttons, button("Save rule", function() run("rule", ruleEdit) end, "primary"))
end

local function rules(rows, buttons)
    if ruleEdit then return ruleEditor(rows, buttons) end
    local fields = section(rows, "Window rules", "apps")
    if #state.rules == 0 then
        table.insert(fields, label("No rules saved in Noc-X"))
        table.insert(fields, hint("Choose where an app opens, how its windows are tiled and whether they receive focus."))
    end
    for i, rule in ipairs(state.rules) do
        local summary = {}
        if rule.desktop then table.insert(summary, "Workspace " .. rule.desktop) end
        if rule.monitor then table.insert(summary, "Monitor " .. rule.monitor) end
        if rule.state then table.insert(summary, stateNames[table.find(states, rule.state)]) end
        if rule.layer then table.insert(summary, "Layer " .. rule.layer) end
        for _, flag in ipairs(flags) do
            if rule[flag[1]] then table.insert(summary, flag[2] .. " " .. rule[flag[1]]) end
        end
        local name = rule.class .. (rule.instance and " / " .. rule.instance or "")
        table.insert(fields, ui.separator({spacing = 0, color = "outline_variant/0.5"}))
        table.insert(fields, ui.row({key = "rule" .. i, gap = 10, align = "center"}, {
            ui.column({gap = 4, flexGrow = 1}, {
                ui.label({text = name, fontWeight = "semibold", fontSize = 15, maxLines = 2}),
                hint(table.concat(summary, "  ·  ")),
            }),
            button("Edit", function()
                ruleEdit = {old = rule, new = table.clone(rule)}
                render()
            end, "ghost", true, "pencil"),
        }))
    end
    table.insert(buttons, button("Add rule", function()
        ruleEdit = {new = {}}
        render()
    end, "primary", true, "plus"))
end

local descriptions = {
    "Saved options are restored when Noc-X starts.",
    "Choose a monitor for each workspace, then save placement.",
    "Rules apply to newly opened windows and reload when Noc-X starts.",
}

render = function()
    local rows, buttons = {}, {}
    if state then
        if tab == 1 then options(rows, buttons)
        elseif tab == 2 then workspaces(rows, buttons)
        else rules(rows, buttons) end
    end
    local editing = deskEdit or ruleEdit
    local content = {}
    if not editing then
        table.insert(content, row({
            ui.segmented({options = {"Options", "Workspaces", "Window rules"}, selectedIndex = tab - 1,
                enabled = not busy, onChange = function(v) tab = tonumber(v) + 1 message = "" render() end}),
            ui.spacer({flexGrow = 1}),
            ui.button({key = "refresh", text = compact and "" or "Refresh", tooltip = "Refresh", glyph = "refresh", variant = "ghost",
                enabled = not busy, onClick = function() run("list") end}),
        }))
    end
    table.insert(content, ui.scroll({key = (editing and "edit" or "tab") .. tab, flexGrow = 1, gap = 12}, rows))
    local status = message ~= "" and message or (not editing and descriptions[tab])
    if message == "" and tab == 2 and not editing and state and #state.outputs == 1 then
        status = "Workspace changes are saved automatically. Only empty workspaces can be removed."
    end
    if status then table.insert(content, hint(status)) end
    if #buttons > 0 then table.insert(content, ui.row({justify = "end", gap = 8}, buttons)) end
    panel.render(ui.column({flexGrow = 1, gap = 12}, content))
end

function onResize(width)
    compact = width < 630
    render()
end

function onOpen()
    run("list")
end
