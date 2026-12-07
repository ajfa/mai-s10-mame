-- Logs AFC writes to its CTC (ports 1C-1F) with the PC to ctctrace.txt.
local f = io.open("ctctrace.txt", "w")
local afc = manager.machine.devices[":afc"]
s10_ctc_tap = afc.spaces["io"]:install_write_tap(0x1c, 0x1f, "ctcw", function(o, d, m)
	f:write(string.format("%s pc=%04x W %02x = %02x\n", tostring(manager.machine.time), afc.state["PC"].value, o & 0xff, d & 0xff))
	f:flush()
end)
