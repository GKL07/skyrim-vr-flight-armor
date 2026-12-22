# Skyrim VR Flight Armor (`Flight VR` & `Flight VR x2`)

Smooth, native SKSEVR flight mod for **Skyrim VR** (built for FUS / VRIK / HIGGS / PLANCK load orders).

## Why This Mod?
- **No invisible floor / collision platform:** Drives your character's Havok physics velocity and gravity directly from a native SKSEVR C++ plugin (`CommonLibSSE-NG`). Nothing shakes around you, nearby objects/NPCs are never pushed or lifted, and **telekinesis spells work cleanly mid-flight**.
- **Smooth VR headset steering + hover:** Push the movement stick to fly smoothly in the exact 3D direction your VR headset (HMD) is looking. Release the stick to smoothly brake and hover in mid-air.
- **Two unintrusive items granted automatically on spawn/load:**
  - **Flight VR** — normal flight speed (`1x`)
  - **Flight VR x2** — double flight speed (`2x`)
  - Both use **Biped Slot 60** (invisible on your body, zero weight, zero armor rating, never conflicts with rings, amulets, cloaks, backpacks, or VRIK). Equipping one automatically unequips the other.
- **Crouch & Sprint support:**
  - **Crouching/Sneaking** (thumbstick, button, or physical VR crouch) slows flight down for precision hovering.
  - **Sprinting** speeds flight up with normal stamina drain.
- **100% safe to install, update, and uninstall mid-game:** Zero Papyrus scripts, zero quests, zero active effects baked into your save.

---

## Requirements (In MO2)
- **SKSEVR**
- **VR Address Library for SKSEVR** (included in FUS)
- *(Optional)* **Skyrim VR ESL Support** (included in FUS; the `.esp` is ESL-flagged so it uses 0 plugin slots, and still works as a normal `.esp` without it)

---

## Idiot-Proof MO2 Installation
1. Download the latest `SkyrimVRFlightArmor-*-MO2.zip` from the **Releases** page (or latest GitHub Actions build artifact).
2. In **Mod Organizer 2**, click **Install a new mod from an archive** and select the `.zip` (MO2 will immediately recognize the layout as valid).
3. Enable the mod in the left pane and make sure `SkyrimVRFlightArmor.esp` is enabled in the right pane.
4. Load your save (or start a new game). **Flight VR** and **Flight VR x2** are automatically added to your Apparel inventory.
5. Equip either item to fly immediately; unequip to return to normal gravity (fall damage height is reset so you won't take phantom fall damage).

### Updating / Uninstalling
- **Update:** Remove the old mod in MO2 and install the new `.zip`. Item FormIDs (`0x800`, `0x801`) never change.
- **Uninstall:** Uncheck or remove the mod in MO2. Nothing is left behind in your save or on Windows.

---

## Customizing Speeds (No Rebuild Needed)
Open `SKSE\Plugins\SkyrimVRFlightArmor.ini` inside the mod folder in Notepad to tweak:
- `fBaseSpeed` (default `7.5`)
- `fFastRingMultiplier` (default `2.0`)
- `fCrouchSpeedMultiplier` (default `0.35`)
- `fSprintSpeedMultiplier` (default `1.8`)
- `fSprintStaminaDrainPerSec` (default `14.0`)
- `fAccelerationSmoothing` / `fHoverDecelerationSmoothing`
- `bAutoGrantItems` (`true` / `false`)
