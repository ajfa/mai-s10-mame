-- At exit, hex dump AVP memory S10_DUMP ("start,len" hex) to memdump.txt
local spec = os.getenv("S10_DUMP") or "fd97,100"
local s, l = spec:match("(%x+),(%x+)")
s, l = tonumber(s, 16), tonumber(l, 16)
s10_md_sub = emu.add_machine_stop_notifier(function()
	local mem = manager.machine.devices[os.getenv("S10_DUMP_DEV") or ":avp"].spaces["program"]
	local f = io.open("memdump.txt", "w")
	for a = s, s + l - 1, 16 do
		local t = {}
		for i = 0, 15 do t[#t + 1] = string.format("%02x", mem:read_u8((a + i) & 0xffff)) end
		f:write(string.format("%04x  %s\n", a & 0xffff, table.concat(t, " ")))
	end
	f:close()
end)
