-- At S10_DASM_AT seconds, disassemble AVP memory S10_DASM_RANGE ("start,len" hex) to S10_DASM_OUT. Needs -debug -debugger none.
local at = tonumber(os.getenv("S10_DASM_AT") or "20")
local range = os.getenv("S10_DASM_RANGE") or "0,6d80"
local outf = os.getenv("S10_DASM_OUT") or "avp.asm"
local done = false
s10_dasm_sub = emu.add_machine_frame_notifier(function()
	if not done and manager.machine.time:as_double() >= at then
		done = true
		local dbg = manager.machine.debugger
		dbg:command("focus avp")
		dbg:command("dasm " .. outf .. "," .. range .. ",1")
		dbg:command("save " .. outf .. ".bin,0,10000,:avp")
	end
end)
