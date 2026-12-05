-- At exit, writes the whole 64K seen by S10_DUMP_DEV (default AFC) to S10_BIN (default afc.bin).
s10_ad_sub = emu.add_machine_stop_notifier(function()
	local mem = manager.machine.devices[os.getenv("S10_DUMP_DEV") or ":afc"].spaces["program"]
	local t = {}
	for a = 0, 0xffff do t[#t + 1] = string.char(mem:read_u8(a)) end
	local f = io.open(os.getenv("S10_BIN") or "afc.bin", "wb")
	f:write(table.concat(t))
	f:close()
end)
