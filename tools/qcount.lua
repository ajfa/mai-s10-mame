-- Logs every write to the host queue count (F6CB) after S10_QC_FROM, with the previous value.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local from = tonumber(os.getenv("S10_QC_FROM") or "0")
local f = io.open("qcount.txt", "w")
local prev = 0
s10_qn = mem:install_write_tap(0xf6cb, 0xf6cb, "qn", function(o, d, m)
	local v = d & 0xff
	if manager.machine.time:as_double() >= from then
		f:write(string.format("%s %02x->%02x pc=%04x sp=%04x\n", tostring(manager.machine.time), prev, v, avp.state["PC"].value, avp.state["SP"].value))
	end
	prev = v
end)
s10_qn2 = emu.add_machine_stop_notifier(function() f:close() end)
