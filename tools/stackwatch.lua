-- Records the lowest AVP stack address written (stack starts at F579) and who did it.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local f = io.open("stackwatch.txt", "w")
local low = 0xf579
local hist = {}
s10_sw = mem:install_write_tap(0xf000, 0xf578, "stk", function(o, d, m)
	local sp = avp.state["SP"].value
	if o >= sp - 2 and o < low then
		low = o
		f:write(string.format("%s new low %04x pc=%04x\n", tostring(manager.machine.time), o, avp.state["PC"].value))
		f:flush()
	end
end)
s10_sw2 = emu.add_machine_stop_notifier(function() f:write(string.format("lowest=%04x\n", low)); f:close() end)
