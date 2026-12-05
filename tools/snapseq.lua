-- Saves a snapshot every S10_SNAP_EVERY seconds (default 0.25) from S10_SNAP_FROM, S10_SNAP_N times,
-- and logs the AVP port F8 value (cursor and blink phases) at each one to snapseq.txt.
local every = tonumber(os.getenv("S10_SNAP_EVERY") or "0.25")
local from = tonumber(os.getenv("S10_SNAP_FROM") or "20")
local n = tonumber(os.getenv("S10_SNAP_N") or "8")
local f = io.open("snapseq.txt", "w")
local f8 = 0
local avp = manager.machine.devices[":avp"]
s10_ss_tap = avp.spaces["io"]:install_write_tap(0xf8, 0xf8, "ssf8", function(o, d, m) f8 = d & 0xff end)
local nextt, done = from, 0
s10_ss = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	if done < n and t >= nextt then
		manager.machine.video:snapshot()
		f:write(string.format("%d t=%.3f f8=%02x\n", done, t, f8)); f:flush()
		done = done + 1
		nextt = nextt + every
	end
end)
