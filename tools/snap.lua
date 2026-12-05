-- Saves a screen snapshot at exit (snap/ directory).
s10_snap_sub = emu.add_machine_stop_notifier(function() manager.machine.video:snapshot() end)
