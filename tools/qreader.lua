-- Logs the AVP PCs that read the keyboard queue data (FCD4-FCE3) to qreader.txt (unique PCs).
local avp = manager.machine.devices[":avp"]
local f = io.open("qreader.txt", "w")
local seen = {}
s10_qr = avp.spaces["program"]:install_read_tap(0xfcd4, 0xfce3, "qr", function(o, d, m)
	local pc = avp.state["PC"].value
	if not seen[pc] then seen[pc] = true; f:write(string.format("pc=%04x read %04x = %02x\n", pc, o, d)); f:flush() end
end)
