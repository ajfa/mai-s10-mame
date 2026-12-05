-- When the AVP writes F6CB from outside the TRM code, dump the stack and memory around the PC.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local f = io.open("wild.txt", "w")
local done = 0
local function hex(a, n)
	local t = {}
	for i = 0, n - 1 do t[#t + 1] = string.format("%02x", mem:read_u8(a + i)) end
	return table.concat(t, " ")
end
s10_wild = mem:install_write_tap(0xf6cb, 0xf6cb, "wild", function(o, d, m)
	local pc = avp.state["PC"].value
	if pc < 0x8000 or done >= 2 then return end
	done = done + 1
	local sp = avp.state["SP"].value
	f:write(string.format("%s pc=%04x sp=%04x data=%02x\n", tostring(manager.machine.time), pc, sp, d & 0xff))
	for _, r in ipairs({"AF", "BC", "DE", "HL", "IX", "IY", "AF2", "BC2", "DE2", "HL2", "I", "R", "IFF1", "IFF2"}) do
		local ok, v = pcall(function() return avp.state[r].value end)
		if ok then f:write(string.format("%s=%04x ", r, v)) end
	end
	f:write("\nstack: " .. hex(sp, 32) .. "\n")
	for a = 0xf4c0, 0xf590, 16 do f:write(string.format("%04x: %s\n", a, hex(a, 16))) end
	f:flush()
end)
s10_wild2 = emu.add_machine_stop_notifier(function() f:close() end)
