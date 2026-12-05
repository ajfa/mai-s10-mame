-- Dumps the first VDT entries (address, raster ctl, cg ctl, line header) whenever a VDT holds a D1/D5 font byte.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local f = io.open("fontvdt.txt", "w")
local vdt, n = 0, 0
local function rd16(a) return mem:read_u8(a) | (mem:read_u8(a + 1) << 8) end
s10_fv = avp.spaces["io"]:install_write_tap(0xf0, 0xf1, "fv", function(o, d, m)
	if o == 0xf0 then vdt = (vdt & 0xff00) | (d & 0xff); return end
	vdt = (vdt & 0xff) | ((d & 0xff) << 8)
	local hit = false
	for i = 0, 31 do
		local la = rd16(vdt + 4 + 4 * i)
		if (mem:read_u8(la + 1) & 0xfb) == 0xd1 then hit = true end
	end
	if not hit or n > 40 then return end
	n = n + 1
	local t = {string.format("%s vdt=%04x st=%04x", tostring(manager.machine.time), vdt, rd16(vdt + 2))}
	for i = 0, 7 do
		local e = vdt + 4 + 4 * i
		local la = rd16(e)
		t[#t + 1] = string.format(" [%d %04x %02x %02x: %02x %02x %02x %02x]", i, la, mem:read_u8(e + 2), mem:read_u8(e + 3),
			mem:read_u8(la), mem:read_u8(la + 1), mem:read_u8(la + 2), mem:read_u8(la + 3))
	end
	f:write(table.concat(t) .. "\n")
end)
s10_fv2 = emu.add_machine_stop_notifier(function() f:close() end)
