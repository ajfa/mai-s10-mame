-- Logs AFC accesses to the hard disk ports 80-83 to hdtrace.txt, from S10_HT_FROM seconds, first S10_HT_MAX lines.
local f = io.open("hdtrace.txt", "w")
local max = tonumber(os.getenv("S10_HT_MAX") or "400")
local from = tonumber(os.getenv("S10_HT_FROM") or "0")
local n = 0
local afc = manager.machine.devices[":afc"]
local function log(s)
	if manager.machine.time:as_double() < from then return end
	n = n + 1
	if n <= max then f:write(string.format("%.6f pc=%04x %s\n", manager.machine.time:as_double(), afc.state["PC"].value, s)); f:flush() end
end
s10_ht1 = afc.spaces["io"]:install_read_tap(0x80, 0x83, "hdrd", function(o, d, m) log(string.format("rd %02x = %02x", o & 0xff, d & 0xff)) end)
s10_ht2 = afc.spaces["io"]:install_write_tap(0x80, 0x83, "hdwr", function(o, d, m) log(string.format("wr %02x = %02x", o & 0xff, d & 0xff)) end)
