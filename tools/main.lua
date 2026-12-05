-- Autoboot script: loads screen.lua (screen as text) and the probes named in S10_EXTRA.
-- S10_TOOLS is the tools folder, with a trailing slash (run.sh sets it).
local dir = os.getenv("S10_TOOLS") or "tools/"
local function load(name)
	local ok, err = pcall(dofile, dir .. name)
	if not ok then print("s10 lua error in " .. name .. ": " .. tostring(err)) end
end
load("screen.lua")
if os.getenv("S10_DASM_AT") then load("dasm.lua") end
for name in string.gmatch(os.getenv("S10_EXTRA") or "", "[^,]+") do load(name) end
if os.getenv("S10_SNAP") then load("snap.lua") end
