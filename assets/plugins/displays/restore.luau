local directory = noctalia.pluginDataDir()
if directory and noctalia.fileExists(directory .. "/layout.json") then
    noctalia.runAsync({"python3", noctalia.pluginDir() .. "/display.py", "restore", directory}, function(result)
        local data = noctalia.json.decode(result.stdout or "")
        local warning = data and data.error or result.stderr
        if warning and warning ~= "" then noctalia.log(warning) end
    end, 30000)
end
