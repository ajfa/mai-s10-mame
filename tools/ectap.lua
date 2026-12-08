-- Logs AVP writes to control latch EC (intensity bits 2-0) to ectap.txt with the machine time.
local f = io.open("ectap.txt", "w")
local last = -1
s10_ectap = manager.machine.devices[":avp"].spaces["io"]:install_write_tap(0xec, 0xec, "ectap", function(offset, data, mask)
	if data ~= last then
		f:write(string.format("%.3f %02x\n", manager.machine.time:as_double(), data)); f:flush()
		last = data
	end
end)
