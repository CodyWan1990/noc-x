local layout = require("./layout.luau")
local selected = 1
local canvasWidth, canvasHeight = 550, 180
local outputs, message, pending, remaining, busy, generation = {}, "", nil, 0, false, 0
local render, deadline, duration
local rotations = {"normal", "left", "inverted", "right"}

local function run(action, value)
    if busy then return end
    local directory, err = noctalia.pluginDataDir()
    if not directory then
        message = err or "Unable to access display settings."
        render()
        return
    end
    busy = true
    message = action == "preview" and "Testing the layout…" or "Reading displays…"
    render()
    local function complete(result)
        busy = false
        local data = noctalia.json.decode(result.stdout or "")
        if not data or data.error then
            pending = nil
            panel.setWantsSecondTicks(false)
            message = data and data.error or "Unable to run xrandr. Check your installation."
        elseif data.token then
            pending, remaining, message = data.token, data.seconds, ""
            duration, deadline = remaining, os.time() + remaining
            panel.setWantsSecondTicks(true)
        else
            outputs, pending = data.outputs, nil
            message = action == "keep" and "Layout saved for the next login." or ""
            selected = math.max(1, math.min(selected, #outputs))
            generation += 1
            panel.setWantsSecondTicks(false)
        end
        render()
    end
    if not noctalia.runAsync({"python3", noctalia.pluginDir() .. "/display.py", action, directory, value or ""}, complete, 20000) then
        complete({})
    end
end

local function choose(items, value, width, callback, labels)
    return ui.select({options = labels or items, selectedIndex = (table.find(items, value) or 1) - 1, width = width,
        onChange = function(i)
            callback(items[tonumber(i) + 1])
            render()
        end})
end

local function diagram()
    local right, bottom, count = 1, 1, 0
    for _, o in ipairs(outputs) do
        if o.enabled then
            local w, h = layout.size(o)
            right, bottom, count = math.max(right, o.x + w), math.max(bottom, o.y + h), count + 1
        end
    end
    local scale = math.min((canvasWidth - 48) / right, (canvasHeight - 38) / bottom)
    local tiles, cursor = {}, 0
    for index, o in ipairs(outputs) do
        if not o.enabled then continue end
        local w, h = layout.size(o)
        local width, height = math.max(12, math.round(w * scale) - 4), math.max(12, math.round(h * scale) - 4)
        local x = math.round((canvasWidth - right * scale) / 2 + o.x * scale) + 2
        local y = math.round((canvasHeight - bottom * scale) / 2 + o.y * scale) + 2
        local active = selected == index
        local textColor = active and "on_primary" or "on_surface"
        local labels = {ui.label({text = tostring(index) .. (o.primary and "  ★" or ""),
            color = textColor, fontSize = height >= 74 and 22 or 14, fontWeight = "bold"})}
        if width >= 108 and height >= 66 then
            table.insert(labels, ui.label({text = o.name, fontSize = 13, color = textColor}))
        end
        if width >= 116 and height >= 90 then
            table.insert(labels, ui.label({text = o.mode, fontSize = 12, color = textColor}))
        end
        table.insert(tiles, ui.dragSource({
            key = o.name, payload = tostring(index), dragType = "monitor", tooltip = o.name,
            width = width, height = height, translateX = x - cursor, translateY = y,
            align = "center", justify = "center", radius = 10, gap = 3, clip = true,
            fill = active and "primary" or "surface_container_highest",
            border = active and "primary" or "outline_variant", borderWidth = 1,
            onClick = function() selected = index render() end,
        }, {ui.column({align = "center", gap = 3}, labels)}))
        cursor += width
    end
    if count == 0 then table.insert(tiles, ui.label({text = "Enable a monitor to arrange it."})) end
    return ui.dropZone({
        key = "layout", value = "layout", accepts = {"monitor"}, dropOffset = true,
        direction = "row", align = "start", width = canvasWidth, height = canvasHeight,
        radius = 14, fill = "surface_container_low", border = "outline_variant", borderWidth = 1,
        onDrop = function(payload, delta)
            local dx, dy = string.match(delta, "^([^,]+),([^,]+)$")
            if not tonumber(dx) or not tonumber(dy) then return end
            selected = tonumber(payload)
            layout.move(outputs, outputs[selected], tonumber(dx), tonumber(dy), scale)
            generation += 1
            render()
        end,
    }, tiles)
end

local function outputCard(output)
    local modes = {}
    for mode in pairs(output.modes) do table.insert(modes, mode) end
    table.sort(modes, function(a, b) return a > b end)
    local names = {}
    for index, o in ipairs(outputs) do table.insert(names, index .. "   " .. o.name) end
    local rows = {ui.row({align = "center", gap = 12}, {
        ui.glyph({name = "device-desktop", size = 20, color = "primary"}),
        choose(names, names[selected], 190, function(name) selected = table.find(names, name) end),
        ui.spacer({flexGrow = 1}),
        ui.label({text = output.enabled and "Enabled" or "Disabled"}),
        ui.toggle({checked = output.enabled, onChange = function(v)
            output.enabled = v == "true"
            if output.enabled then
                local x = 0
                for _, o in ipairs(outputs) do
                    if o.enabled and o ~= output then x = math.max(x, o.x + layout.size(o)) end
                end
                output.x, output.y = x, 0
            else
                output.primary = false
                layout.normalize(outputs)
            end
            generation += 1
            render()
        end}),
    })}
    if output.enabled then
        local function field(label, control)
            return ui.column({gap = 6, flexGrow = 1}, {
                ui.label({text = label, color = "on_surface_variant"}), control,
            })
        end
        local modeFields = {
            field("Resolution", choose(modes, output.mode, 162, function(mode)
                layout.resize(outputs, output, function()
                    output.mode = mode
                    output.rate = output.modes[mode][1]
                end)
                generation += 1
            end)),
            field("Refresh rate (Hz)", choose(output.modes[output.mode] or {}, output.rate, 130,
                function(rate) output.rate = rate end)),
        }
        local orientation = {
            field("Rotation", choose(rotations, output.rotation, 140, function(rotation)
                layout.resize(outputs, output, function() output.rotation = rotation end)
                generation += 1
            end, {"Normal", "Left", "Inverted", "Right"})),
            ui.button({text = output.primary and "Primary display" or "Set as primary",
                variant = output.primary and "primary" or "outline", onClick = function()
                for _, other in ipairs(outputs) do other.primary = other == output end
                render()
            end}),
        }
        if canvasWidth >= 680 then
            table.insert(modeFields, orientation[1])
            table.insert(modeFields, orientation[2])
        end
        table.insert(rows, ui.row({gap = 12, align = "end"}, modeFields))
        if canvasWidth < 680 then table.insert(rows, ui.row({gap = 12, align = "end"}, orientation)) end
        local position = {ui.label({text = "Position (px)", color = "on_surface_variant", flexGrow = 1})}
        for _, axis in ipairs({"x", "y"}) do
            table.insert(position, ui.label({text = string.upper(axis)}))
            table.insert(position, ui.input({width = 88, value = output[axis .. "Invalid"] or tostring(output[axis]),
                onChange = function(text)
                    local n = tonumber(text)
                    if n and n >= 0 and n <= 32767 and n == math.floor(n) then
                        output[axis] = n
                        output[axis .. "Invalid"] = nil
                    else
                        output[axis .. "Invalid"] = text
                    end
                    render()
                end}))
        end
        table.insert(rows, ui.row({gap = 10, align = "center"}, position))
    end
    return ui.column({key = output.name .. generation, gap = 16, padding = 16, radius = 14, fill = "surface_container"}, rows)
end

render = function()
    local rows, buttons = {}, {}
    if pending then
        table.insert(rows, ui.column({padding = 20, gap = 12, radius = 14, fill = "surface_container"}, {
            ui.label({text = "Keep this layout?", fontSize = 20, fontWeight = "bold"}),
            ui.label({text = "Keeping these changes also restores this layout at login.", maxLines = 2}),
            ui.progress({progress = remaining / duration, height = 6, fill = "primary"}),
            ui.label({text = "Reverting in " .. remaining .. " seconds", color = "primary"}),
        }))
        for _, action in ipairs({"revert", "keep"}) do
            table.insert(buttons, ui.button({text = action == "keep" and "Keep changes" or "Revert now",
                enabled = not busy, variant = action == "keep" and "primary" or "outline",
                onClick = function() run(action, pending) end}))
        end
    else
        local valid, count = true, 0
        for _, o in ipairs(outputs) do
            if o.enabled then
                count += 1
                if o.xInvalid or o.yInvalid then valid = false end
            end
        end
        if outputs[selected] then
            table.insert(rows, ui.row({align = "center", gap = 12}, {
                ui.label({text = "Arrangement", fontSize = 17, fontWeight = "bold", flexGrow = 1}),
                ui.button({text = "Extend right", variant = "outline", enabled = not busy and count > 1,
                    onClick = function()
                        layout.extend(outputs)
                        generation += 1
                        render()
                    end}),
            }))
            table.insert(rows, diagram())
            table.insert(rows, outputCard(outputs[selected]))
        elseif not busy and message == "" then
            table.insert(rows, ui.label({text = "No connected displays found."}))
        end
        if not valid then table.insert(rows, ui.label({text = "Positions must be whole numbers from 0 to 32767."})) end
        table.insert(buttons, ui.button({text = "Refresh", enabled = not busy, onClick = function() run("list") end}))
        table.insert(buttons, ui.button({text = "Preview layout", variant = "primary", enabled = not busy and count > 0 and valid,
            onClick = function() run("preview", noctalia.json.encode(outputs)) end}))
    end
    panel.render(ui.column({flexGrow = 1, gap = 12}, {
        ui.scroll({key = pending and "preview" or "settings", flexGrow = 1, gap = 12}, rows),
        ui.label({text = message ~= "" and message or (pending and "" or
            "Drag displays to arrange them. Select one to edit it. A star marks the primary display."),
            color = "on_surface_variant", maxLines = 2}),
        ui.row({gap = 10, justify = "end"}, buttons),
    }))
end

function onResize(width, height)
    canvasWidth = math.max(100, width - 16)
    canvasHeight = math.clamp(math.floor(height * 0.36), 160, 360)
    render()
end

function update()
    if not pending or busy then return end
    remaining = deadline - os.time()
    if remaining <= 0 then
        pending = nil
        run("list")
    else
        render()
    end
end

function onOpen()
    if busy then render() return end
    if pending and os.time() < deadline then
        panel.setWantsSecondTicks(true)
        update()
        return
    end
    pending = nil
    panel.setWantsSecondTicks(false)
    run("list")
end
