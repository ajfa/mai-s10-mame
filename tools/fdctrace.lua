-- Logs AFC accesses to FDC/latch ports (08-17) to fdctrace.txt, collapsing repeats.
local f = io.open("fdctrace.txt", "w")
local afc = manager.machine.devices[":afc"]
local iosp = afc.spaces["io"]
local last, rep = "", 0
local function log(s)
	if s == last then rep = rep + 1 return end
	if rep > 0 then f:write(string.format("   (x%d)\n", rep)) end
	f:write(string.format("%s %s\n", tostring(manager.machine.time), s)); last = s; rep = 0; f:flush()
end
s10_fdc_rtap = iosp:install_read_tap(0x08, 0x13, "fdcr", function(o, d, m)
	log(string.format("pc=%04x R %02x = %02x", afc.state["PC"].value, o & 0xff, d & 0xff)) end)
s10_fdc_wtap = iosp:install_write_tap(0x0c, 0x17, "fdcw", function(o, d, m)
	log(string.format("pc=%04x W %02x = %02x", afc.state["PC"].value, o & 0xff, d & 0xff)) end)
