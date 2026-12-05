-- Writes the skip_warnings value MAME read from ui.ini to uicheck.txt.
local f = io.open(os.getenv("S10_UICHECK") or "uicheck.txt", "w")
local ok, v = pcall(function() return manager.ui.options.entries["skip_warnings"]:value() end)
f:write("skip_warnings=" .. tostring(v) .. " ok=" .. tostring(ok) .. "\n")
f:close()
