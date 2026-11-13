# Live skin selection

File → **Select skin…** opens a prepared Nonpareil KML skin for the current
calculator model. File → **Open Calculator…** continues to open a fresh
calculator session.

Android **Select skin** uses the same presentation-only transaction for a
same-model change. It first saves the current state under that model's name;
a failed save leaves the current view and preference unchanged. Choosing a
different calculator still opens and restores that model's own session.

Selection validates the KML and its image budget, opens an isolated candidate,
and checks its model identity. Only after all checks succeed does it exchange
the presentation resources. A rejected selection leaves the current calculator
and its artwork intact. Release any held key before selecting a skin.

The original simulator and application object stay alive: CPU registers, RAM,
modules, run/pause state, speed, breakpoints, traces, active peripheral links,
card operations, and printer paper retain their identity. The native skin
transaction requires no state reconstruction or temporary file. Display segments and physical switch positions are
rendered using the new artwork. This accepts native Nonpareil KML; it does not
translate Emu48 KML.

`np-skin-switch-test STOCK VARIANT OTHER_MODEL MODULE` checks same-model
presentation changes while running and paused, unchanged simulator/module/trace
identity, RAM/register values, paper history, and rejected selections.
