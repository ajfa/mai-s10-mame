-- Logs 4-byte messages between the boards and AVP F8 writes to porttrace.txt (first S10_PT_MAX lines).
local f = io.open("porttrace.txt", "w")
local max = tonumber(os.getenv("S10_PT_MAX") or "3000")
local n = 0
local avp = manager.machine.devices[":avp"]
local afc = manager.machine.devices[":afc"]
local buf_a, buf_v = {}, {}
local cnt84 = 0
local function log(s) n = n + 1; if n <= max then f:write(tostring(manager.machine.time) .. " " .. s .. "\n"); f:flush() end end
s10_pt1 = afc.spaces["io"]:install_write_tap(0x04, 0x07, "afc2avp", function(o, d, m)
	buf_a[(o & 3) + 1] = d & 0xff
	if (o & 3) == 3 then
		if buf_a[1] == 0x84 then cnt84 = cnt84 + 1 end
		if buf_a[1] ~= 0x84 or cnt84 % 32 == 1 then
			log(string.format("AFC->AVP pc=%04x %02x %02x %02x %02x (84s=%d)", afc.state["PC"].value, buf_a[1] or 0, buf_a[2] or 0, buf_a[3] or 0, buf_a[4] or 0, cnt84))
		end
	end
end)
s10_pt2 = avp.spaces["io"]:install_write_tap(0x0c, 0x0f, "avp2afc", function(o, d, m)
	buf_v[(o & 3) + 1] = d & 0xff
	if (o & 3) == 3 then log(string.format("AVP->AFC pc=%04x %02x %02x %02x %02x", avp.state["PC"].value, buf_v[1] or 0, buf_v[2] or 0, buf_v[3] or 0, buf_v[4] or 0)) end
end)
s10_pt3 = avp.spaces["io"]:install_write_tap(0xf8, 0xf8, "avpf8", function(o, d, m)
	log(string.format("AVP F8 = %02x pc=%04x", d & 0xff, avp.state["PC"].value))
end)
local from = tonumber(os.getenv("S10_PT_FROM") or "1e9")
s10_pt4 = avp.spaces["io"]:install_read_tap(0x08, 0x0b, "avprd", function(o, d, m)
	if manager.machine.time:as_double() >= from then
		log(string.format("   AVP rd %02x = %02x pc=%04x cnt=%02x%02x", o & 0xff, d & 0xff, avp.state["PC"].value,
			avp.spaces["program"]:read_u8(0xfe02), avp.spaces["program"]:read_u8(0xfe01)))
	end
end)
s10_pt5 = afc.spaces["io"]:install_read_tap(0x00, 0x03, "afcrd", function(o, d, m)
	if manager.machine.time:as_double() >= from then
		log(string.format("   AFC rd %02x = %02x pc=%04x", o & 0xff, d & 0xff, afc.state["PC"].value))
	end
end)
s10_pt6 = afc.spaces["io"]:install_write_tap(0x1c, 0x1f, "afcctc", function(o, d, m)
	if manager.machine.time:as_double() >= from then
		log(string.format("   AFC ctc %02x <- %02x pc=%04x", o & 0xff, d & 0xff, afc.state["PC"].value))
	end
end)
s10_pt7 = avp.spaces["io"]:install_write_tap(0x00, 0x03, "avpctc", function(o, d, m)
	if manager.machine.time:as_double() >= from then
		log(string.format("   AVP pctc %02x <- %02x pc=%04x f6c2=%02x", o & 0xff, d & 0xff, avp.state["PC"].value, avp.spaces["program"]:read_u8(0xf6c2)))
	end
end)
