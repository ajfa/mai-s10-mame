-- Logs every character the AVP main loop takes from the host queue (tail index at F6CD, data at F6CE).
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local from = tonumber(os.getenv("S10_QC_FROM") or "0")
local f = io.open("qconsume.txt", "w")
s10_qc = mem:install_write_tap(0xf6cd, 0xf6cd, "qc", function(o, d, m)
	if manager.machine.time:as_double() < from then return end
	local idx = d & 0xff
	local c = mem:read_u8(0xf6ce + idx)
	f:write(string.format("%s %02x %s pc=%04x\n", tostring(manager.machine.time), c,
		(c >= 0x20 and c < 0x7f) and string.char(c) or ".", avp.state["PC"].value))
end)
s10_qp = mem:install_write_tap(0xf6cc, 0xf6cc, "qp", function(o, d, m)
	if manager.machine.time:as_double() < from then return end
	f:write(string.format("%s   put idx %02x pc=%04x\n", tostring(manager.machine.time), d & 0xff, avp.state["PC"].value))
end)
s10_qc2 = emu.add_machine_stop_notifier(function() f:close() end)
