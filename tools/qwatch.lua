-- Tracks the fill level of the AVP host receive queue (count at F6CB) and F6C1/F6C2 flow flags.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local f = io.open("qwatch.txt", "w")
local maxc, last = 0, -1
s10_q1 = mem:install_write_tap(0xf6cb, 0xf6cb, "q", function(o, d, m)
	local c = d & 0xff
	if c > maxc then maxc = c end
	if c >= 0xf0 and c ~= last then
		f:write(string.format("%s count=%02x c1=%02x c2=%02x pc=%04x\n", tostring(manager.machine.time), c,
			mem:read_u8(0xf6c1), mem:read_u8(0xf6c2), avp.state["PC"].value))
	end
	last = c
end)
s10_q2 = mem:install_write_tap(0xf6c1, 0xf6c2, "flags", function(o, d, m)
	f:write(string.format("%s %04x <- %02x pc=%04x\n", tostring(manager.machine.time), o, d & 0xff, avp.state["PC"].value))
end)
s10_q3 = emu.add_machine_stop_notifier(function() f:write(string.format("max=%02x\n", maxc)); f:close() end)
