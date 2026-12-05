-- Logs writes to the VDT row pointers (S10_VW_BASE, default FD17) after S10_VW_FROM seconds.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local base = tonumber(os.getenv("S10_VW_BASE") or "fd17", 16)
local from = tonumber(os.getenv("S10_VW_FROM") or "0")
local f = io.open("vdtwatch.txt", "w")
s10_vw = mem:install_write_tap(base + 2, base + 4 + 4 * 25, "vdtw", function(o, d, m)
	if manager.machine.time:as_double() < from then return end
	local r = (o - base - 4) // 4
	local k = (o - base - 4) % 4
	if k < 2 then
		f:write(string.format("%s row %d.%d <- %02x pc=%04x sp=%04x\n", tostring(manager.machine.time), r, k, d & 0xff,
			avp.state["PC"].value, avp.state["SP"].value))
	end
end)
s10_vw2 = emu.add_machine_stop_notifier(function() f:close() end)
local function vars(name, a, b)
	return mem:install_write_tap(a, b, name, function(o, d, m)
		if manager.machine.time:as_double() < from then return end
		f:write(string.format("%s %s %04x <- %02x pc=%04x sp=%04x\n", tostring(manager.machine.time), name, o, d & 0xff,
			avp.state["PC"].value, avp.state["SP"].value))
	end)
end
s10_vw3 = vars("tab", 0xffaf, 0xffb2)
s10_vw4 = vars("alt", 0xfe17, 0xfe1a)
s10_vw5 = vars("flg", 0xff6b, 0xff6d)
