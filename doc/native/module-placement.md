# HP-41 module placement

Native module loading plans and validates every page before installing it.
Fixed port pages, unconstrained pages, adjacent lower/upper groups, even/odd
pairs, multiple independent groups and ordered consecutive images are supported.
Different ROM banks can share a page; images in the same bank cannot overlap.
The loader tries available port assignments for fixed-address modules instead
of rejecting a module merely because the first available port differs.

Ordered images occupy consecutive addresses regardless of their bank number,
as specified by the MOD format. A group must use one compatible relationship
family: ordered, lower/upper, or even/odd. Mixed relationships are rejected.
Unsupported positions, malformed images and insufficient space fail before
new ROM pages are installed. Port assignments still identify up to four module
objects; this is not a general-purpose unlimited V41 module rack.

Regression coverage includes four-page and eight-page ordered modules,
reverse-order upper/lower pairs, two independent groups, banked pairs, fixed
port 4, full address-space rejection, mixed-group rejection and save/restore.
The fixed-port fixture also exports and imports a V41 LOD snapshot.

The following original modules from the V41 R9O package were separately tested
for load, initial boot, rendering and native XML state restoration:

Advantage, Finance, Mathstat, Stat, Survey, Navigation, Aviation, Clinical,
Real-Estate, Machine, Structural, Games, Securities, PPC, CCD, Zenrom,
Sandmath, 41Z, Ext-funs and Time.

These are loading/persistence checks, not comprehensive application tests.
41Z emitted a stray read of RAM address 0x200 during boot; its full compatibility
remains unverified. W&W RAMBOX I/II is now implemented; see [RAMBOX](rambox.md).
MLDL2000 and CLONIX hardware configurations remain unsupported. New
[published application fixtures](v41-examples.md) cover bounded Advantage,
HEPAX and Time examples; they do not establish 41Z compatibility. Module ROMs
are not included with these generated fixture tests; the optional third argument to `np-module-placement-test` tests
a locally supplied module.
