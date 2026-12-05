-- Logs AVP writes to S10_MW=start,end (hex) after S10_MW_FROM seconds, collapsing runs from the same pc.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local a, b = string.match(os.getenv("S10_MW") or "7454,749c", "(%x+),(%x+)")
a, b = tonumber(a, 16), tonumber(b, 16)
local from = tonumber(os.getenv("S10_MW_FROM") or "0")
local f = io.open("memwatch.txt", "w")
local lastpc, first, lasto, cnt = -1, 0, 0, 0
local function flush()
	if cnt > 0 then f:write(string.format("%s pc=%04x %04x..%04x n=%d\n", first, lastpc, lasto - cnt + 1, lasto, cnt)) end
end
s10_mw = mem:install_write_tap(a, b, "mw", function(o, d, m)
	if manager.machine.time:as_double() < from then return end
	local pc = avp.state["PC"].value
	if pc ~= lastpc or o ~= lasto + 1 then
		flush()
		lastpc, first, cnt = pc, tostring(manager.machine.time) .. string.format(" sp=%04x", avp.state["SP"].value), 0
	end
	lasto = o; cnt = cnt + 1
end)
s10_mw2 = emu.add_machine_stop_notifier(function() flush(); f:close() end)
