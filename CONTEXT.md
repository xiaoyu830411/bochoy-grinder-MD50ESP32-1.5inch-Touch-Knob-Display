# Bochoy Grinder Gateway

A knob-and-display device that attaches to a CRYSTAL grinder over BLE, receives grind recipes from Decaid or the grinder App over HTTP, and runs them from its knob and display.

## Language

**Gateway**:
The device this repository builds: a BLE central attached to one CRYSTAL Grinder, controlled entirely from its Local Panel, that also receives grind recipes over HTTP.
_Avoid_: Remote, knob panel, display module, bridge

**Grinder**:
The physical CRYSTAL grinder. The App, Decaid and the Gateway each reach it over BLE.
_Avoid_: Device (ambiguous with the Gateway), machine (reserved for the coffee machine)

**Paired Grinder**:
The single Grinder explicitly selected by the user for this Gateway. A new Grinder is never connected merely because it is the only scan result. Pairing is retained only after the required link initialization succeeds; a previously Paired Grinder may be reconnected automatically. Its BLE address and address type form its identity, while its advertised name is display text only.
_Avoid_: Bond (no Bluetooth pairing/bonding exchange is implied), favorite, nearby Grinder

**Local Panel**:
The Gateway's own rotary knob, button, and touchscreen: the only way the Grinder is controlled through the Gateway.
_Avoid_: The device, the UI, front panel

**Network Client**:
The grinder App or Decaid, when it sends recipes to the Gateway over HTTP. It may read the Gateway's status; it never controls the Grinder through it.
_Avoid_: User, browser, hub

**Provisioning Session**:
A user-initiated period for supplying Wi-Fi credentials to the Gateway from its Local Panel and a phone. Existing credentials are replaced only after the new connection succeeds; the session ends on success, cancellation, or timeout. It never grants control of the Grinder.
_Avoid_: Pairing (reserved for selecting the Paired Grinder), remote control

**Gateway Discovery**:
How a Network Client finds a Gateway and its current HTTP address. Discovery is independent of Grinder pairing and never changes Grinder state.
_Avoid_: Pairing, bonding, control

Grinder-side vocabulary — System State, Current Grind Setting, Target Grind Setting, Motor Setting, Feed Setting, Apply Operation, Link Loss — carries the meaning defined in the CRYSTAL BLE protocol snapshot (`../bochoy-grinder-emulator/docs/PROTOCOL.md`). Simulator-only terms from the emulator's `CONTEXT.md` (Scenario, Fault Injection, Device Power, Test Override, …) are not used here.

**Parameter Adjustment**:
The grinder-side burr adjustment associated with an Apply Operation. It is not grinding and is not a Recipe Run. Local parameter synchronization is complete only after this adjustment has reached a known Idle state and the final parameter readback matches. An unknown System State is never treated as Idle.
_Avoid_: Grinding, Grinder Busy, occupation by another central

**Recipe**:
A named, ordered list of 1–5 Steps that can be run from the Local Panel. A single-step recipe is the common case; a multi-step recipe (e.g. fine → medium → coarse "sandwich") pauses for the user between steps. The Gateway holds 20 persistent recipes plus one Free Recipe. Any recipe can be edited on the Local Panel except during a Recipe Run, including adding and removing steps (never below 1, never above 5). Multi-step recipes are created on the Local Panel or pushed by a Network Client; pushed recipes are stored as-is when valid.
_Avoid_: 配方 (used by the Decaid skin for single-step slots), Grind Profile (the iOS term), program

**Step**:
One stage of a Recipe: a grind setting (0–1500), a motor value (0–1500) and a feed value (0–150) in device-native units, an optional label, and an optional Reference Dose. Steps carry no start mode: starting is always the smart start, stopping is always the stop command.
_Avoid_: Stage, phase, Grind Profile

**Reference Dose**:
An advisory bean weight attached to a Step: unset (shown as 0 on the Local Panel) or 0.1–200.0 g in 0.1 g increments, with one decimal place when set. Display and prompt only; it never reaches the grinder and is not a control parameter.
_Avoid_: Target weight, dose setting

**Numeric Edit Acceleration**:
Speed-sensitive adjustment of a numeric Step value on the Local Panel: faster rotation uses larger steps, while recipe, step and settings navigation always moves one item per detent. It never changes the value's allowed range or precision.
_Avoid_: Navigation acceleration, auto-repeat

**Free Recipe**:
The one extra recipe slot beside the 20 persistent ones, pushed over HTTP and editable on the Local Panel like any other recipe. It survives restarts, and the last selected recipe (including this one) is restored on boot. Its Local Panel display name is 自由研磨 (Free Grind).
_Avoid_: Temporary recipe (it is not discarded), scratch recipe

**Gateway Busy**:
The Gateway rejects an incoming recipe sync only while a recipe run is in progress, including the wait for the user to start the next step. Manual parameter adjustment, external physical runs and BLE disconnection are not Gateway Busy. Rejection is HTTP 503.
_Avoid_: Grinder Busy (the iOS term: the grinder is not known idle — that blocks parameter writes, not sync)

**Recipe Run**:
One playing of a Recipe on the Local Panel, from pressing start to finishing or aborting. A single-step run counts too: the Gateway is Gateway Busy whenever the grinder is running under a Local Panel start, single-step or multi-step, including the wait for the user to start the next step.
_Avoid_: Session (the iOS term for an App-started grind), job

**Recipe Sync**:
A Network Client pushing recipes to the Gateway over HTTP. A sync replaces the whole incoming group unconditionally: whatever was stored or being edited locally is overwritten, with no merge and no priority. Sync is a one-time copy, not a binding: afterwards the Gateway's recipes and the client's are independent, edited on either side without tracking each other. Writing recipes never touches the grinder: it either stores the whole group or is rejected as Gateway Busy. There is no waiting, no rollback, and no authentication.
_Avoid_: Transfer, import, push (in iOS, push means writing parameters to the grinder)
