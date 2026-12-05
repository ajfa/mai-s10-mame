-- At S10_HP_AT seconds dumps AFC memory to afcmem.bin and logs registers on the next 40 reads of port 81 to hdpoll.txt.
local at = tonumber(os.getenv("S10_HP_AT") or "62")
local afc = manager.machine.devices[":afc"]
local f = io.open("hdpoll.txt", "w")
local n, dumped = 0, false
s10_hp = afc.spaces["io"]:install_read_tap(0x81, 0x81, "hdpoll", function(o, d, m)
	if manager.machine.time:as_double() < at then return end
	if not dumped then
		dumped = true
		local sp = afc.spaces["program"]
		local b = {}
		for a = 0, 0xffff do b[#b + 1] = string.char(sp:read_u8(a)) end
		local g = io.open("afcmem.bin", "wb"); g:write(table.concat(b)); g:close()
	end
	n = n + 1
	if n <= 40 then
		local s = afc.state
		f:write(string.format("d=%02x pc=%04x bc=%04x de=%04x hl=%04x ix=%04x iy=%04x sp=%04x\n", d & 0xff,
			s["PC"].value, s["BC"].value, s["DE"].value, s["HL"].value, s["IX"].value, s["IY"].value, s["SP"].value))
		f:flush()
	end
end)
