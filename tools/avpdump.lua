s10_ad = emu.add_machine_stop_notifier(function()
	local sp = manager.machine.devices[":avp"].spaces["program"]
	local b = {}
	for a = 0, 0xffff do b[#b + 1] = string.char(sp:read_u8(a)) end
	local g = io.open("avp-bbm93.bin", "wb"); g:write(table.concat(b)); g:close()
end)
